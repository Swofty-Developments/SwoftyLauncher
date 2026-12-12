// The steering wheel shader system's protected bodies that read its count (plans_steering_wheel.cpp), each reached
// through one ordinary jmp thunk: vtable slot 14 (Steam 0x1457fa270), which unlinks the records and zeroes the count,
// and the car message handler slot 11 subscribes, a leaf no .pdata entry covers. Read on Steam 1.0.145.

// Slot 14's body reads the count at +0x4d and zeroes it at +0xfd; the handler compares a car index with it at +0xa.
constexpr Rewrite CLEAR_MOVES[] = {{0x4d, int32_t(COUNT), NEW_COUNT}, {0xfd, int32_t(COUNT), NEW_COUNT}};
constexpr Rewrite HANDLER_MOVES[] = {{0x0a, int32_t(COUNT), NEW_COUNT}};
constexpr cap::FnAt CLEAR_THUNK[] = {{Build::steam_1_0_145, 0x2f43660, "e9 1b 8e 42 0c"}};
constexpr cap::FnAt HANDLER_THUNK[] = {{Build::steam_1_0_145, 0x2f438f0, "e9 0b 9e 42 0c"}};
constexpr Port PORTS[] = {
    {.site = "steering wheel record clear (slot 14)",
     .length = 0x282,
     .hash = 0x89e77770283699c7ull,
     .sites = {},
     .rewrites = CLEAR_MOVES,
     .fn = {"<image>", CLEAR_THUNK}},
    {.site = "steering wheel car message handler",
     .length = 0x22,
     .hash = 0xddea76e08cffeea4ull,
     .sites = {},
     .rewrites = HANDLER_MOVES,
     .leaf = true,
     .fn = {"<image>", HANDLER_THUNK}},
};
