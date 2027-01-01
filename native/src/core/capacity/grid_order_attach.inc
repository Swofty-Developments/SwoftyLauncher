// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The grid system (registry key 0x146065080, a 0x2e0-byte owner made at 0x140d024be) holds an order of cars in a
// 0x70-byte block at +0x2d0 (grid_order_logic.hpp). Four writers fill a 26-slot stack copy with no bound, one entry
// per car, and copy count * 4 bytes into a new 0x70-byte block: from the 27th car the stack copy's count is
// overwritten and the next entry goes wherever that count points, and the heap copy runs past its block.
//
//   0x14120a6f0 (from protected code)        one entrant per standings record, stack list at rsp+0x40
//   Game_Session_PerCarDelayEntries_RebuildSorted   one per per-car delay entry, rsp+0x2e0
//   Game_Network_ApplyingCustomGrid           one per custom grid slot, rsp+0xe0, two appends
//   Game_GridSetup_BuildShuffledOrderMt19937  every entrant, rsp+0xc0, two appends
//
// The hooks take the entries at or past 26 into a per-thread list and skip their stack store, so the stack copy's
// count stays intact and counts every car; the allocation is 0x110 bytes; and after the copy the block gets its stock
// count (at most 26, so the readers no static scan finds still read 26 valid entries), the full count at +0x70 and
// the entries past 26 at +0x78. Each writer logs its count when it changes, and with SWOFTY_FIELD_CENSUS set the
// system and block are published as gridsys and gridorder.
//
// SWOFTY_CAP_GRID_ORDER=1 turns it on (off by default), on the Steam 1.0.145 image only.
namespace grid_order_attach {

namespace go = cap::grid_order;

constexpr const char *NAME = "grid order";

enum class Reg : uint8_t { none, rax, rbx, rdx, rsi, rdi, r8, r9, r12, r14, r15 };

uintptr_t &reg(safetyhook::Context &c, Reg r)
{
    switch (r) {
    case Reg::rax:
        return c.rax;
    case Reg::rbx:
        return c.rbx;
    case Reg::rdx:
        return c.rdx;
    case Reg::rsi:
        return c.rsi;
    case Reg::rdi:
        return c.rdi;
    case Reg::r8:
        return c.r8;
    case Reg::r9:
        return c.r9;
    case Reg::r12:
        return c.r12;
    case Reg::r14:
        return c.r14;
    case Reg::r15:
        return c.r15;
    case Reg::none:
        break;
    }
    return c.rax;
}

struct Append {
    uintptr_t rva;
    std::span<const uint8_t> bytes;
    Reg index, value;
};

struct Writer {
    const char *name;
    uint64_t list;
    std::array<Append, 2> appends;
    size_t append_count;
    uintptr_t alloc_rva;
    Reg count;
    uintptr_t post_rva;
    std::span<const uint8_t> post_bytes;
    Reg block, system;
};

constexpr uint8_t ALLOC_SIZE[] = {0xba, 0x70, 0x00, 0x00, 0x00};
constexpr uint8_t A_APPEND[] = {0x44, 0x89, 0x4c, 0x9c, 0x40};
constexpr uint8_t A_POST[] = {0x48, 0x8b, 0x96, 0xd0, 0x02, 0x00, 0x00};
constexpr uint8_t DELAY_APPEND[] = {0x89, 0x94, 0xb4, 0xe0, 0x02, 0x00, 0x00};
constexpr uint8_t DELAY_POST[] = {0x48, 0x8b, 0x97, 0xd0, 0x02, 0x00, 0x00};
constexpr uint8_t CUSTOM_APPEND[] = {0x89, 0x84, 0x9c, 0xe0, 0x00, 0x00, 0x00};
constexpr uint8_t CUSTOM_POST[] = {0x48, 0x8b, 0x96, 0xd0, 0x02, 0x00, 0x00};
constexpr uint8_t SHUFFLED_FIRST_APPEND[] = {0x44, 0x89, 0x8c, 0x94, 0xc0, 0x00, 0x00, 0x00};
constexpr uint8_t SHUFFLED_REST_APPEND[] = {0x89, 0x94, 0x84, 0xc0, 0x00, 0x00, 0x00};
constexpr uint8_t SHUFFLED_POST[] = {0x48, 0x8b, 0x96, 0xd0, 0x02, 0x00, 0x00};

constexpr Writer WRITERS[] = {
    {"standings order (0x14120a6f0)",
     0x40,
     {{{0x120a919, A_APPEND, Reg::rbx, Reg::r9}}},
     1,
     0x120a942,
     Reg::rbx,
     0x120a973,
     A_POST,
     Reg::r15,
     Reg::rsi},
    {"per-car delay order",
     0x2e0,
     {{{0x2761592, DELAY_APPEND, Reg::rsi, Reg::rdx}}},
     1,
     0x27615e1,
     Reg::rsi,
     0x2761615,
     DELAY_POST,
     Reg::r15,
     Reg::rdi},
    {"custom grid order",
     0xe0,
     {{{0x2ceae95, CUSTOM_APPEND, Reg::rbx, Reg::rax}, {0x2ceb097, CUSTOM_APPEND, Reg::rbx, Reg::rax}}},
     2,
     0x2ceb1dc,
     Reg::rbx,
     0x2ceb210,
     CUSTOM_POST,
     Reg::r14,
     Reg::rsi},
    {"shuffled grid order",
     0xc0,
     {{{0x2d48fee, SHUFFLED_FIRST_APPEND, Reg::rdx, Reg::r9}, {0x2d49047, SHUFFLED_REST_APPEND, Reg::rax, Reg::rdx}}},
     2,
     0x2d49079,
     Reg::none,
     0x2d490b3,
     SHUFFLED_POST,
     Reg::r12,
     Reg::rsi},
};
constexpr size_t COUNT = std::size(WRITERS);

thread_local std::array<std::array<uint32_t, go::EXT_SLOTS>, COUNT> past_stock{};
std::array<std::atomic<uint64_t>, COUNT> logged{};
std::atomic<bool> active{false};
bool census = false;

uint64_t &stack_count(safetyhook::Context &c, const Writer &w)
{
    return *reinterpret_cast<uint64_t *>(c.rsp + w.list + go::COUNT);
}

template <size_t W, size_t K> void on_append(safetyhook::Context &c)
{
    const Append &a = WRITERS[W].appends[K];
    const uint64_t index = reg(c, a.index);
    if (index < go::STOCK_SLOTS)
        return;
    if (index - go::STOCK_SLOTS < go::EXT_SLOTS)
        past_stock[W][index - go::STOCK_SLOTS] = uint32_t(reg(c, a.value));
    c.rip = image_base() + a.rva + a.bytes.size();
}

template <size_t W> void on_alloc(safetyhook::Context &c)
{
    const Writer &w = WRITERS[W];
    uint64_t &count = stack_count(c, w);
    count = go::clamp_total(count);
    if (w.count != Reg::none)
        reg(c, w.count) = go::clamp_total(reg(c, w.count));
    c.rdx = go::SIZE;
    c.rip = image_base() + w.alloc_rva + sizeof ALLOC_SIZE;
}

template <size_t W> void on_post(safetyhook::Context &c)
{
    const Writer &w = WRITERS[W];
    const uint64_t total = go::clamp_total(stack_count(c, w));
    if (const uintptr_t block = reg(c, w.block))
        go::finish_block(reinterpret_cast<uint8_t *>(block), total, past_stock[W].data());
    if (logged[W].exchange(total + 1) != total + 1)
        swofty::log("[cap] %s: %s: %llu car(s)%s", NAME, w.name, (unsigned long long)total,
                    total > go::STOCK_SLOTS ? ", the ones past 26 in the block's extension" : "");
    if (census) {
        runtime::field_census::publish("gridsys", reinterpret_cast<const void *>(reg(c, w.system)));
        runtime::field_census::publish("gridorder", reinterpret_cast<const void *>(reg(c, w.block)));
    }
}

template <size_t W> void add_hooks(std::vector<exact_attach::ExactHook> &hooks)
{
    const Writer &w = WRITERS[W];
    hooks.push_back({{w.appends[0].rva, w.appends[0].bytes}, on_append<W, 0>});
    if (w.append_count > 1)
        hooks.push_back({{w.appends[1].rva, w.appends[1].bytes}, on_append<W, 1>});
    hooks.push_back({{w.alloc_rva, ALLOC_SIZE}, on_alloc<W>});
    hooks.push_back({{w.post_rva, w.post_bytes}, on_post<W>});
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_GRID_ORDER"))
        return;
    census = runtime::field_census::requested();
    std::vector<exact_attach::ExactHook> hooks;
    add_hooks<0>(hooks);
    add_hooks<1>(hooks);
    add_hooks<2>(hooks);
    add_hooks<3>(hooks);
    if (!exact_attach::attach(NAME, {}, hooks))
        return;
    active.store(true, std::memory_order_release);
    swofty::log("[cap] %s attached: %zu writers keep the order of up to %u cars in a 0x%zx-byte block", NAME, COUNT,
                cap::VEHICLES, go::SIZE);
}

} // namespace grid_order_attach
