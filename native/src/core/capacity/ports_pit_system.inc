// The system plan's ports (plans_pit.cpp): pit lane bodies in .data1 (.trace on Steam 1.0.145) that read a car state
// from the system's pairs, [sys + 0x68 + id * 0x10], for an id the manager plan's raised bounds now let past 26. Each
// port's pair reads index the pair extension. Read on the KB build and Steam 1.0.145, whose bodies differ in length and
// offsets.
//
// Game_PitLane_IsBoxSafeToCross (thunk KB 0x1434c43c0, Steam 0x1434c6940), which Game_PitLane_HandleEnterPitBox and
// Game_PitLane_BuildBoxExitSpline call with the box next to a car's (box + 1 or - 1 by the lane's direction, mgr +
// 0xc2a) before the car crosses it. The body answers safe for any box past 11; for a box up to 11 it finds the team
// whose garage slot ([team + 0x60]) is that box and reads both of its cars' states ([[mgr + 0xae8] + 0x68 + id * 0x10]
// + 4), skipping a car past id 26 as one that is not in its box. The port checks every team box up to SAFETY_CAR_BOX - 1
// and every id up to VEHICLES - 1. The KB's stride is an obfuscated imul, Steam's a shl.
//
// The pit lane's message 0x26 handler (thunk KB 0x1434c4280, Steam 0x1434c6800), which Game_PitLane_UpdateMovement,
// Game_PitLane_VehicleEnteringInternal, Game_PitLane_EnterLimitZone and Game_PitLane_ExitLimitZone call. For message
// 0x26 it copies the car state's +0x20 of the message's vehicle ([msg + 0x10]) into the message with no bound, so a
// vehicle past 26 read a garage word as its car state and faulted on it.
//
// The garage crew event poster (thunk KB 0x1434bf1d0, Steam 0x1434c1750), which Game_PitLane_UpdateMovement and
// Game_PitLane_PutVehicleInPitBox call. With the pit lane's log channel on it logs the vehicle's car state before its
// bound; the bound (26) that keeps MessageTriggerGarageCrewEvent from vehicles 27 and up stays.

constexpr FnAt SAFE_THUNK_KB[] = {{Build::kb, 0x34c43c0, "e9 4b 25 f4 0c"}};
constexpr FnAt SAFE_THUNK_STEAM[] = {{Build::steam_1_0_145, 0x34c6940, "e9 eb 4a 9f 0c"}};
constexpr FnAt ENTER_THUNK_KB[] = {{Build::kb, 0x34c4280, "e9 7b 14 f4 0c"}};
constexpr FnAt ENTER_THUNK_STEAM[] = {{Build::steam_1_0_145, 0x34c6800, "e9 eb 34 9f 0c"}};
constexpr FnAt CREW_EVENT_THUNK_KB[] = {{Build::kb, 0x34bf1d0, "e9 6b bc f2 0c"}};
constexpr FnAt CREW_EVENT_THUNK_STEAM[] = {{Build::steam_1_0_145, 0x34c1750, "e9 1b db 9e 0c"}};

constexpr uint32_t LAST_TEAM_BOX = SAFETY_CAR_BOX - 1, LAST_ID = VEHICLES - 1;

constexpr uint16_t SAFE_SITES_KB[] = {0x8e, 0xba};
constexpr PortImm SAFE_IMMS_KB[] = {{0x0a, 0xb, LAST_TEAM_BOX}, {0x75, 0x1a, LAST_ID}, {0xb0, 0x1a, LAST_ID}};
constexpr uint16_t SAFE_SITES_STEAM[] = {0x7b, 0x9a};
constexpr PortImm SAFE_IMMS_STEAM[] = {{0x0a, 0xb, LAST_TEAM_BOX}, {0x6e, 0x1a, LAST_ID}, {0x90, 0x1a, LAST_ID}};
constexpr uint16_t ENTER_SITES[] = {0x50};
constexpr uint16_t CREW_EVENT_SITES_KB[] = {0xca};
constexpr uint16_t CREW_EVENT_SITES_STEAM[] = {0xbf};

constexpr Port SYSTEM_PORTS_KB[] = {{.site = "box safe to cross",
                                     .length = 0x190,
                                     .hash = 0x3f28c95dd4bc5cf4ull,
                                     .sites = SAFE_SITES_KB,
                                     .imms = SAFE_IMMS_KB,
                                     .fn = {"<image>", SAFE_THUNK_KB}},
                                    {.site = "pit lane message 0x26",
                                     .length = 0x13e,
                                     .hash = 0x7ee12bc71ae23d14ull,
                                     .sites = ENTER_SITES,
                                     .fn = {"<image>", ENTER_THUNK_KB}},
                                    {.site = "garage crew event",
                                     .length = 0x10b,
                                     .hash = 0x95e012126643259full,
                                     .sites = CREW_EVENT_SITES_KB,
                                     .fn = {"<image>", CREW_EVENT_THUNK_KB}}};
constexpr Port SYSTEM_PORTS_STEAM[] = {{.site = "box safe to cross",
                                        .length = 0x150,
                                        .hash = 0xb8b50e153f0a2845ull,
                                        .sites = SAFE_SITES_STEAM,
                                        .imms = SAFE_IMMS_STEAM,
                                        .fn = {"<image>", SAFE_THUNK_STEAM}},
                                       {.site = "pit lane message 0x26",
                                        .length = 0x145,
                                        .hash = 0x60f0bafb68a46ca7ull,
                                        .sites = ENTER_SITES,
                                        .fn = {"<image>", ENTER_THUNK_STEAM}},
                                       {.site = "garage crew event",
                                        .length = 0x100,
                                        .hash = 0x107448ca5dfce3acull,
                                        .sites = CREW_EVENT_SITES_STEAM,
                                        .fn = {"<image>", CREW_EVENT_THUNK_STEAM}}};
static_assert(port::ports_ok(SYSTEM_PORTS_KB) && port::ports_ok(SYSTEM_PORTS_STEAM));
static_assert(LAST_TEAM_BOX <= 0x7f && LAST_ID <= 0x7f, "the bounds are sign-extended 8-bit immediates");
