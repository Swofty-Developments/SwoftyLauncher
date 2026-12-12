// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The auto reset to track system (vtable 0x1457f63a0) keeps 27 per-car entries of 0x18 bytes at +0xe0: a flag at
// +0xe8 and a timer at +0xec. Game_AutoResetToTrack_StartTimer (0x142f037a0) walks every car, and for a car past the
// entries (`cmp r12b, 0x1a; ja` at 0x142f03ae7 and 0x142f03b19) it jumps to the shared timer reset at 0x142f038a0,
// which writes -1.0f to entry i's timer with no bound: 28 cars or more write past the entries into the system's later
// members. The hook sits on that store and skips it for a car past the entries, so such a car keeps no reset timer
// until the entries grow; the cars inside the entries reset as before.
//
// SWOFTY_CAP_AUTO_RESET_CLAMP=1 turns it on (off by default), on the exact Steam 1.0.145 image.
namespace auto_reset_clamp_attach {

constexpr const char *NAME = "auto reset to track clamp";
constexpr uint64_t STOCK_ENTRIES = 27;

constexpr uint8_t TIMER_RESET[] = {0x4b, 0x8d, 0x04, 0x64, 0xc7, 0x84, 0xc7, 0xec, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0xbf};
constexpr uint8_t NEXT_CAR[] = {0x48, 0x8b, 0x87, 0xb0, 0x00, 0x00, 0x00};
constexpr uint8_t BOUND_HELD[] = {0x41, 0x80, 0xfc, 0x1a, 0x0f, 0x87, 0xaf, 0xfd, 0xff, 0xff};
constexpr uint8_t BOUND_FREE[] = {0x41, 0x80, 0xfc, 0x1a, 0x0f, 0x87, 0x7d, 0xfd, 0xff, 0xff};
constexpr uintptr_t TIMER_RESET_RVA = 0x2f038a0, NEXT_CAR_RVA = 0x2f038af;
constexpr uintptr_t BOUND_HELD_RVA = 0x2f03ae7, BOUND_FREE_RVA = 0x2f03b19;

std::atomic<bool> reported{};

void timer_reset(safetyhook::Context &c)
{
    if (c.r12 < STOCK_ENTRIES)
        return;
    c.rip = image_base() + NEXT_CAR_RVA;
    if (!reported.exchange(true))
        swofty::log("[cap] %s: car %llu has no reset timer entry (%llu entries; logged once)", NAME, (unsigned long long)c.r12,
                    (unsigned long long)STOCK_ENTRIES);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_AUTO_RESET_CLAMP"))
        return;
    const exact_attach::ExactBytes checks[] = {
        {NEXT_CAR_RVA, NEXT_CAR}, {BOUND_HELD_RVA, BOUND_HELD}, {BOUND_FREE_RVA, BOUND_FREE}};
    const exact_attach::ExactHook hooks[] = {{{TIMER_RESET_RVA, TIMER_RESET}, timer_reset}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam auto reset timer"))
        return;
    swofty::log("[cap] %s attached: cars past the %llu reset timer entries skip the timer reset", NAME,
                (unsigned long long)STOCK_ENTRIES);
}

} // namespace auto_reset_clamp_attach
