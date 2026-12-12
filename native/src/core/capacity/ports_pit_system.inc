// The system plan's port (plans_pit.cpp): the body of Game_PitLane_IsBoxSafeToCross in .data1 (thunk KB 0x1434c43c0,
// Steam 0x1434c6940), which Game_PitLane_HandleEnterPitBox and Game_PitLane_BuildBoxExitSpline call with the box next to
// a car's (box + 1 or - 1 by the lane's direction, mgr + 0xc2a) before the car crosses it. The body answers safe for
// any box past 11; for a box up to 11 it finds the team whose garage slot ([team + 0x60]) is that box and reads both of
// its cars' states from the system's pairs ([[mgr + 0xae8] + 0x68 + id * 0x10] + 4), skipping a car past id 26 as one
// that is not in its box. The port checks every team box up to SAFETY_CAR_BOX - 1 and every id up to VEHICLES - 1, and
// its two pair reads index the pair extension. Read on the KB build and Steam 1.0.145, whose bodies differ in length and
// offsets (the KB's stride is an obfuscated imul, Steam's a shl).

constexpr FnAt SAFE_THUNK_KB[] = {{Build::kb, 0x34c43c0, "e9 4b 25 f4 0c"}};
constexpr FnAt SAFE_THUNK_STEAM[] = {{Build::steam_1_0_145, 0x34c6940, "e9 eb 4a 9f 0c"}};

constexpr uint32_t LAST_TEAM_BOX = SAFETY_CAR_BOX - 1, LAST_ID = VEHICLES - 1;

constexpr uint16_t SAFE_SITES_KB[] = {0x8e, 0xba};
constexpr PortImm SAFE_IMMS_KB[] = {{0x0a, 0xb, LAST_TEAM_BOX}, {0x75, 0x1a, LAST_ID}, {0xb0, 0x1a, LAST_ID}};
constexpr uint16_t SAFE_SITES_STEAM[] = {0x7b, 0x9a};
constexpr PortImm SAFE_IMMS_STEAM[] = {{0x0a, 0xb, LAST_TEAM_BOX}, {0x6e, 0x1a, LAST_ID}, {0x90, 0x1a, LAST_ID}};

constexpr Port SAFE_PORTS_KB[] = {{.site = "box safe to cross",
                                   .length = 0x190,
                                   .hash = 0x3f28c95dd4bc5cf4ull,
                                   .sites = SAFE_SITES_KB,
                                   .imms = SAFE_IMMS_KB,
                                   .fn = {"<image>", SAFE_THUNK_KB}}};
constexpr Port SAFE_PORTS_STEAM[] = {{.site = "box safe to cross",
                                      .length = 0x150,
                                      .hash = 0xb8b50e153f0a2845ull,
                                      .sites = SAFE_SITES_STEAM,
                                      .imms = SAFE_IMMS_STEAM,
                                      .fn = {"<image>", SAFE_THUNK_STEAM}}};
static_assert(port::ports_ok(SAFE_PORTS_KB) && port::ports_ok(SAFE_PORTS_STEAM));
static_assert(LAST_TEAM_BOX <= 0x7f && LAST_ID <= 0x7f, "the bounds are sign-extended 8-bit immediates");
