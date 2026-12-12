// Included by relocate.cpp after strategy_replay_bound_attach.inc, whose detour on SessionStrategySystem's replay read
// hands this file the strategy states first (chunk_filter) and reads the assembled ones (read_states).
//
// The replay recorder (Ne_Replay_WriteFrames) serializes each recordable of a registry into the static scratch
// 0x146cc6ec0 (0x10080 bytes, no bound) through a stack stream {+0x08 cursor, +0x10 base} and stores the state with a
// 16-bit size; Ne_ReplayRecordable_ReadFrom finds the recordable of each stored record by its id and applies the state
// through a 0x24-byte stream {+0x08 cursor, +0x10 base, u32 +0x18 size, the stored version at +0x22} with slot 0x28,
// or slot 0x40 and t on an interpolation pass. Two states grow past that limit on a big grid: VehicleHelperSystem's
// (id 0x28, vtable 0x1457f84c0: write 0x142f2a5b0, read 0x142f2aac0 for slots 0x28 and 0x40), about 50 cars, and
// SessionStrategySystem's (id 0x26, vtable 0x14585b2f0: write 0x1436ae9f0, read thunk 0x1436aebf0), about 55.
//
// SWOFTY_CAP_REPLAY_CHUNKS=1 gives each of them three companion recordables (ids 0xf8-0xfa and 0xfb-0xfd, no static
// caller registers an id past 0x8f and the AI vehicle slot guard takes the free ids from 0x90), registered through
// Sess_Recordable_Register (thunk 0x1445cf6f0, registry entries of 0x688 bytes at [registry+0x18, +0x20)) with a
// holder of the 0xffff class (vtable 0x14565a910, 0x80 + 2 x 0x10080 bytes from the registry's allocator at +0x08)
// and moved to right after their parent, so a frame carries the parent and then its companions. They register when
// the AI system registers its 26th vehicle (id 0x56) in an offline Grand Prix, and leave through
// Sess_Recordable_Unregister (thunk 0x1445cf850) when that vehicle, the general AI data (0x3c) or a parent leaves the
// registry. The parents' writes and reads are detoured at their code (the read body of the strategy system is
// protected, so its thunk carries it); without companions they run untouched. The protocol is in
// replay_chunks_logic.hpp: a state up to 0xff00 bytes is written as is, a larger one as a header, its first slice and
// the companions' tagged slices, and the reader applies it only once every slice of the same sequence is in.
// SWOFTY_CAP_REPLAY_CHUNKS_CHECK=1 logs the first write, read and drop of each kind and the totals when the companions
// leave. SWOFTY_CAP_REPLAY_CHUNKS_TEST_CAP=<bytes> (TEST ONLY) lowers the limit and registers the companions with the
// general AI data, at any car count.
namespace replay_chunks_attach {

namespace ea = exact_attach;
namespace rc = cap::replay_chunks;

constexpr const char *NAME = "replay chunks";
constexpr const char *ENV = "SWOFTY_CAP_REPLAY_CHUNKS";
constexpr const char *CHECK_ENV = "SWOFTY_CAP_REPLAY_CHUNKS_CHECK";
constexpr const char *TEST_CAP_ENV = "SWOFTY_CAP_REPLAY_CHUNKS_TEST_CAP";

constexpr uintptr_t REGISTER_RVA = 0x45cf6f0;
constexpr uintptr_t UNREGISTER_RVA = 0x45cf850;
constexpr uintptr_t HELPER_WRITE_RVA = 0x2f2a5b0;
constexpr uintptr_t HELPER_READ_RVA = 0x2f2aac0;
constexpr uintptr_t STRATEGY_WRITE_RVA = 0x36ae9f0;
constexpr uintptr_t SCRATCH_RVA = 0x6cc6ec0;
constexpr uintptr_t HOLDER_VTABLE_RVA = 0x565a910;
// The holder class's slots 2 to 4: mov eax, 0xffff; ret (capacity), lea rax, [rcx + 0x80]; ret (current buffer) and
// lea rax, [rcx + 0x10100]; ret (previous buffer).
constexpr uint8_t HOLDER_CAPACITY[] = {0xb8, 0xff, 0xff, 0x00, 0x00, 0xc3};
constexpr uint8_t HOLDER_CURRENT[] = {0x48, 0x8d, 0x81, 0x80, 0x00, 0x00, 0x00, 0xc3};
constexpr uint8_t HOLDER_PREVIOUS[] = {0x48, 0x8d, 0x81, 0x00, 0x01, 0x01, 0x00, 0xc3};
// jmp 0x154677b30 and jmp 0x15467a7d0: the register and unregister thunks.
constexpr uint8_t REGISTER[] = {0xe9, 0x3b, 0x84, 0x0a, 0x10};
constexpr uint8_t UNREGISTER[] = {0xe9, 0x7b, 0xaf, 0x0a, 0x10};
// push rsi; push rdi; push rbx; sub rsp, 0x20; mov rsi, rdx; mov rdi, rcx (the detour takes the first 7 bytes).
constexpr uint8_t HELPER_WRITE[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x89, 0xd6, 0x48, 0x89, 0xcf};
// push r14; push rsi; push rdi; push rbx; sub rsp, 0x28; mov rsi, rdx; mov rdi, rcx (the first 5 bytes).
constexpr uint8_t HELPER_READ[] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x28, 0x48, 0x89, 0xd6, 0x48, 0x89, 0xcf};
// push r15; push r14; push rsi; push rdi; push rbx; sub rsp, 0x20; mov rdi, rdx; mov rsi, rcx (the first 5 bytes).
constexpr uint8_t STRATEGY_WRITE[] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83,
                                      0xec, 0x20, 0x48, 0x89, 0xd7, 0x48, 0x89, 0xce};

