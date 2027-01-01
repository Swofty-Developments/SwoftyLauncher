// Generated from the Steam 1.0.145 scan of the FormationLapLogicSystem per-vehicle cache (the GT3 repo's
// build/scan/sites_tether_fll.tsv and lanes/sixty-helper.md): the protected body that indexes the cache, reached
// through one ordinary jmp thunk (0x14361a2e0).

constexpr FnAt FORMATION_THUNK_0[] = {{Build::steam_1_0_145, 0x361a2e0, "e9 5b 8f c2 0c"}};
constexpr uint16_t FORMATION_PORT_SITES_0[] = {0x21, 0x98, 0xd0, 0x148};

constexpr port::Port FORMATION_PORTS[] = {
    {.site = "fll port 0x150243240",
     .length = 0x173,
     .hash = 0x6fe7a51a342ccfa1,
     .sites = FORMATION_PORT_SITES_0,
     .fn = {"<image>", FORMATION_THUNK_0}},
};
