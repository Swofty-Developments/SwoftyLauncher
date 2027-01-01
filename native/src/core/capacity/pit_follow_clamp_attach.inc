// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Game_PitLane_UpdateVehicleFollowLimit (0x1434bfa30) walks the pit system's 16-byte car-state pairs with a stepped
// pointer (`inc r14; add rdi, 0x10`) up to the entry count and skipped the entries past 26 (`cmp r14, 0x1a; ja`). The
// pit manager plan raises that bound to 63, but the stepped pointer still runs over the 27 stock pairs, so with 28 cars
// and the safety car entry 27 reads a null pair (run 20261212-215119-f1, at session ready). The hook sends the entries
// from 27 on back to the walk's next step, as the stock bound did, so the cars past 26 get no follow limit in the pit
// lane until the pit plan moves that walk onto its extension.
//
// SWOFTY_CAP_PIT_FOLLOW_CLAMP=1 turns it on (off by default).
namespace pit_follow_clamp_attach {

constexpr const char *NAME = "pit lane follow limit clamp";
constexpr uint64_t PAIRS = 27;

constexpr uint8_t WALK_NEXT[] = {0x49, 0xff, 0xc6, 0x48, 0x83, 0xc7, 0x10, 0x4c, 0x39, 0xf3};
constexpr uint8_t PAIR_READ[] = {0x4c, 0x8b, 0x3f, 0x45, 0x8b, 0x7f, 0x04};
constexpr uint8_t SKIP_SELF[] = {0x4d, 0x39, 0xf1, 0x74, 0xeb};
constexpr uintptr_t WALK_NEXT_RVA = 0x34bfba0;
constexpr uintptr_t PAIR_READ_RVA = 0x34bfbbb;
constexpr uintptr_t SKIP_SELF_RVA = 0x34bfbb0;

std::atomic<bool> said{};

void pair_read(safetyhook::Context &c)
{
    if (c.r14 < PAIRS)
        return;
    c.rip = image_base() + WALK_NEXT_RVA;
    if (!said.exchange(true))
        swofty::log("[cap] %s: entry %llu of the pit lane walk gets no follow limit (the pairs hold %llu; logged once)", NAME,
                    (unsigned long long)c.r14, (unsigned long long)PAIRS);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_PIT_FOLLOW_CLAMP"))
        return;
    const exact_attach::ExactBytes checks[] = {{WALK_NEXT_RVA, WALK_NEXT}, {SKIP_SELF_RVA, SKIP_SELF}};
    const exact_attach::ExactHook hooks[] = {{{PAIR_READ_RVA, PAIR_READ}, pair_read}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam pit lane follow limit walk"))
        return;
    swofty::log("[cap] %s attached: the walk's entries from %llu on take the next step", NAME, (unsigned long long)PAIRS);
}

} // namespace pit_follow_clamp_attach