constexpr uintptr_t REGISTRY_ALLOCATOR = 0x08;
constexpr uintptr_t REGISTRY_BEGIN = 0x18;
constexpr uintptr_t REGISTRY_END = 0x20;
constexpr size_t ENTRY = 0x688;
constexpr uintptr_t ENTRY_RECORDABLE = 0x10;
constexpr size_t HOLDER_HEADER = 0x80;
constexpr size_t HOLDER_SIZE = HOLDER_HEADER + 2 * 0x10080;
constexpr uintptr_t STREAM_CURSOR = 0x08;
constexpr uintptr_t STREAM_BASE = 0x10;
constexpr uintptr_t STREAM_SIZE = 0x18;
constexpr size_t READ_STREAM = 0x24;
constexpr size_t WORK = 1 << 20;
constexpr size_t PAGE = 0x1000;
constexpr uint8_t GENERAL_AI_ID = 0x3c;
constexpr uint8_t TRIGGER_ID = 0x56;
constexpr uint8_t FIRST_ID = 0xf8;
constexpr size_t SLOTS = 14;

enum : size_t { HELPER, STRATEGY, PARENTS };

struct Parent {
    const char *what;
    uint8_t id;
    uintptr_t vtable_rva;
    uintptr_t write_slot_rva;
    uintptr_t read_slot_rva;
    std::atomic<uintptr_t> recordable;
    rc::Writer writer;
    rc::Assembly assembly;
    uint8_t *work;
    uint8_t *assembled;
    uint8_t held_stream[READ_STREAM];
    double held_t;
    std::atomic<uint64_t> plain, chunked, write_drops, applied, read_drops;
    std::atomic<bool> said_write, said_drop, said_apply, said_read_drop;
};

Parent parents[PARENTS] = {
    {"VehicleHelperSystem", 0x28, 0x57f84c0, HELPER_WRITE_RVA, HELPER_READ_RVA},
    {"SessionStrategySystem", 0x26, 0x585b2f0, STRATEGY_WRITE_RVA, 0x36aebf0},
};

constexpr const char *COMPANION_NAMES[PARENTS * rc::COMPANIONS] = {
    "SwoftyReplayChunk_VehicleHelper_1",   "SwoftyReplayChunk_VehicleHelper_2",   "SwoftyReplayChunk_VehicleHelper_3",
    "SwoftyReplayChunk_SessionStrategy_1", "SwoftyReplayChunk_SessionStrategy_2", "SwoftyReplayChunk_SessionStrategy_3",
};

struct alignas(16) Companion {
    const uintptr_t *vtable;
    uint8_t body[0xf8];
};

Companion companions[PARENTS * rc::COMPANIONS]{};
uintptr_t companion_vtable[SLOTS]{};

struct HolderPair {
    uintptr_t allocator;
    uintptr_t holder;
};

using RegisterFn = uint64_t (*)(uintptr_t registry, const char *name, uintptr_t recordable, uint64_t id, HolderPair *pair);
using AllocFn = void *(*)(uintptr_t allocator, size_t size, size_t align);
using FreeFn = void (*)(uintptr_t allocator, uintptr_t block);
using DeleteFn = void (*)(uintptr_t object, uint32_t flags);
using TypeFn = uint64_t (*)(uintptr_t self, uintptr_t a, uintptr_t b, uintptr_t c);

