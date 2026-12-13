// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The auto reset to track system (vtable 0x1457f63a0, IReplayRecordable at +0x20 with vtable 0x1457f64d0) keeps 27
// per-car entries of 0x18 bytes at +0xe0 (recordable +0xc0): a flag at +0xe8 and a timer at +0xec.
// Game_AutoResetToTrack_StartTimer (0x142f037a0) walks every car, and for a car past the entries (`cmp r12b, 0x1a; ja`
// at 0x142f03ae7 and 0x142f03b19) it jumps to the shared timer reset at 0x142f038a0, which writes -1.0f to entry i's
// timer with no bound: 28 cars or more write past the entries into the system's later members. The replay writer
// (0x142f06030) and reader (thunk 0x142f061b0 to 0x14f1d76e0) also walk the live vehicle vector at recordable +0x90
// with no 27-entry bound, reading and writing 0x18-byte entries past the 0x4f8-byte allocation on replay/flashback.
// The hooks skip the timer store past 27 entries and clamp the replay writer and reader to the 27 inline entries.
//
// SWOFTY_CAP_AUTO_RESET_CLAMP=1 turns it on (off by default), on the exact Steam 1.0.145 image.
namespace auto_reset_clamp_attach {

constexpr const char *NAME = "auto reset to track clamp";
constexpr uint64_t STOCK_ENTRIES = 27;
constexpr uintptr_t VEHICLES_PTR = 0x90;
constexpr uintptr_t LIST_BEGIN = 0x28;
constexpr uintptr_t LIST_END = 0x30;

constexpr uint8_t TIMER_RESET[] = {0x4b, 0x8d, 0x04, 0x64, 0xc7, 0x84, 0xc7, 0xec, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0xbf};
constexpr uint8_t NEXT_CAR[] = {0x48, 0x8b, 0x87, 0xb0, 0x00, 0x00, 0x00};
constexpr uint8_t BOUND_HELD[] = {0x41, 0x80, 0xfc, 0x1a, 0x0f, 0x87, 0xaf, 0xfd, 0xff, 0xff};
constexpr uint8_t BOUND_FREE[] = {0x41, 0x80, 0xfc, 0x1a, 0x0f, 0x87, 0x7d, 0xfd, 0xff, 0xff};
constexpr uint8_t REPLAY_WRITE_HEAD[] = {0x48, 0x8b, 0x81, 0x90, 0x00, 0x00, 0x00, 0x4c, 0x8b, 0x40, 0x30,
                                         0x4c, 0x2b, 0x40, 0x28, 0x4c, 0x89, 0xc0, 0x48, 0xc1, 0xe8, 0x03};
constexpr uint8_t REPLAY_WRITE[] = {0x4c, 0x8b, 0x4a, 0x08, 0x41, 0x88, 0x01};
constexpr uint8_t REPLAY_WRITE_TEST[] = {0x41, 0xf7, 0xc0, 0xf8, 0x07, 0x00, 0x00};
constexpr uint8_t REPLAY_READ_THUNK[] = {0xe9, 0x2b, 0x15, 0x2d, 0x0c};
constexpr uint8_t REPLAY_READ_BODY[] = {0x4c, 0x8b, 0x8f, 0x90, 0x00, 0x00, 0x00, 0x49, 0x8b, 0x49, 0x30, 0x49, 0x2b, 0x49, 0x28};
constexpr uintptr_t TIMER_RESET_RVA = 0x2f038a0, NEXT_CAR_RVA = 0x2f038af;
constexpr uintptr_t BOUND_HELD_RVA = 0x2f03ae7, BOUND_FREE_RVA = 0x2f03b19;
constexpr uintptr_t REPLAY_WRITE_HEAD_RVA = 0x2f06030, REPLAY_WRITE_RVA = 0x2f06046, REPLAY_WRITE_TEST_RVA = 0x2f06058;
constexpr uintptr_t REPLAY_READ_THUNK_RVA = 0x2f061b0, REPLAY_READ_BODY_RVA = 0xf1d7702;

safetyhook::InlineHook *read_hook = nullptr;
std::atomic<bool> reported{}, write_reported{}, read_reported{};

void timer_reset(safetyhook::Context &c)
{
    if (c.r12 < STOCK_ENTRIES)
        return;
    c.rip = image_base() + NEXT_CAR_RVA;
    if (!reported.exchange(true))
        swofty::log("[cap] %s: car %llu has no reset timer entry (%llu entries; logged once)", NAME, (unsigned long long)c.r12,
                    (unsigned long long)STOCK_ENTRIES);
}

void replay_write(safetyhook::Context &c)
{
    const uint64_t cars = uint8_t(c.rax);
    if (cars <= STOCK_ENTRIES)
        return;
    c.rax = STOCK_ENTRIES;
    c.r8 = STOCK_ENTRIES * 8;
    if (!write_reported.exchange(true))
        swofty::log("[cap] %s: replay write clamped %llu cars to %llu reset timer entries (logged once)", NAME,
                    (unsigned long long)cars, (unsigned long long)STOCK_ENTRIES);
}

uint64_t on_replay_read(uintptr_t self, uintptr_t ctx, double t)
{
    auto *list_slot = reinterpret_cast<uintptr_t *>(self + VEHICLES_PTR);
    const uintptr_t list = list_slot ? *list_slot : 0;
    if (!list)
        return read_hook->call<uint64_t>(self, ctx, t);
    const uintptr_t begin = *reinterpret_cast<const uintptr_t *>(list + LIST_BEGIN);
    const uintptr_t end = *reinterpret_cast<const uintptr_t *>(list + LIST_END);
    const uint64_t cars = end > begin ? (end - begin) / 8 : 0;
    if (cars <= STOCK_ENTRIES)
        return read_hook->call<uint64_t>(self, ctx, t);
    alignas(16) uint8_t clamped_list[0x38] = {};
    const uintptr_t clamped_end = begin + STOCK_ENTRIES * 8;
    std::memcpy(clamped_list + LIST_BEGIN, &begin, sizeof begin);
    std::memcpy(clamped_list + LIST_END, &clamped_end, sizeof clamped_end);
    *list_slot = reinterpret_cast<uintptr_t>(clamped_list);
    const uint64_t r = read_hook->call<uint64_t>(self, ctx, t);
    *list_slot = list;
    if (!read_reported.exchange(true))
        swofty::log("[cap] %s: replay read clamped %llu cars to %llu reset timer entries (logged once)", NAME,
                    (unsigned long long)cars, (unsigned long long)STOCK_ENTRIES);
    return r;
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_AUTO_RESET_CLAMP"))
        return;
    const exact_attach::ExactBytes checks[] = {{NEXT_CAR_RVA, NEXT_CAR},
                                               {BOUND_HELD_RVA, BOUND_HELD},
                                               {BOUND_FREE_RVA, BOUND_FREE},
                                               {REPLAY_WRITE_HEAD_RVA, REPLAY_WRITE_HEAD},
                                               {REPLAY_WRITE_TEST_RVA, REPLAY_WRITE_TEST},
                                               {REPLAY_READ_THUNK_RVA, REPLAY_READ_THUNK},
                                               {REPLAY_READ_BODY_RVA, REPLAY_READ_BODY}};
    const cap::hooked::Extent read_extent{image_base() + REPLAY_READ_THUNK_RVA, sizeof REPLAY_READ_THUNK, 0};
    size_t a = 0, b = 0;
    if (cap::hooked::overlap(std::span(&read_extent, 1), claims().extents, a, b)) {
        swofty::log("[cap] %s refused: the replay read thunk 0x%llx is claimed", NAME, (unsigned long long)read_extent.at);
        return;
    }
    const exact_attach::ExactHook hooks[] = {{{TIMER_RESET_RVA, TIMER_RESET}, timer_reset},
                                             {{REPLAY_WRITE_RVA, REPLAY_WRITE}, replay_write}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam auto reset timer"))
        return;
    void *const target = reinterpret_cast<void *>(read_extent.at);
    auto hook = safetyhook::InlineHook::create(target, reinterpret_cast<void *>(&on_replay_read));
    if (!hook) {
        swofty::log("[cap] %s refused: the replay read detour at 0x%llx failed", NAME, (unsigned long long)read_extent.at);
        return;
    }
    read_hook = new safetyhook::InlineHook(std::move(*hook));
    claims().add(NAME, "exact Steam auto reset replay read thunk", read_extent);
    swofty::log("[cap] %s attached: cars past the %llu reset timer entries skip the timer reset and replay clamping", NAME,
                (unsigned long long)STOCK_ENTRIES);
}

} // namespace auto_reset_clamp_attach
