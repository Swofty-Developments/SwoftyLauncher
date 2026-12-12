// Generated from the Steam 1.0.145 scan of the NetworkSafetyCarTether and FormationLapLogicSystem per-vehicle caches
// (the GT3 repo's build/scan/sites_tether_fll.tsv and lanes/sixty-helper.md): the statically proven lookups and fills
// and the ones the 28-car field census saw, ordinary sites as extension accessors, protected bodies as ports.

constexpr FnAt TETHER_SITE_0[] = {{Build::steam_1_0_145, 0x65a12c, "49 8b 74 f2 60"}};
constexpr FnAt TETHER_SITE_1[] = {{Build::steam_1_0_145, 0x65a68b, "4b 89 74 da 60"}};
constexpr FnAt TETHER_SITE_2[] = {{Build::steam_1_0_145, 0x66980d, "4c 8b 4c c1 60"}};
constexpr FnAt TETHER_SITE_3[] = {{Build::steam_1_0_145, 0x66984b, "4c 8b 4c c1 60"}};
constexpr FnAt TETHER_SITE_4[] = {{Build::steam_1_0_145, 0x2a57070, "4c 8b 44 c8 60"}};
constexpr FnAt TETHER_SITE_5[] = {{Build::steam_1_0_145, 0x35b427f, "4d 8b 4c c0 60"}};
constexpr FnAt TETHER_SITE_6[] = {{Build::steam_1_0_145, 0x35b42f2, "4d 89 5c c0 60"}};
constexpr FnAt TETHER_SITE_7[] = {{Build::steam_1_0_145, 0x35b4302, "4c 8b 4c c1 60"}};
constexpr FnAt TETHER_SITE_8[] = {{Build::steam_1_0_145, 0x35b4353, "4c 89 4c c1 60"}};
constexpr FnAt TETHER_SITE_9[] = {{Build::steam_1_0_145, 0x35b4467, "4f 8b 54 c1 60"}};
constexpr FnAt TETHER_SITE_10[] = {{Build::steam_1_0_145, 0x35b44f2, "4b 89 74 c1 60"}};
constexpr FnAt TETHER_SITE_11[] = {{Build::steam_1_0_145, 0x35b4501, "4f 8b 54 c1 60"}};
constexpr FnAt TETHER_SITE_12[] = {{Build::steam_1_0_145, 0x35b4553, "4f 89 54 c1 60"}};
constexpr FnAt TETHER_SITE_13[] = {{Build::steam_1_0_145, 0x35c3129, "48 8b 54 c1 60"}};
constexpr FnAt TETHER_SITE_14[] = {{Build::steam_1_0_145, 0x35c348b, "48 8b 54 c1 60"}};
constexpr FnAt TETHER_SITE_15[] = {{Build::steam_1_0_145, 0x35c34ff, "48 89 54 c1 60"}};
constexpr FnAt TETHER_SITE_16[] = {{Build::steam_1_0_145, 0x360e1c9, "4c 8b 54 c1 60"}};
constexpr FnAt TETHER_SITE_17[] = {{Build::steam_1_0_145, 0x360e225, "4c 89 54 c1 60"}};
constexpr FnAt TETHER_SITE_18[] = {{Build::steam_1_0_145, 0x360e4da, "48 8b 7c c1 60"}};
constexpr FnAt TETHER_SITE_19[] = {{Build::steam_1_0_145, 0x360e61f, "48 89 7c c6 60"}};
constexpr FnAt TETHER_SITE_20[] = {{Build::steam_1_0_145, 0x3610898, "48 8b 4c c6 60"}};
constexpr FnAt TETHER_SITE_21[] = {{Build::steam_1_0_145, 0x3610a0c, "4c 8b 54 c6 60"}};
constexpr FnAt TETHER_SITE_22[] = {{Build::steam_1_0_145, 0x3610a34, "48 89 4c c6 60"}};
constexpr FnAt TETHER_SITE_23[] = {{Build::steam_1_0_145, 0x3610b0c, "4c 89 54 c6 60"}};
constexpr FnAt TETHER_SITE_24[] = {{Build::steam_1_0_145, 0x361101b, "4c 8b 44 c1 60"}};
constexpr FnAt TETHER_SITE_25[] = {{Build::steam_1_0_145, 0x361105e, "48 83 7c c1 60 00"}};
constexpr FnAt TETHER_SITE_26[] = {{Build::steam_1_0_145, 0x3611a9d, "48 8b 74 c1 60"}};

