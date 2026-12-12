// Included by relocate.cpp after exact_attach.inc, whose exact-site checks it uses.
//
// SessionStrategySystem's replay recordable (vtable 0x14585b2f0, id 0x26) serializes at 0x1436ae9f0: a u32 mask with
// bit `i & 31` set for each car state it holds (`shl r11d, cl`, so car n + 32 lands on car n's bit), the first state's
// shared block (slot 0x20), every car state of its vector (slot 0x18), then its own fields. Its reader is slot 0x40
// (thunk 0x1436aebf0 to the protected body 0x15073ed80; slot 0x28 calls it with t = 1): with a mask of 0 it reads the
// fields at once; otherwise it reads the shared block (slot 0x30 of the first state) and walks the car states while the
// index is below the vector size, the state is not null and the index is not 32 (`cmp r14, 0x20` at 0x15073edf3),
// testing the mask with `bt ebx, r14d`, then reads the fields. Past 32 cars it stops at car 32, so a flashback, an
// instant replay or a mid-session load reads car 33's state as the system's own fields.
//
// SWOFTY_CAP_STRATEGY_REPLAY_BOUND=1: the thunk gets a detour (the protected body is never patched). With more than 32
// car states and a mask it reads the shared block and every car state up to the core's vehicle capacity the way the
// body does, then hands the body the fields behind a mask of 0 (the 4 bytes before them hold 0 for the call and get
// their value back after it), so the body reads only the fields. 32 car states or fewer go to the body untouched.
// SWOFTY_CAP_STRATEGY_REPLAY_BOUND_CHECK=1 logs the first read past 32 and every refusal. SWOFTY_CAP_REPLAY_CHUNKS=1
// installs the detour as well: the chunks' reader (replay_chunks_attach.inc) sees the state first through
// chunk_filter and hands the assembled state to read_states.
namespace strategy_replay_bound_attach {

namespace ea = exact_attach;

constexpr const char *NAME = "strategy replay bound";
constexpr const char *ENV = "SWOFTY_CAP_STRATEGY_REPLAY_BOUND";
constexpr const char *CHECK_ENV = "SWOFTY_CAP_STRATEGY_REPLAY_BOUND_CHECK";
constexpr const char *CHUNKS_ENV = "SWOFTY_CAP_REPLAY_CHUNKS";
constexpr size_t STOCK = 32;
constexpr uintptr_t STATES_BEGIN = 0x18;
constexpr uintptr_t STATES_END = 0x20;
constexpr uintptr_t CURSOR = 0x08;
constexpr uintptr_t SHARED_SLOT = 0x30;
constexpr uintptr_t CAR_SLOT = 0x28;
constexpr uintptr_t READ_THUNK_RVA = 0x36aebf0;
constexpr uintptr_t READ_BODY_RVA = 0x1073ed80;
constexpr uintptr_t BOUND_RVA = 0x1073edf3;
constexpr uintptr_t HEAD_RVA = 0x1073edf9;
constexpr uintptr_t WRITER_MASK_RVA = 0x36aea20;
constexpr uintptr_t WRITER_STATES_RVA = 0x36aea8f;
// jmp 0x15073ed80: the slot's thunk.
constexpr uint8_t READ_THUNK[] = {0xe9, 0x8b, 0x01, 0x09, 0x0d};
// The body: the mask read and its test (a mask of 0 jumps to the fields).
constexpr uint8_t READ_BODY[] = {0x48, 0x8b, 0x42, 0x08, 0x8b, 0x18, 0x48, 0x83, 0xc0, 0x04, 0x48,
                                 0x89, 0x42, 0x08, 0x85, 0xdb, 0x0f, 0x84, 0x8b, 0x00, 0x00, 0x00};
// cmp r14, 0x20; je 0x15073ee2b: the stock bound.
constexpr uint8_t BOUND[] = {0x49, 0x83, 0xfe, 0x20, 0x74, 0x32};
// The loop head: the vector size bound, then bt ebx, r14d; jae (the mask test).
constexpr uint8_t HEAD[] = {0x48, 0x8b, 0x47, 0x18, 0x48, 0x8b, 0x4f, 0x20, 0x48, 0x29, 0xc1, 0x48, 0xc1,
                            0xf9, 0x03, 0x4c, 0x39, 0xf1, 0x76, 0x1e, 0x44, 0x0f, 0xa3, 0xf3, 0x73, 0xdd};
// The writer's mask: mov r11d, 1; shl r11d, cl.
constexpr uint8_t WRITER_MASK[] = {0x41, 0xbb, 0x01, 0x00, 0x00, 0x00, 0x41, 0xd3, 0xe3};
// The writer's walk over every car state: mov r14, [rsi + 0x18]; mov r15, [rsi + 0x20].
constexpr uint8_t WRITER_STATES[] = {0x4c, 0x8b, 0x76, 0x18, 0x4c, 0x8b, 0x7e, 0x20};

using ReadFn = uint64_t (*)(uintptr_t self, uintptr_t ctx, double t);
using StateFn = uint64_t (*)(uintptr_t state, uintptr_t ctx, double t);
using ChunkFilter = bool (*)(uintptr_t self, uintptr_t ctx, double t);

safetyhook::InlineHook *read_hook = nullptr;
std::atomic<bool> checking = false, said = false, said_odd = false;
std::atomic<ChunkFilter> chunk_filter = nullptr;

uint64_t original(uintptr_t self, uintptr_t ctx, double t) { return read_hook->call<uint64_t>(self, ctx, t); }

uintptr_t &cursor(uintptr_t ctx) { return *reinterpret_cast<uintptr_t *>(ctx + CURSOR); }

uint64_t call_slot(uintptr_t state, uintptr_t slot, uintptr_t ctx, double t)
{
    const auto fn = reinterpret_cast<StateFn>((*reinterpret_cast<const uintptr_t *const *>(state))[slot / 8]);
    return fn(state, ctx, t);
}

void odd(const char *why)
{
    if (checking.load(std::memory_order_relaxed) && !said_odd.exchange(true))
        swofty::log("[cap] %s: left a read to the game: %s (logged once)", NAME, why);
}

uint64_t read_states(uintptr_t self, uintptr_t ctx, double t)
{
    const uintptr_t begin = *reinterpret_cast<const uintptr_t *>(self + STATES_BEGIN);
    const uintptr_t end = *reinterpret_cast<const uintptr_t *>(self + STATES_END);
    const size_t states = end > begin ? (end - begin) / 8 : 0;
    if (states <= STOCK)
        return original(self, ctx, t);
    const uintptr_t start = cursor(ctx);
    uint32_t mask = 0;
    if (!swofty::mem::read(start, mask)) {
        odd("the mask is not readable");
        return original(self, ctx, t);
    }
    if (!mask)
        return original(self, ctx, t);
    const auto *state = reinterpret_cast<const uintptr_t *>(begin);
    cursor(ctx) = start + 4;
    for (size_t i = 0; i < states; ++i)
        if (state[i]) {
            call_slot(state[i], SHARED_SLOT, ctx, t);
            break;
        }
    const size_t limit = states < cap::VEHICLES ? states : cap::VEHICLES;
    size_t read_count = 0;
    for (size_t i = 0; i < limit; ++i) {
        if (!((mask >> (i & 31)) & 1))
            continue;
        if (!state[i])
            break;
        call_slot(state[i], CAR_SLOT, ctx, t);
        read_count = i + 1;
    }
    const uintptr_t fields = cursor(ctx);
    uint32_t kept = 0;
    std::memcpy(&kept, reinterpret_cast<const void *>(fields - 4), 4);
    std::memset(reinterpret_cast<void *>(fields - 4), 0, 4);
    cursor(ctx) = fields - 4;
    const uint64_t r = original(self, ctx, t);
    std::memcpy(reinterpret_cast<void *>(fields - 4), &kept, 4);
    if (read_count > STOCK && checking.load(std::memory_order_relaxed) && !said.exchange(true))
        swofty::log("[cap] %s: read %zu strategy car states of %zu, past the game's %zu (logged once)", NAME, read_count, states,
                    STOCK);
    return r;
}

uint64_t on_read(uintptr_t self, uintptr_t ctx, double t)
{
    const ChunkFilter filter = chunk_filter.load(std::memory_order_acquire);
    if (filter && filter(self, ctx, t))
        return 0;
    return read_states(self, ctx, t);
}

void install()
{
    if (!ea::switched_on(ENV) && !ea::switched_on(CHUNKS_ENV))
        return;
    checking.store(ea::switched_on(CHECK_ENV), std::memory_order_relaxed);
    if (runtime::build_exe_sha() != cap::placement::STEAM_SHA) {
        swofty::log("[cap] %s refused: exact Steam image required", NAME);
        return;
    }
    const ea::ExactBytes checks[] = {
        {READ_THUNK_RVA, READ_THUNK},   {READ_BODY_RVA + 0x15, READ_BODY}, {BOUND_RVA, BOUND}, {HEAD_RVA, HEAD},
        {WRITER_MASK_RVA, WRITER_MASK}, {WRITER_STATES_RVA, WRITER_STATES}};
    for (const ea::ExactBytes &b : checks)
        if (!ea::matches(b)) {
            swofty::log("[cap] %s refused: the code at 0x%llx differs", NAME, (unsigned long long)(image_base() + b.rva));
            return;
        }
    const cap::hooked::Extent extent{image_base() + READ_THUNK_RVA, sizeof READ_THUNK, 0};
    size_t a = 0, b = 0;
    if (cap::hooked::overlap(std::span(&extent, 1), claims().extents, a, b)) {
        swofty::log("[cap] %s refused: the thunk 0x%llx is claimed", NAME, (unsigned long long)extent.at);
        return;
    }
    void *const target = reinterpret_cast<void *>(extent.at);
    auto hook = safetyhook::InlineHook::create(target, reinterpret_cast<void *>(&on_read));
    if (!hook) {
        swofty::log("[cap] %s refused: the detour at 0x%llx failed", NAME, (unsigned long long)extent.at);
        return;
    }
    read_hook = new safetyhook::InlineHook(std::move(*hook));
    claims().add(NAME, "exact Steam strategy replay read thunk", extent);
    swofty::log("[cap] %s attached: the strategy system's replay read takes up to %u car states (the game's stops at "
                "%zu)%s%s",
                NAME, cap::VEHICLES, STOCK, ea::switched_on(ENV) ? "" : ", for the replay chunks",
                checking.load() ? ", checking" : "");
}

} // namespace strategy_replay_bound_attach