safetyhook::InlineHook *register_hook = nullptr, *unregister_hook = nullptr;
safetyhook::InlineHook *helper_write_hook = nullptr, *helper_read_hook = nullptr, *strategy_write_hook = nullptr;
rc::Sizes sizes{};
std::atomic<uint8_t> trigger_id = TRIGGER_ID;
std::atomic<uintptr_t> live_registry = 0;
std::atomic<bool> checking = false, said_mode = false, said_refusal = false;
uint8_t moving[ENTRY];

uintptr_t &field(uintptr_t at, uintptr_t offset) { return *reinterpret_cast<uintptr_t *>(at + offset); }

uint32_t stream_size(uintptr_t stream) { return *reinterpret_cast<const uint32_t *>(stream + STREAM_SIZE); }

uintptr_t vtable_slot(uintptr_t object, size_t slot) { return (*reinterpret_cast<const uintptr_t *const *>(object))[slot]; }

bool check() { return checking.load(std::memory_order_relaxed); }

bool log_once(std::atomic<bool> &said) { return check() && !said.exchange(true); }

using ull = unsigned long long;

size_t companion_of(uintptr_t self)
{
    const uintptr_t first = reinterpret_cast<uintptr_t>(&companions[0]);
    return (self - first) / sizeof(Companion);
}

uint64_t original_register(uintptr_t registry, const char *name, uintptr_t recordable, uint64_t id, HolderPair *pair)
{
    return register_hook->call<uint64_t>(registry, name, recordable, id, pair);
}

uint64_t original_unregister(uintptr_t registry, uint64_t id) { return unregister_hook->call<uint64_t>(registry, id); }

uintptr_t entries_begin(uintptr_t registry) { return field(registry, REGISTRY_BEGIN); }

size_t entry_count(uintptr_t registry)
{
    const uintptr_t begin = field(registry, REGISTRY_BEGIN), end = field(registry, REGISTRY_END);
    return end > begin ? (end - begin) / ENTRY : 0;
}

uintptr_t entry_at(uintptr_t registry, size_t i) { return entries_begin(registry) + i * ENTRY; }

size_t find_id(uintptr_t registry, uint8_t id)
{
    const size_t n = entry_count(registry);
    for (size_t i = 0; i < n; ++i)
        if (*reinterpret_cast<const uint8_t *>(entry_at(registry, i)) == id)
            return i;
    return SIZE_MAX;
}

uintptr_t recordable_at(uintptr_t registry, size_t i) { return field(entry_at(registry, i), ENTRY_RECORDABLE); }

bool ours(uintptr_t recordable)
{
    const uintptr_t first = reinterpret_cast<uintptr_t>(&companions[0]);
    return recordable >= first && recordable < first + sizeof companions;
}

uint8_t companion_id(size_t k) { return uint8_t(FIRST_ID + k); }

void detach(uintptr_t registry, const char *why)
{
    if (live_registry.load(std::memory_order_acquire) != registry)
        return;
    for (Parent &p : parents)
        p.recordable.store(0, std::memory_order_release);
    size_t left = 0;
    for (size_t k = 0; k < PARENTS * rc::COMPANIONS; ++k) {
        const size_t i = find_id(registry, companion_id(k));
        if (i != SIZE_MAX && ours(recordable_at(registry, i)) && original_unregister(registry, companion_id(k)))
            ++left;
    }
    live_registry.store(0, std::memory_order_release);
    swofty::log("[cap] %s: %zu companions left the registry (%s)", NAME, left, why);
    if (!check())
        return;
    for (Parent &p : parents)
        swofty::log("[cap] %s: %s totals: writes %llu as is, %llu chunked, %llu dropped; reads %llu assembled, %llu dropped",
                    NAME, p.what, (unsigned long long)p.plain.load(), (unsigned long long)p.chunked.load(),
                    (unsigned long long)p.write_drops.load(), (unsigned long long)p.applied.load(),
                    (unsigned long long)p.read_drops.load());
}

uintptr_t make_holder(uintptr_t allocator)
{
    auto alloc = reinterpret_cast<AllocFn>(vtable_slot(allocator, 3));
    auto *h = static_cast<uint8_t *>(alloc(allocator, HOLDER_SIZE, 0x10));
    if (!h)
        return 0;
    std::memset(h, 0, HOLDER_SIZE);
    *reinterpret_cast<uintptr_t *>(h) = image_base() + HOLDER_VTABLE_RVA;
    *reinterpret_cast<int64_t *>(h + 0x10) = -1;
    *reinterpret_cast<uint16_t *>(h + 0x48) = 1;
    return reinterpret_cast<uintptr_t>(h);
}

