// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The session module that Game_GameModule_OnSessionEnter calls through vtable +0x58 (0x14d142560) keeps a flag
// record of 0x20 bytes per vehicle at [this+0x58], vehicle n in slot n + 1. The record array holds 27 slots (the
// module's own clear loop walks slots 1 to 26), but its two vehicle loops run up to the size of the vehicle list at
// [this+0x48]: one clears flag bits at +0x8, +0xd, +0x11 and +0x15 of each slot, the other zeroes +0xc and sets bit 0
// of +0x9, +0x11 and +0x15. With 28 cars and the safety car the slots of vehicles 26 to 28 lie past the array, and
// the set bit lands in the next heap block (the intermittent OnStateExit fault on a pointer whose byte 5 is 1, runs
// 20261212-201853-f1 and -215610-f1). With 32 cars it lands in the vehicle vector at [[this+0x40]+0x30] that the same
// loop then reads (run 20261212-222607-f1, OnSessionEnter+0x249).
//
// The same two loops are in Game_SessionMsg_Handle_SetClearSlotFlagBits (0x142907ce0), and the set loop again in the
// message handler 0x14d13eb40 (run 20261212-224918-f1, +0x12e). A per-vehicle path at 0x142973dd9 and 0x142973ed3
// sets and clears the bits of one vehicle's slot (id at [rsi+0x3b]) through the global records pointer 0x146070c28.
// Game_ErsSystem_Update (0x14251a3c0) sets and clears bit 0x200 of +0x44 past the record of each car by id through
// the same pointer. The records belong to the EngineModeAvailabilityManager (0x368 bytes, 26 records; lane scan).
// The loop hooks bound each loop count at the 26 vehicles the slots hold, and the per-vehicle hooks skip the writes
// for a vehicle id of 26 or more, so vehicles from 26 on get no flag record until a plan grows the array. When the
// engine mode records plan applies (plans_engine_modes.cpp, SWOFTY_CAP_ENGINE_MODES=1) the array holds 64 records and
// the clamp stands down.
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
constexpr uint8_t ONE_SET[] = {0x48, 0x8b, 0x05, 0x48, 0xce, 0x6f, 0x03};
constexpr uint8_t ONE_SET_ID[] = {0x0f, 0xb6, 0x4e, 0x3b};
constexpr uint8_t ONE_CLEAR[] = {0x48, 0x8b, 0x0d, 0x4e, 0xcd, 0x6f, 0x03};
constexpr uint8_t ONE_CLEAR_FLAG[] = {0x83, 0x4c, 0x01, 0x38, 0x01};
constexpr uint8_t ONE_DONE[] = {0x48, 0x8b, 0x86, 0xa0, 0x00, 0x00, 0x00};
constexpr uintptr_t CLEAR_BOUND_RVA = 0xd14268e;
constexpr uintptr_t SET_BOUND_RVA = 0xd1426d0;
constexpr uintptr_t CLEAR_RECORDS_RVA = 0xd142660;
constexpr uintptr_t SET_RECORDS_RVA = 0xd1426dc;
constexpr uintptr_t SET_FLAG_RVA = 0xd1426e7;
constexpr uintptr_t DONE_RVA = 0xd142731;
constexpr uintptr_t MSG_CLEAR_BOUND_RVA = 0x2907e0e;
constexpr uintptr_t MSG_SET_BOUND_RVA = 0x2907e50;
constexpr uintptr_t MSG_CLEAR_RECORDS_RVA = 0x2907de0;
constexpr uintptr_t MSG_SET_RECORDS_RVA = 0x2907e5c;
constexpr uintptr_t TWIN_SET_BOUND_RVA = 0xd13ec28;
constexpr uintptr_t TWIN_SET_RECORDS_RVA = 0xd13ec34;
constexpr uintptr_t ONE_SET_RVA = 0x2973dd9;
constexpr uintptr_t ONE_SET_ID_RVA = 0x2973de0;
constexpr uintptr_t ONE_SET_DONE_RVA = 0x2973dfc;
constexpr uintptr_t ONE_CLEAR_RVA = 0x2973ed3;
constexpr uintptr_t ONE_CLEAR_FLAG_RVA = 0x2973ede;
constexpr uintptr_t ONE_CLEAR_DONE_RVA = 0x2973ef2;
constexpr uint8_t ERS_SET[] = {0x48, 0x8b, 0x0d, 0xe9, 0x66, 0xb5, 0x03};
constexpr uint8_t ERS_CLEAR[] = {0x48, 0x8b, 0x0d, 0xcd, 0x66, 0xb5, 0x03};
constexpr uint8_t ERS_ID[] = {0x0f, 0xb6, 0x80, 0xe8, 0x00, 0x00, 0x00};
constexpr uint8_t ERS_SET_FLAG[] = {0x81, 0x4c, 0x01, 0x44, 0x00, 0x02, 0x00, 0x00};
constexpr uint8_t ERS_CLEAR_FLAG[] = {0x81, 0x64, 0x01, 0x44, 0xff, 0xfd, 0xff, 0xff};
constexpr uint8_t ERS_DONE[] = {0x41, 0x88, 0x7f, 0x36};
constexpr uintptr_t ERS_SET_RVA = 0x251a538;
constexpr uintptr_t ERS_SET_ID_RVA = 0x251a53f;
constexpr uintptr_t ERS_SET_FLAG_RVA = 0x251a54a;
constexpr uintptr_t ERS_CLEAR_RVA = 0x251a554;
constexpr uintptr_t ERS_CLEAR_ID_RVA = 0x251a55b;
constexpr uintptr_t ERS_CLEAR_FLAG_RVA = 0x251a566;
constexpr uintptr_t ERS_DONE_RVA = 0x251a56e;

