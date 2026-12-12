// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The vehicle ghost system's update (Game_VehicleGhostSystem_VSlot25, Steam 0x142f20060) sorts the session's vehicles
// into two lists in its fixed frame (sub rsp, 0x1e8): 27 pointers each with the count right after (rsp+0x20 counted at
// rsp+0xf8, rsp+0x100 counted at rsp+0x1d8), pushed with no bound. After the walk it sorts each list in place
// (0x143027950: begin, end, count, system) and hands it to 0x142f20260 (system, list), which reads the count at list
// +0xd8 and walks the entries below it. Both callees are reached only from this update.
//
// The hooks keep the lists in the core, 64 entries per list per thread: each push stores its vehicle in the core list
// at the stack count and skips the stack store, so the stack counts count every car and nothing past the frame's 27
// slots is written; ahead of each sort call the list register (which the update hands to 0x142f20260 after the sort),
// the end and the count name the core list; 0x142f20260's count read takes the core count when its list is one of this
// thread's core lists.
// The update's own guard (a car index past 26 skips its 27-slot tables and goes in both lists) stays.
//
// SWOFTY_CAP_GHOST_LISTS=1 turns it on (off by default), on the exact Steam 1.0.145 image. With it attached the ghost
// list clamp (SWOFTY_CAP_GHOST_LIST_CLAMP) stands down.
namespace ghost_lists_attach {

constexpr const char *NAME = "vehicle ghost lists";

struct List {
    std::array<uintptr_t, cap::VEHICLES> entries;
    uint64_t count;
};

thread_local std::array<List, 2> lists{};
std::atomic<bool> active{false};
std::array<std::atomic<uint64_t>, 2> logged{};

constexpr uint8_t PUSH_A[] = {0x4c, 0x89, 0x74, 0xfc, 0x20};
constexpr uint8_t PUSH_B[] = {0x4c, 0x89, 0xb4, 0xdc, 0x00, 0x01, 0x00, 0x00};
constexpr uint8_t SORT_B[] = {0x4c, 0x89, 0xf1, 0x49, 0x89, 0xd8};
constexpr uint8_t SORT_A[] = {0x48, 0x89, 0xd9, 0x49, 0x89, 0xf8};
constexpr uint8_t READ_COUNT[] = {0x4c, 0x8b, 0xb2, 0xd8, 0x00, 0x00, 0x00};
constexpr uintptr_t PUSH_A_RVA = 0x2f201b7, PUSH_B_RVA = 0x2f201d8;
constexpr uintptr_t SORT_B_RVA = 0x2f2020f, SORT_A_RVA = 0x2f2022a;
constexpr uintptr_t READ_COUNT_RVA = 0x2f202c4;
constexpr size_t A = 0, B = 1;

void store(List &l, uint64_t at, uintptr_t vehicle)
{
    if (at < cap::VEHICLES)
        l.entries[at] = vehicle;
}

void push_a(safetyhook::Context &c)
{
    store(lists[A], c.rdi, c.r14);
    c.rip = image_base() + PUSH_A_RVA + sizeof PUSH_A;
}

void push_b(safetyhook::Context &c)
{
    store(lists[B], c.rbx, c.r14);
    c.rip = image_base() + PUSH_B_RVA + sizeof PUSH_B;
}

// Before `mov rcx, list; mov r8, count; mov r9, rsi; call sort`: the list register (kept for 0x142f20260 after the sort)
// and rdx, the end, name the core list, and the count is clamped to it.
void hand_over(safetyhook::Context &c, size_t which, uintptr_t &list, uintptr_t &count)
{
    List &l = lists[which];
    l.count = count < cap::VEHICLES ? count : cap::VEHICLES;
    count = l.count;
    list = reinterpret_cast<uintptr_t>(l.entries.data());
    c.rdx = reinterpret_cast<uintptr_t>(l.entries.data() + l.count);
    if (logged[which].exchange(l.count + 1) != l.count + 1 && l.count > 26)
        swofty::log("[cap] %s: list %zu holds %llu cars", NAME, which, (unsigned long long)l.count);
}

void sort_b(safetyhook::Context &c) { hand_over(c, B, c.r14, c.rbx); }

void sort_a(safetyhook::Context &c) { hand_over(c, A, c.rbx, c.rdi); }

void read_count(safetyhook::Context &c)
{
    for (const List &l : lists)
        if (c.rdx == reinterpret_cast<uintptr_t>(l.entries.data())) {
            c.r14 = l.count;
            c.rip = image_base() + READ_COUNT_RVA + sizeof READ_COUNT;
            return;
        }
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_GHOST_LISTS"))
        return;
    const exact_attach::ExactHook hooks[] = {{{PUSH_A_RVA, PUSH_A}, push_a},
                                             {{PUSH_B_RVA, PUSH_B}, push_b},
                                             {{SORT_B_RVA, SORT_B}, sort_b},
                                             {{SORT_A_RVA, SORT_A}, sort_a},
                                             {{READ_COUNT_RVA, READ_COUNT}, read_count}};
    if (!exact_attach::attach(NAME, {}, hooks, "exact Steam vehicle ghost update lists"))
        return;
    active.store(true, std::memory_order_release);
    swofty::log("[cap] %s attached: the ghost update's two lists hold up to %u cars each", NAME, cap::VEHICLES);
}

} // namespace ghost_lists_attach