void free_holder(uintptr_t allocator, uintptr_t holder)
{
    reinterpret_cast<DeleteFn>(vtable_slot(holder, 0))(holder, 0);
    reinterpret_cast<FreeFn>(vtable_slot(allocator, 7))(allocator, holder);
}

bool move_after(uintptr_t registry, uint8_t parent_id, uint32_t part, uintptr_t mine)
{
    const size_t n = entry_count(registry), p = find_id(registry, parent_id);
    size_t m = SIZE_MAX;
    for (size_t i = 0; i < n; ++i)
        if (recordable_at(registry, i) == mine)
            m = i;
    if (p == SIZE_MAX || m == SIZE_MAX)
        return false;
    const size_t target = p + part;
    if (target >= m)
        return target == m;
    std::memcpy(moving, reinterpret_cast<const void *>(entry_at(registry, m)), ENTRY);
    std::memmove(reinterpret_cast<void *>(entry_at(registry, target + 1)),
                 reinterpret_cast<const void *>(entry_at(registry, target)), (m - target) * ENTRY);
    std::memcpy(reinterpret_cast<void *>(entry_at(registry, target)), moving, ENTRY);
    return true;
}

void refuse(const char *why, uint64_t a)
{
    if (!said_refusal.exchange(true))
        swofty::log("[cap] %s: no companions for this session: %s (0x%llx; logged once)", NAME, why, (unsigned long long)a);
}

void attach_companions(uintptr_t registry)
{
    if (swofty_core::apply::moments::session_mode_track().first != "grand_prix") {
        if (!said_mode.exchange(true))
            swofty::log("[cap] %s: not an offline Grand Prix, so no companions (logged once)", NAME);
        return;
    }
    if (const uintptr_t old = live_registry.load(std::memory_order_acquire); old && old != registry)
        live_registry.store(0, std::memory_order_release);
    for (size_t k = 0; k < PARENTS * rc::COMPANIONS; ++k) {
        const size_t i = find_id(registry, companion_id(k));
        if (i == SIZE_MAX)
            continue;
        if (!ours(recordable_at(registry, i)))
            return refuse("another recordable holds a companion id", companion_id(k));
        original_unregister(registry, companion_id(k));
    }
    uintptr_t found[PARENTS]{};
    for (size_t j = 0; j < PARENTS; ++j) {
        const size_t i = find_id(registry, parents[j].id);
        const uintptr_t r = i == SIZE_MAX ? 0 : recordable_at(registry, i);
        if (!r || *reinterpret_cast<const uintptr_t *>(r) != image_base() + parents[j].vtable_rva)
            return refuse("the registry does not hold the parent", parents[j].id);
        found[j] = r;
    }
    const uintptr_t allocator = field(registry, REGISTRY_ALLOCATOR);
    if (!swofty::mem::object_like(allocator))
        return refuse("the registry has no allocator", registry);
    size_t placed = 0;
    for (size_t k = 0; k < PARENTS * rc::COMPANIONS; ++k) {
        const size_t j = k / rc::COMPANIONS;
        const uint32_t part = uint32_t(k % rc::COMPANIONS) + 1;
        HolderPair pair{allocator, make_holder(allocator)};
        if (!pair.holder)
            break;
        const uintptr_t mine = reinterpret_cast<uintptr_t>(&companions[k]);
        original_register(registry, COMPANION_NAMES[k], mine, companion_id(k), &pair);
        if (pair.holder) {
            free_holder(allocator, pair.holder);
            break;
        }
        if (!move_after(registry, parents[j].id, part, mine))
            break;
        ++placed;
    }
    live_registry.store(registry, std::memory_order_release);
    if (placed != PARENTS * rc::COMPANIONS) {
        detach(registry, "a companion could not be placed after its parent");
        return refuse("a companion could not be placed after its parent", placed);
    }
    for (size_t j = 0; j < PARENTS; ++j) {
        parents[j].writer = {};
        parents[j].assembly = {};
        parents[j].recordable.store(found[j], std::memory_order_release);
    }
    swofty::log("[cap] %s: %zu companions registered after %s (0x%02x) and %s (0x%02x), ids 0x%02x-0x%02x, chunks of %u "
                "bytes up to %llu per state (%lld vehicles)",
                NAME, placed, parents[HELPER].what, parents[HELPER].id, parents[STRATEGY].what, parents[STRATEGY].id, FIRST_ID,
                companion_id(placed - 1), sizes.limit, (unsigned long long)sizes.capacity(),
                (long long)runtime::replay_grid::session_vehicles.load(std::memory_order_relaxed));
}

