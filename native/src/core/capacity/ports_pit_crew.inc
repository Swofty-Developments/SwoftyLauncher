// Protected PitStopInstance car-cache consumers (plans_pit_crew.cpp): .data1 (.trace on Steam 1.0.145) bodies that
// read and fill [PitStopInstance + id*8 + 0x458] for any vehicle index below the live vehicle count. A third protected
// body (KB 0x147d75970, Steam 0x147c8aa60, thunk 0x1403b6bc0) indexes both VehicleHelperSystem (+0xa0) and
// PitStopInstance (+0x458), so vehicle_helper's port of that thunk redirects its +0x458 pair onto pit crew's extension
// when SWOFTY_CAP_PIT_CREW_PORTS=1 is set.

constexpr FnAt TYRE_VIS_THUNK_KB[] = {{Build::kb, 0x3acf50, "e9 ab 7e 9a 07"}};
constexpr FnAt TYRE_VIS_THUNK_STEAM[] = {{Build::steam_1_0_145, 0x3acf90, "e9 9b 33 8d 07"}};
constexpr FnAt CAR_SLOT_THUNK_KB[] = {{Build::kb, 0x3b7370, "e9 1b f9 9b 07"}};
constexpr FnAt CAR_SLOT_THUNK_STEAM[] = {{Build::steam_1_0_145, 0x3b73b0, "e9 2b 75 8d 07"}};

constexpr uint16_t TYRE_VIS_SITES_KB[] = {0x72, 0xfd};
constexpr uint16_t TYRE_VIS_SITES_STEAM[] = {0x75, 0xfd};
constexpr uint16_t CAR_SLOT_SITES_KB[] = {0x52, 0xdd};
constexpr uint16_t CAR_SLOT_SITES_STEAM[] = {0x5d, 0xdd};

constexpr Port CREW_PORTS_KB[] = {
    {.site = "pit crew tyre visibility callback",
     .length = 0x1a4,
     .hash = 0x494a37f8053106aaull,
     .sites = TYRE_VIS_SITES_KB,
     .fn = {"<image>", TYRE_VIS_THUNK_KB}},
    {.site = "pit crew active car lookup",
     .length = 0x1a8,
     .hash = 0x61951315f2151aebull,
     .sites = CAR_SLOT_SITES_KB,
     .fn = {"<image>", CAR_SLOT_THUNK_KB}},
};

constexpr Port CREW_PORTS_STEAM[] = {
    {.site = "pit crew tyre visibility callback",
     .length = 0x1a3,
     .hash = 0x5c370c7146b83f9eull,
     .sites = TYRE_VIS_SITES_STEAM,
     .fn = {"<image>", TYRE_VIS_THUNK_STEAM}},
    {.site = "pit crew active car lookup",
     .length = 0x198,
     .hash = 0x74b4733c36962af6ull,
     .sites = CAR_SLOT_SITES_STEAM,
     .fn = {"<image>", CAR_SLOT_THUNK_STEAM}},
};

static_assert(port::ports_ok(CREW_PORTS_KB) && port::ports_ok(CREW_PORTS_STEAM));
