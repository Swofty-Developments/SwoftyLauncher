// The protected bodies that walk all of the EngineModeAvailabilityManager's records by a fixed end
// (plans_engine_modes.cpp), each reached through one ordinary jmp thunk. Read on Steam 1.0.145.

// The AvailableFuelMixSubsystem's session enter body (thunk 0x142908180, the code Game_GameModule_OnSessionEnter+0x249
// reaches): when the session's option at +0x108 is set, its fixed walk clears bit 8 of each record's dword +4, two
// records a step, `cmp rcx, 0x38c` at +0xce. Its two vehicle loops run to the vehicle list's size and need no change.
constexpr PortImm SUBSYSTEM_IMMS[] = {{0xce, WALK_END, GROWN_WALK_END}};
constexpr cap::FnAt SUBSYSTEM_THUNK[] = {{Build::steam_1_0_145, 0x2908180, "e9 db a3 83 0a"}};

// Vtable slot 14 (thunk 0x142454740): zeroes the records, memset(this + 0x28, 0, 0x340) with the start offset read
// from an obfuscated constant (it is 0x28), `mov r8d, 0x340` at +0x17, then subscribes the owner to message 0x63.
constexpr PortImm RESET_IMMS[] = {{0x17, STOCK_BYTES, GROWN_BYTES}};
constexpr cap::FnAt RESET_THUNK[] = {{Build::steam_1_0_145, 0x2454740, "e9 eb 6d 30 0a"}};

// The session type handler (thunk 0x142c78b80, a leaf no .pdata entry covers): by the session type at [rdx+4] it sets
// lock reason bit 3 in the low byte of record dwords +8 to +0x18 for every record, eleven walks of two records a step
// that start at 0x50 to 0x60 and end 0x340 later (one start comes from an obfuscated constant, 0x54).
constexpr PortImm walk(uint16_t at, uint32_t start)
{
    return {at, start + STOCK_RECORDS / 2 * WALK_STEP, start + VEHICLES / 2 * WALK_STEP};
}
constexpr PortImm HANDLER_IMMS[] = {walk(0x2d, 0x50),  walk(0x5d, 0x54),  walk(0x8d, 0x50),  walk(0xbd, 0x54),
                                    walk(0xed, 0x50),  walk(0x11d, 0x54), walk(0x14d, 0x50), walk(0x17d, 0x54),
                                    walk(0x1ad, 0x58), walk(0x1dd, 0x5c), walk(0x20d, 0x60)};
static_assert(HANDLER_IMMS[0].old == 0x390 && HANDLER_IMMS[10].old == 0x3a0 && HANDLER_IMMS[10].value == 0x860);
constexpr cap::FnAt HANDLER_THUNK[] = {{Build::steam_1_0_145, 0x2c78b80, "e9 0b f3 4f 0b"}};

constexpr Port PORTS[] = {
    {.site = "AvailableFuelMixSubsystem session enter",
     .length = 0x1d9,
     .hash = 0xf0d4e4e3f472b87cull,
     .sites = {},
     .imms = SUBSYSTEM_IMMS,
     .fn = {"<image>", SUBSYSTEM_THUNK}},
    {.site = "engine mode records reset (slot 14)",
     .length = 0xe5,
     .hash = 0x0c8e4d3a7b4eadedull,
     .sites = {},
     .imms = RESET_IMMS,
     .fn = {"<image>", RESET_THUNK}},
    {.site = "engine mode session type locks",
     .length = 0x216,
     .hash = 0x95e82caf76a34e5full,
     .sites = {},
     .imms = HANDLER_IMMS,
     .leaf = true,
     .fn = {"<image>", HANDLER_THUNK}},
};
