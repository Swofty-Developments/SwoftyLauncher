// The manager plan's box bodies (plans_pit.cpp), each reached through one ordinary jmp thunk: the box writer (thunk
// KB 0x1434c6900, Steam 0x1434c8e80), which Game_PitLane_UpdateMovement calls once per box to store the box's pose
// in its record, and the box pose reader (thunk KB 0x1434c6ba0, Steam 0x1434c9120), which reads a box's record and
// caches its spline handle. Their record sites index the box record extension, their handle sites the box handle
// extension, and their safety car box compares and loads change from 12 to SAFETY_CAR_BOX. Read on the KB build and
// Steam 1.0.145, whose bodies differ in length and offsets.

constexpr FnAt WRITER_THUNK_KB[] = {{Build::kb, 0x34c6900, "e9 cb 5f f4 0c"}};
constexpr FnAt POSE_THUNK_KB[] = {{Build::kb, 0x34c6ba0, "e9 7b b1 f4 0c"}};
constexpr FnAt WRITER_THUNK_STEAM[] = {{Build::steam_1_0_145, 0x34c8e80, "e9 fb 82 9f 0c"}};
constexpr FnAt POSE_THUNK_STEAM[] = {{Build::steam_1_0_145, 0x34c9120, "e9 6b e3 9f 0c"}};

constexpr uint8_t R = MANAGER_BOX_RECORDS_X, H = MANAGER_BOX_HANDLES_X;
constexpr uint32_t SC = SAFETY_CAR_BOX;

constexpr uint16_t WRITER_SITES_KB[] = {0x1a6, 0x1ac, 0x1b2, 0x1b8};
constexpr PortImm WRITER_IMMS_KB[] = {{0x31, 0xc, SC}};
constexpr uint16_t POSE_SITES_KB[] = {0x84, 0x8a, 0x94, 0x11d, 0x176, 0x19c};
constexpr uint8_t POSE_TABLES_KB[] = {R, R, R, H, R, H};
constexpr PortImm POSE_IMMS_KB[] = {{0x21, 0xc, SC}, {0x2d, 0xc, SC}, {0x12e, 0xc, SC}};

constexpr uint16_t WRITER_SITES_STEAM[] = {0x1a0, 0x1a6, 0x1ac, 0x1b2};
constexpr PortImm WRITER_IMMS_STEAM[] = {{0x31, 0xc, SC}};
constexpr uint16_t POSE_SITES_STEAM[] = {0x84, 0x8a, 0x94, 0x124, 0x173, 0x1a6};
constexpr uint8_t POSE_TABLES_STEAM[] = {R, R, R, H, R, H};
constexpr PortImm POSE_IMMS_STEAM[] = {{0x21, 0xc, SC}, {0x2d, 0xc, SC}, {0x135, 0xc, SC}};

constexpr Port BOX_PORTS_KB[] = {
    {.site = "box writer",
     .length = 0x2a1,
     .hash = 0x4e78f854fdfba817ull,
     .sites = WRITER_SITES_KB,
     .imms = WRITER_IMMS_KB,
     .fn = {"<image>", WRITER_THUNK_KB}},
    {.site = "box pose",
     .length = 0x268,
     .hash = 0x57b484566df2cb63ull,
     .sites = POSE_SITES_KB,
     .site_extensions = POSE_TABLES_KB,
     .imms = POSE_IMMS_KB,
     .fn = {"<image>", POSE_THUNK_KB}},
};
constexpr Port BOX_PORTS_STEAM[] = {
    {.site = "box writer",
     .length = 0x29b,
     .hash = 0x3d9201f5d3497f8bull,
     .sites = WRITER_SITES_STEAM,
     .imms = WRITER_IMMS_STEAM,
     .fn = {"<image>", WRITER_THUNK_STEAM}},
    {.site = "box pose",
     .length = 0x27c,
     .hash = 0x3c5c81eeb65e93abull,
     .sites = POSE_SITES_STEAM,
     .site_extensions = POSE_TABLES_STEAM,
     .imms = POSE_IMMS_STEAM,
     .fn = {"<image>", POSE_THUNK_STEAM}},
};
static_assert(port::ports_ok(BOX_PORTS_KB) && port::ports_ok(BOX_PORTS_STEAM));