uint64_t on_register(uintptr_t registry, const char *name, uintptr_t recordable, uint64_t id, HolderPair *pair)
{
    const uint64_t r = original_register(registry, name, recordable, id, pair);
    if (uint8_t(id) == trigger_id.load(std::memory_order_relaxed) && !ours(recordable))
        attach_companions(registry);
    return r;
}

uint64_t on_unregister(uintptr_t registry, uint64_t id)
{
    const uint64_t r = original_unregister(registry, id);
    const uint8_t b = uint8_t(id);
    if (registry && registry == live_registry.load(std::memory_order_acquire) &&
        (b == TRIGGER_ID || b == GENERAL_AI_ID || b == parents[HELPER].id || b == parents[STRATEGY].id))
        detach(registry, "the AI system or a parent left");
    return r;
}

uint64_t write_parent(Parent &p, safetyhook::InlineHook *hook, uintptr_t self, uintptr_t ctx)
{
    const uintptr_t scratch = image_base() + SCRATCH_RVA;
    if (!self || self != p.recordable.load(std::memory_order_acquire) || field(ctx, STREAM_BASE) != scratch ||
        field(ctx, STREAM_CURSOR) != scratch)
        return hook->call<uint64_t>(self, ctx);
    const uintptr_t work = reinterpret_cast<uintptr_t>(p.work);
    field(ctx, STREAM_CURSOR) = work;
    field(ctx, STREAM_BASE) = work;
    const uint64_t r = hook->call<uint64_t>(self, ctx);
    const uint64_t n = field(ctx, STREAM_CURSOR) - work;
    field(ctx, STREAM_BASE) = scratch;
    const rc::WritePlan plan = p.writer.parent(sizes, n, rc::starts_with_magic(p.work, n));
    auto *out = reinterpret_cast<uint8_t *>(scratch);
    if (plan.how == rc::Write::plain) {
        std::memcpy(out, p.work, n);
        field(ctx, STREAM_CURSOR) = scratch + n;
        p.plain.fetch_add(1, std::memory_order_relaxed);
        return r;
    }
    const rc::Header h{rc::MAGIC, p.writer.total, p.writer.seq, uint16_t(plan.chunks), sizes.pages()};
    const uint32_t first = plan.how == rc::Write::chunked ? rc::slice_of(sizes, n, 0).length : 0;
    std::memcpy(out, &h, rc::HEADER);
    std::memcpy(out + rc::HEADER, p.work, first);
    field(ctx, STREAM_CURSOR) = scratch + rc::HEADER + first;
    if (plan.how == rc::Write::chunked) {
        p.chunked.fetch_add(1, std::memory_order_relaxed);
        if (log_once(p.said_write))
            swofty::log("[cap] %s: %s wrote a state of %llu bytes as its first slice and %u chunks (sequence %u)", NAME, p.what,
                        ull(n), plan.chunks, h.seq);
    } else {
        p.write_drops.fetch_add(1, std::memory_order_relaxed);
        if (log_once(p.said_drop))
            swofty::log("[cap] %s: %s dropped a state of %llu bytes (its companions did not follow it, or it is past %llu "
                        "bytes; sequence %u)",
                        NAME, p.what, ull(n), ull(sizes.capacity()), h.seq);
    }
    return r;
}

uint64_t on_helper_write(uintptr_t self, uintptr_t ctx) { return write_parent(parents[HELPER], helper_write_hook, self, ctx); }

uint64_t on_strategy_write(uintptr_t self, uintptr_t ctx)
{
    return write_parent(parents[STRATEGY], strategy_write_hook, self, ctx);
}

uint64_t read_whole(size_t j, uintptr_t recordable, uintptr_t stream, double t)
{
    if (j == HELPER)
        return helper_read_hook->call<uint64_t>(recordable, stream, t);
    return strategy_replay_bound_attach::read_states(recordable, stream, t);
}