constexpr Accessor TETHER_SITES[] = {
    {.site = "Ai_Unk_140659cc0+0x42c", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_0}},
    {.site = "Ai_Unk_140659cc0+0x98b", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_1}},
    {.site = "Ai_Apply_TetherSpeedCap+0x3d", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_2}},
    {.site = "Ai_Apply_TetherSpeedCap+0x7b", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_3}},
    {.site = "Game_Engineer_OnSafetyCarMessage+0x80", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_4}},
    {.site = "Sess_Misconduct_IsWatchedVehicleActive+0x1f", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_5}},
    {.site = "Sess_Misconduct_IsWatchedVehicleActive+0x92", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_6}},
    {.site = "Sess_Misconduct_IsWatchedVehicleActive+0xa2", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_7}},
    {.site = "Sess_Misconduct_IsWatchedVehicleActive+0xf3", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_8}},
    {.site = "Sess_Misconduct_GetWatchState+0x87", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_9}},
    {.site = "Sess_Misconduct_GetWatchState+0x112", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_10}},
    {.site = "Sess_Misconduct_GetWatchState+0x121", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_11}},
    {.site = "Sess_Misconduct_GetWatchState+0x173", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_12}},
    {.site = "Sess_Misconduct_UpdateWatchedVehicles+0x5f9", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_13}},
    {.site = "Sess_Misconduct_UpdateWatchedVehicles+0x95b", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_14}},
    {.site = "Sess_Misconduct_UpdateWatchedVehicles+0x9cf", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_15}},
    {.site = "Sess_SafetyCarTether_IsVehicleAttached+0x9", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_16}},
    {.site = "Sess_SafetyCarTether_IsVehicleAttached+0x65", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_17}},
    {.site = "Game_NetworkSafetyCarTether_OnPlayerDriverChanged+0x1a", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_18}},
    {.site = "Game_NetworkSafetyCarTether_OnPlayerDriverChanged+0x15f", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_19}},
    {.site = "Sess_SafetyCarTether_Update+0xc08", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_20}},
    {.site = "Sess_SafetyCarTether_Update+0xd7c", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_21}},
    {.site = "Sess_SafetyCarTether_Update+0xda4", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_22}},
    {.site = "Sess_SafetyCarTether_Update+0xe7c", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_23}},
    {.site = "Sess_SafetyCar_ComputeSpeedBlendFactor+0x1b", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_24}},
    {.site = "Sess_SafetyCar_ComputeSpeedBlendFactor+0x5e", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_25}},
    {.site = "Sess_Misconduct_Get_TimeSinceDriverStamp+0x1d", .field = Field::ext_scaled, .old_value = TETHER_CACHE, .fn = {"<image>", TETHER_SITE_26}},
};

constexpr FnAt FORMATION_SITE_27[] = {{Build::steam_1_0_145, 0xb815f4, "4c 8b bc d8 30 01 00 00"}};
constexpr FnAt FORMATION_SITE_28[] = {{Build::steam_1_0_145, 0xe45690, "48 8b 8c c2 30 01 00 00"}};
constexpr FnAt FORMATION_SITE_29[] = {{Build::steam_1_0_145, 0x1846df3, "4c 8b 8c c1 30 01 00 00"}};
constexpr FnAt FORMATION_SITE_30[] = {{Build::steam_1_0_145, 0x1846e63, "4c 89 8c c1 30 01 00 00"}};
constexpr FnAt FORMATION_SITE_31[] = {{Build::steam_1_0_145, 0x2f24a53, "4d 8b 84 d1 30 01 00 00"}};
constexpr FnAt FORMATION_SITE_32[] = {{Build::steam_1_0_145, 0x2f24aa6, "4e 8b 8c c0 30 01 00 00"}};

constexpr Accessor FORMATION_SITES[] = {
    {.site = "Sess_FormationLap_UncacheVehiclesFlagged+0x54", .field = Field::ext_scaled, .old_value = FORMATION_CACHE, .fn = {"<image>", FORMATION_SITE_27}},
    {.site = "fll cache 0x140e45690", .field = Field::ext_scaled, .old_value = FORMATION_CACHE, .fn = {"<image>", FORMATION_SITE_28}},
    {.site = "Hud_BroadcastIntro_FillDriverCard+0x1fd3", .field = Field::ext_scaled, .old_value = FORMATION_CACHE, .fn = {"<image>", FORMATION_SITE_29}},
    {.site = "Hud_BroadcastIntro_FillDriverCard+0x2043", .field = Field::ext_scaled, .old_value = FORMATION_CACHE, .fn = {"<image>", FORMATION_SITE_30}},
    {.site = "Sess_SafetyCar_OnLapChanged+0x103", .field = Field::ext_scaled, .old_value = FORMATION_CACHE, .fn = {"<image>", FORMATION_SITE_31}},
    {.site = "Sess_SafetyCar_OnLapChanged+0x156", .field = Field::ext_scaled, .old_value = FORMATION_CACHE, .fn = {"<image>", FORMATION_SITE_32}},
};
