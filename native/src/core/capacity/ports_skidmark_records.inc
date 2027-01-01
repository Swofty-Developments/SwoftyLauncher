// The protected body that walks every skidmark record by a fixed end (plans_skidmark_records.cpp), reached through one
// ordinary jmp thunk. Read on Steam 1.0.145.

// The layer clear (thunk 0x144721530): the twin of 0x14472a290, it zeroes the five layer pointers of each record (+0xa8,
// +0x2d8, +0x508, +0x738, +0x968), one record a step, `cmp rax, 0x16200` at +0x175.
constexpr PortImm CLEAR_IMMS[] = {{0x175, STOCK_SIZE, GROWN_SIZE}};
constexpr cap::FnAt CLEAR_THUNK[] = {{Build::steam_1_0_145, 0x4721530, "e9 fb 7e 55 10"}};

constexpr Port PORTS[] = {
    {.site = "skidmark layer clear",
     .length = 0x19a,
     .hash = 0x4b43006557ebabdfull,
     .sites = {},
     .imms = CLEAR_IMMS,
     .fn = {"<image>", CLEAR_THUNK}},
};