void apply_assembled(size_t j, const uint8_t *stream_template, double t)
{
    Parent &p = parents[j];
    const uintptr_t recordable = p.recordable.load(std::memory_order_acquire);
    if (!recordable)
        return;
    alignas(16) uint8_t stream[0x30]{};
    std::memcpy(stream, stream_template, READ_STREAM);
    const uintptr_t s = reinterpret_cast<uintptr_t>(stream);
    field(s, STREAM_CURSOR) = reinterpret_cast<uintptr_t>(p.assembled);
    field(s, STREAM_BASE) = reinterpret_cast<uintptr_t>(p.assembled);
    *reinterpret_cast<uint32_t *>(s + STREAM_SIZE) = p.assembly.total;
    read_whole(j, recordable, s, t);
    p.applied.fetch_add(1, std::memory_order_relaxed);
    if (log_once(p.said_apply))
        swofty::log("[cap] %s: %s applied a state of %u bytes assembled from %u chunks (sequence %u)", NAME, p.what,
                    p.assembly.total, p.assembly.chunks, p.assembly.seq);
}

void read_drop(Parent &p, uint64_t len)
{
    p.read_drops.fetch_add(1, std::memory_order_relaxed);
    if (log_once(p.said_read_drop))
        swofty::log("[cap] %s: %s kept its state: a stored record of %llu bytes did not complete (sequence %u, chunks in "
                    "0x%x)",
                    NAME, p.what, ull(len), p.assembly.seq, p.assembly.have);
}

bool hold_parent(size_t j, uintptr_t ctx, double t)
{
    Parent &p = parents[j];
    const uintptr_t cursor = field(ctx, STREAM_CURSOR), end = field(ctx, STREAM_BASE) + stream_size(ctx);
    if (cursor > end)
        return false;
    const auto *state = reinterpret_cast<const uint8_t *>(cursor);
    const uint64_t len = end - cursor;
    const rc::Step step = p.assembly.parent(state, len);
    if (step == rc::Step::stock)
        return false;
    field(ctx, STREAM_CURSOR) = end;
    if (step == rc::Step::dropped) {
        read_drop(p, len);
        return true;
    }
    std::memcpy(p.assembled, state + rc::HEADER, len - rc::HEADER);
    if (step == rc::Step::apply) {
        alignas(16) uint8_t live[READ_STREAM];
        std::memcpy(live, reinterpret_cast<const void *>(ctx), READ_STREAM);
        apply_assembled(j, live, t);
        return true;
    }
    std::memcpy(p.held_stream, reinterpret_cast<const void *>(ctx), READ_STREAM);
    p.held_t = t;
    return true;
}

uint64_t on_helper_read(uintptr_t self, uintptr_t ctx, double t)
{
    if (self && self == parents[HELPER].recordable.load(std::memory_order_acquire) && hold_parent(HELPER, ctx, t))
        return 0;
    return helper_read_hook->call<uint64_t>(self, ctx, t);
}

bool strategy_filter(uintptr_t self, uintptr_t ctx, double t)
{
    return self && self == parents[STRATEGY].recordable.load(std::memory_order_acquire) && hold_parent(STRATEGY, ctx, t);
}

uint64_t companion_type(uintptr_t self, uintptr_t a, uintptr_t b, uintptr_t c)
{
    const size_t j = companion_of(self) / rc::COMPANIONS;
    const uintptr_t vt = image_base() + parents[j < PARENTS ? j : 0].vtable_rva;
    return reinterpret_cast<TypeFn>(*reinterpret_cast<const uintptr_t *>(vt))(parents[j < PARENTS ? j : 0].recordable.load(), a,
                                                                              b, c);
}

uint64_t companion_zero(uintptr_t) { return 0; }

uint64_t companion_one(uintptr_t) { return 1; }

uint64_t companion_delete(uintptr_t self, uint32_t) { return self; }

uint64_t companion_write(uintptr_t self, uintptr_t ctx)
{
    const size_t k = companion_of(self);
    if (k >= PARENTS * rc::COMPANIONS)
        return 0;
    Parent &p = parents[k / rc::COMPANIONS];
    const uint32_t part = uint32_t(k % rc::COMPANIONS) + 1;
    if (!p.writer.companion(part))
        return 0;
    const rc::Slice slice = rc::slice_of(sizes, p.writer.total, part);
    auto *out = reinterpret_cast<uint8_t *>(field(ctx, STREAM_CURSOR));
    const rc::Tag tag{p.writer.seq, part};
    std::memcpy(out, &tag, rc::TAG);
    std::memcpy(out + rc::TAG, p.work + slice.offset, slice.length);
    field(ctx, STREAM_CURSOR) += rc::TAG + slice.length;
    return 0;
}

