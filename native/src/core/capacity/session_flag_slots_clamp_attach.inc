// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The session module that Game_GameModule_OnSessionEnter calls through vtable +0x58 (0x14d142560) keeps a flag
// record of 0x20 bytes per vehicle at [this+0x58], vehicle n in slot n + 1. The record array holds 27 slots (the
// module's own clear loop walks slots 1 to 26), but its two vehicle loops run up to the size of the vehicle list at
// [this+0x48]: one clears flag bits at +0x8, +0xd, +0x11 and +0x15 of each slot, the other zeroes +0xc and sets bit 0
// of +0x9, +0x11 and +0x15. With 28 cars and the safety car the slots of vehicles 26 to 28 lie past the array, and
// the set bit lands in the next heap block (the intermittent OnStateExit fault on a pointer whose byte 5 is 1, runs
// 20261212-201853-f1 and -215610-f1). With 32 cars it lands in the vehicle vector at [[this+0x40]+0x30] that the same
// loop then reads (run 20261212-222607-f1, OnSessionEnter+0x249). Both hooks bound the loop count at the 26 vehicles
// the slots hold, so vehicles from 26 on get no flag record until a plan grows the array.
//
// SWOFTY_CAP_SESSION_FLAG_SLOTS_CLAMP=1 turns it on (off by default).
namespace session_flag_slots_clamp_attach {

constexpr const char *NAME = "session flag slots clamp";
constexpr uint64_t VEHICLES = 26;

constexpr uint8_t CLEAR_BOUND[] = {0x41, 0x0f, 0xb6, 0xd0, 0x48, 0x83, 0xc0, 0x20};
constexpr uint8_t SET_BOUND[] = {0x0f, 0xb6, 0xc1, 0x48, 0x83, 0xc7, 0x20};
constexpr uint8_t CLEAR_RECORDS[] = {0x48, 0x8b, 0x56, 0x58};
constexpr uint8_t SET_RECORDS[] = {0x48, 0x8b, 0x46, 0x58, 0x83, 0x7c, 0x38, 0xf8, 0x00};
constexpr uint8_t SET_FLAG[] = {0x80, 0x4c, 0x38, 0xf5, 0x01};
constexpr uint8_t DONE[] = {0x48, 0x83, 0xc4, 0x20, 0x5b, 0x5f, 0x5e, 0xc3};
constexpr uintptr_t CLEAR_BOUND_RVA = 0xd14268e;
constexpr uintptr_t SET_BOUND_RVA = 0xd1426d0;
constexpr uintptr_t CLEAR_RECORDS_RVA = 0xd142660;
constexpr uintptr_t SET_RECORDS_RVA = 0xd1426dc;
constexpr uintptr_t SET_FLAG_RVA = 0xd1426e7;
constexpr uintptr_t DONE_RVA = 0xd142731;

std::atomic<bool> said{};

void report(uint64_t vehicles)
{
    if (!said.exchange(true))
        swofty::log("[cap] %s: a vehicle list of %llu, the flag records hold %llu; the vehicles from %llu get none (logged "
                    "once)",
                    NAME, (unsigned long long)vehicles, (unsigned long long)VEHICLES, (unsigned long long)VEHICLES);
}

void clear_bound(safetyhook::Context &c)
{
    const uint64_t vehicles = c.r8 & 0xff;
    if (vehicles <= VEHICLES)
        return;
    c.r8 = (c.r8 & ~0xffull) | VEHICLES;
    report(vehicles);
}

void set_bound(safetyhook::Context &c)
{
    const uint64_t vehicles = c.rcx & 0xff;
    if (vehicles <= VEHICLES)
        return;
    c.rcx = (c.rcx & ~0xffull) | VEHICLES;
    report(vehicles);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_SESSION_FLAG_SLOTS_CLAMP"))
        return;
    const exact_attach::ExactBytes checks[] = {
        {CLEAR_RECORDS_RVA, CLEAR_RECORDS}, {SET_RECORDS_RVA, SET_RECORDS}, {SET_FLAG_RVA, SET_FLAG}, {DONE_RVA, DONE}};
    const exact_attach::ExactHook hooks[] = {{{CLEAR_BOUND_RVA, CLEAR_BOUND}, clear_bound},
                                             {{SET_BOUND_RVA, SET_BOUND}, set_bound}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam session flag record loops"))
        return;
    swofty::log("[cap] %s attached: both vehicle loops stop at the %llu vehicles the flag records hold", NAME,
                (unsigned long long)VEHICLES);
}

} // namespace session_flag_slots_clamp_attach