std::atomic<bool> said{};
std::atomic<bool> said_one{};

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

bool one_past(const safetyhook::Context &c)
{
    const uint64_t id = *reinterpret_cast<const uint8_t *>(c.rsi + 0x3b);
    if (id < VEHICLES)
        return false;
    if (!said_one.exchange(true))
        swofty::log("[cap] %s: vehicle %llu has no flag record to set or clear (logged once)", NAME, (unsigned long long)id);
    return true;
}

void one_set(safetyhook::Context &c)
{
    if (one_past(c))
        c.rip = image_base() + ONE_SET_DONE_RVA;
}

void one_clear(safetyhook::Context &c)
{
    if (one_past(c))
        c.rip = image_base() + ONE_CLEAR_DONE_RVA;
}

void ers_flag(safetyhook::Context &c)
{
    const uint64_t id = *reinterpret_cast<const uint8_t *>(c.rax + 0xe8);
    if (id < VEHICLES)
        return;
    c.rip = image_base() + ERS_DONE_RVA;
    if (!said_one.exchange(true))
        swofty::log("[cap] %s: vehicle %llu has no flag record to set or clear (logged once)", NAME, (unsigned long long)id);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_SESSION_FLAG_SLOTS_CLAMP"))
        return;
    if (cap::applied(cap::engine_modes::plan)) {
        swofty::log("[cap] %s stands down: the engine mode records plan holds %u records", NAME, cap::VEHICLES);
        return;
    }
    const exact_attach::ExactBytes checks[] = {{CLEAR_RECORDS_RVA, CLEAR_RECORDS},
                                               {SET_RECORDS_RVA, SET_RECORDS},
                                               {SET_FLAG_RVA, SET_FLAG},
                                               {DONE_RVA, DONE},
                                               {MSG_CLEAR_RECORDS_RVA, CLEAR_RECORDS},
                                               {MSG_SET_RECORDS_RVA, SET_RECORDS},
                                               {TWIN_SET_RECORDS_RVA, SET_RECORDS},
                                               {ONE_SET_ID_RVA, ONE_SET_ID},
                                               {ONE_SET_DONE_RVA, ONE_DONE},
                                               {ONE_CLEAR_FLAG_RVA, ONE_CLEAR_FLAG},
                                               {ONE_CLEAR_DONE_RVA, ONE_DONE},
                                               {ERS_SET_ID_RVA, ERS_ID},
                                               {ERS_SET_FLAG_RVA, ERS_SET_FLAG},
                                               {ERS_CLEAR_ID_RVA, ERS_ID},
                                               {ERS_CLEAR_FLAG_RVA, ERS_CLEAR_FLAG},
                                               {ERS_DONE_RVA, ERS_DONE}};
    const exact_attach::ExactHook hooks[] = {{{CLEAR_BOUND_RVA, CLEAR_BOUND}, clear_bound},
                                             {{SET_BOUND_RVA, SET_BOUND}, set_bound},
                                             {{MSG_CLEAR_BOUND_RVA, CLEAR_BOUND}, clear_bound},
                                             {{MSG_SET_BOUND_RVA, SET_BOUND}, set_bound},
                                             {{TWIN_SET_BOUND_RVA, SET_BOUND}, set_bound},
                                             {{ONE_SET_RVA, ONE_SET}, one_set},
                                             {{ONE_CLEAR_RVA, ONE_CLEAR}, one_clear},
                                             {{ERS_SET_RVA, ERS_SET}, ers_flag},
                                             {{ERS_CLEAR_RVA, ERS_CLEAR}, ers_flag}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam session flag record loops"))
        return;
    swofty::log("[cap] %s attached: 5 vehicle loops stop at the %llu vehicles the flag records hold, 4 per-vehicle "
                "writes skip the vehicles past them",
                NAME, (unsigned long long)VEHICLES);
}

} // namespace session_flag_slots_clamp_attach