uint64_t companion_read(uintptr_t self, uintptr_t ctx)
{
    const size_t k = companion_of(self);
    if (k >= PARENTS * rc::COMPANIONS)
        return 0;
    const size_t j = k / rc::COMPANIONS;
    Parent &p = parents[j];
    const uintptr_t cursor = field(ctx, STREAM_CURSOR), end = field(ctx, STREAM_BASE) + stream_size(ctx);
    if (cursor > end)
        return 0;
    field(ctx, STREAM_CURSOR) = end;
    const auto *record = reinterpret_cast<const uint8_t *>(cursor);
    rc::Slice into{};
    const rc::Step step = p.assembly.companion(record, end - cursor, into);
    if (step == rc::Step::dropped) {
        read_drop(p, end - cursor);
        return 0;
    }
    if (step != rc::Step::stored && step != rc::Step::apply)
        return 0;
    std::memcpy(p.assembled + into.offset, record + rc::TAG, into.length);
    if (step == rc::Step::apply)
        apply_assembled(j, p.held_stream, p.held_t);
    return 0;
}

uint64_t companion_interpolate(uintptr_t self, uintptr_t ctx, double) { return companion_read(self, ctx); }

bool read_test_cap(uint64_t &cap_bytes)
{
    char value[16] = {};
    const DWORD n = GetEnvironmentVariableA(TEST_CAP_ENV, value, sizeof value);
    cap_bytes = 0;
    if (!n)
        return true;
    auto r = std::from_chars(value, value + (n < sizeof value ? n : 0), cap_bytes);
    return n < sizeof value && r.ec == std::errc{} && r.ptr == value + n && cap_bytes >= rc::SMALLEST && cap_bytes < rc::LIMIT;
}

safetyhook::InlineHook *detour(uintptr_t rva, size_t claim, void *fn, const char *what)
{
    const cap::hooked::Extent extent{image_base() + rva, uint32_t(claim), 0};
    size_t a = 0, b = 0;
    if (cap::hooked::overlap(std::span(&extent, 1), claims().extents, a, b)) {
        swofty::log("[cap] %s refused: %s at 0x%llx is claimed", NAME, what, (unsigned long long)extent.at);
        return nullptr;
    }
    void *const target = reinterpret_cast<void *>(extent.at);
    auto hook = safetyhook::InlineHook::create(target, fn);
    if (!hook) {
        swofty::log("[cap] %s refused: the detour of %s at 0x%llx failed", NAME, what, (unsigned long long)extent.at);
        return nullptr;
    }
    claims().add(NAME, what, extent);
    return new safetyhook::InlineHook(std::move(*hook));
}

