// The ERS use data owner's .trace builders (plans_ers_use_data.cpp), each reached through one ordinary jmp thunk:
// vtable slots 8 and 10 of the stuck monitor (Steam 0x1457931e0) and slot 8 of the overtake tracker (0x145793250), a
// leaf no .pdata entry covers. Read on Steam 1.0.145.

constexpr FnAt MONITOR_THUNK_A[] = {{Build::steam_1_0_145, 0x25c3820, "e9 0b 30 66 0a"}};
constexpr FnAt MONITOR_THUNK_B[] = {{Build::steam_1_0_145, 0x25c3980, "e9 4b 4a 66 0a"}};
constexpr FnAt TRACKER_THUNK[] = {{Build::steam_1_0_145, 0x25235a0, "e9 9b ef 4b 0a"}};
constexpr Port MONITOR_PORTS[] = {
    {.site = "stuck monitor build (slot 8)",
     .length = 0x14e,
     .hash = 0x9ecda9c02e4bec28ull,
     .sites = MONITOR_SITES,
     .fn = {"<image>", MONITOR_THUNK_A}},
    {.site = "stuck monitor build (slot 10)",
     .length = 0x14e,
     .hash = 0x95d84be707be05a7ull,
     .sites = MONITOR_SITES,
     .fn = {"<image>", MONITOR_THUNK_B}},
};
constexpr Port TRACKER_PORTS[] = {
    {.site = "overtake tracker build (slot 8)",
     .length = 0x6f,
     .hash = 0x2e6b5451f6a77975ull,
     .sites = TRACKER_SITES,
     .leaf = true,
     .fn = {"<image>", TRACKER_THUNK}},
};
static_assert(port::ports_ok(MONITOR_PORTS) && port::ports_ok(TRACKER_PORTS));
