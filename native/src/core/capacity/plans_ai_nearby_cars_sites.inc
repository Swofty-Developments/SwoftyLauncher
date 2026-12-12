// Generated from the Steam 1.0.145 scan of the Lateral NearbyCars contributor's masks (the GT3 repo's
// build/scan/nearby_rows.tsv, divebombinc.py and widecheck2.py; lanes/sixty-scan.md): every ordinary instruction that
// reads or writes +0x8 or +0x10 as a 32-bit mask, and the shift that builds the bit it takes.

constexpr FnAt AI_NEARBY_CARS_0[] = {{Build::steam_1_0_145, 0x665193, "d3 e0"}};
constexpr FnAt AI_NEARBY_CARS_1[] = {{Build::steam_1_0_145, 0x665195, "09 45 10"}};
constexpr FnAt AI_NEARBY_CARS_2[] = {{Build::steam_1_0_145, 0x66534e, "85 55 08"}};
constexpr FnAt AI_NEARBY_CARS_3[] = {{Build::steam_1_0_145, 0x665065, "c7 41 10 00 00 00 00"}};

constexpr Accessor AI_NEARBY_CARS_SITES[] = {
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0xe3", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEARBY_CARS_0}},
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0xe5", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEARBY_CARS_1}},
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0x29e", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEARBY_CARS_2}},
    {.site = "Ai_Lateral_Contrib_NearbyCars+0x15", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEARBY_CARS_3}},
};