void install()
{
    if (!ea::switched_on(ENV))
        return;
    checking.store(ea::switched_on(CHECK_ENV), std::memory_order_relaxed);
    if (runtime::build_exe_sha() != cap::placement::STEAM_SHA) {
        swofty::log("[cap] %s refused: exact Steam image required", NAME);
        return;
    }
    if (!strategy_replay_bound_attach::read_hook) {
        swofty::log("[cap] %s refused: the strategy replay read detour is not installed", NAME);
        return;
    }
    uint64_t test_cap = 0;
    if (!read_test_cap(test_cap)) {
        swofty::log("[cap] %s refused: %s must be %u to %u bytes", NAME, TEST_CAP_ENV, rc::SMALLEST, rc::LIMIT - 1);
        return;
    }
    const ea::ExactBytes checks[] = {{REGISTER_RVA, REGISTER},
                                     {UNREGISTER_RVA, UNREGISTER},
                                     {HELPER_WRITE_RVA, HELPER_WRITE},
                                     {HELPER_READ_RVA, HELPER_READ},
                                     {STRATEGY_WRITE_RVA, STRATEGY_WRITE}};
    for (const ea::ExactBytes &b : checks)
        if (!ea::matches(b)) {
            swofty::log("[cap] %s refused: the code at 0x%llx differs", NAME, (unsigned long long)(image_base() + b.rva));
            return;
        }
    for (const Parent &p : parents) {
        const auto *vt = reinterpret_cast<const uintptr_t *>(image_base() + p.vtable_rva);
        const size_t read_slot = &p == &parents[HELPER] ? 5 : 8;
        if (vt[4] != image_base() + p.write_slot_rva || vt[read_slot] != image_base() + p.read_slot_rva) {
            swofty::log("[cap] %s refused: %s's vtable differs", NAME, p.what);
            return;
        }
    }
    const auto *holder_vt = reinterpret_cast<const uintptr_t *>(image_base() + HOLDER_VTABLE_RVA);
    const std::span<const uint8_t> holder_slots[] = {HOLDER_CAPACITY, HOLDER_CURRENT, HOLDER_PREVIOUS};
    for (size_t i = 0; i < 3; ++i) {
        const uintptr_t fn = holder_vt[2 + i];
        if (fn < image_base() || !swofty::mem::readable(fn, holder_slots[i].size()) ||
            std::memcmp(reinterpret_cast<const void *>(fn), holder_slots[i].data(), holder_slots[i].size())) {
            swofty::log("[cap] %s refused: the 0xffff holder class at 0x%llx differs", NAME,
                        (unsigned long long)(image_base() + HOLDER_VTABLE_RVA));
            return;
        }
    }
    for (Parent &p : parents) {
        auto *work = static_cast<uint8_t *>(VirtualAlloc(nullptr, WORK + PAGE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        auto *assembled = static_cast<uint8_t *>(
            VirtualAlloc(nullptr, (rc::Sizes{}.capacity() + PAGE) & ~(PAGE - 1), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        DWORD old = 0;
        if (!work || !assembled || !VirtualProtect(work + WORK, PAGE, PAGE_NOACCESS, &old)) {
            swofty::log("[cap] %s refused: no memory for its buffers", NAME);
            return;
        }
        p.work = work;
        p.assembled = assembled;
    }
    sizes = rc::sizes_for(test_cap);
    if (test_cap)
        trigger_id.store(GENERAL_AI_ID, std::memory_order_relaxed);
    companion_vtable[0] = reinterpret_cast<uintptr_t>(&companion_type);
    companion_vtable[1] = reinterpret_cast<uintptr_t>(&companion_zero);
    companion_vtable[2] = reinterpret_cast<uintptr_t>(&companion_delete);
    companion_vtable[3] = reinterpret_cast<uintptr_t>(&companion_one);
    companion_vtable[4] = reinterpret_cast<uintptr_t>(&companion_write);
    companion_vtable[5] = reinterpret_cast<uintptr_t>(&companion_read);
    companion_vtable[6] = reinterpret_cast<uintptr_t>(&companion_zero);
    companion_vtable[7] = reinterpret_cast<uintptr_t>(&companion_zero);
    companion_vtable[8] = reinterpret_cast<uintptr_t>(&companion_interpolate);
    companion_vtable[9] = reinterpret_cast<uintptr_t>(&companion_one);
    companion_vtable[10] = reinterpret_cast<uintptr_t>(&companion_zero);
    companion_vtable[11] = reinterpret_cast<uintptr_t>(&companion_zero);
    companion_vtable[12] = reinterpret_cast<uintptr_t>(&companion_zero);
    companion_vtable[13] = reinterpret_cast<uintptr_t>(&companion_zero);
    for (Companion &c : companions)
        c.vtable = companion_vtable;
    helper_write_hook = detour(HELPER_WRITE_RVA, 7, reinterpret_cast<void *>(&on_helper_write), "VehicleHelperSystem write");
    helper_read_hook = detour(HELPER_READ_RVA, 5, reinterpret_cast<void *>(&on_helper_read), "VehicleHelperSystem read");
    strategy_write_hook =
        detour(STRATEGY_WRITE_RVA, 5, reinterpret_cast<void *>(&on_strategy_write), "SessionStrategySystem write");
    unregister_hook =
        detour(UNREGISTER_RVA, sizeof UNREGISTER, reinterpret_cast<void *>(&on_unregister), "recordable unregister");
    if (helper_write_hook && helper_read_hook && strategy_write_hook && unregister_hook)
        register_hook = detour(REGISTER_RVA, sizeof REGISTER, reinterpret_cast<void *>(&on_register), "recordable register");
    if (!register_hook) {
        swofty::log("[cap] %s refused: not every detour is in place, so no companions register", NAME);
        return;
    }
    strategy_replay_bound_attach::chunk_filter.store(&strategy_filter, std::memory_order_release);
    swofty::log("[cap] %s attached: states past %u bytes travel in up to %u companion chunks (%llu bytes per state), "
                "companions register with recordable id 0x%02x%s%s",
                NAME, sizes.limit, rc::COMPANIONS, (unsigned long long)sizes.capacity(), trigger_id.load(),
                test_cap ? ", TEST ONLY: SWOFTY_CAP_REPLAY_CHUNKS_TEST_CAP at any car count" : "", check() ? ", checking" : "");
}

} // namespace replay_chunks_attach
