// Generated from the Steam 1.0.145 scan of the misconduct manager's illegal overtake masks (the GT3 repo's
// build/scan/ovreaders.py, ovclamp_rows.tsv and widecheck2.py; lanes/sixty-scan.md): the `shl r32, cl` in each of the six
// readers that builds a car's bit for a test against a 32-bit mask or an entry's mask of other cars.

constexpr FnAt ILLEGAL_OVERTAKE_0[] = {{Build::steam_1_0_145, 0x35706fd, "d3 e2"}};
constexpr FnAt ILLEGAL_OVERTAKE_1[] = {{Build::steam_1_0_145, 0x3570fb9, "d3 e2"}};
constexpr FnAt ILLEGAL_OVERTAKE_2[] = {{Build::steam_1_0_145, 0x3571784, "41 d3 e7"}};
constexpr FnAt ILLEGAL_OVERTAKE_3[] = {{Build::steam_1_0_145, 0x35717f9, "41 d3 e7"}};
constexpr FnAt ILLEGAL_OVERTAKE_4[] = {{Build::steam_1_0_145, 0x3585292, "41 d3 e2"}};
constexpr FnAt ILLEGAL_OVERTAKE_5[] = {{Build::steam_1_0_145, 0x35c3000, "41 d3 e0"}};
constexpr FnAt ILLEGAL_OVERTAKE_6[] = {{Build::steam_1_0_145, 0x35c329c, "41 d3 e0"}};
constexpr FnAt ILLEGAL_OVERTAKE_7[] = {{Build::steam_1_0_145, 0x35c3332, "41 d3 e6"}};
constexpr FnAt ILLEGAL_OVERTAKE_8[] = {{Build::steam_1_0_145, 0x35c467d, "41 d3 e2"}};
constexpr FnAt ILLEGAL_OVERTAKE_9[] = {{Build::steam_1_0_145, 0x35c4851, "41 d3 e2"}};
constexpr FnAt ILLEGAL_OVERTAKE_10[] = {{Build::steam_1_0_145, 0x2a57407, "d3 e2"}};
constexpr FnAt ILLEGAL_OVERTAKE_11[] = {{Build::steam_1_0_145, 0x35bb828, "d3 e0"}};

constexpr Accessor ILLEGAL_OVERTAKE_SITES[] = {
    {.site = "Sess_Flags_UpdateYellowReasons+0x81d",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", ILLEGAL_OVERTAKE_0}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x10d9",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", ILLEGAL_OVERTAKE_1}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x18a4",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", ILLEGAL_OVERTAKE_2}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x1919",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", ILLEGAL_OVERTAKE_3}},
    {.site = "0x143584ee0+0x3b2", .field = Field::wide, .old_value = 32, .fn = {"<image>", ILLEGAL_OVERTAKE_4}},
    {.site = "Sess_Misconduct_UpdateWatchedVehicles+0x4d0",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", ILLEGAL_OVERTAKE_5}},
    {.site = "Sess_Misconduct_UpdateWatchedVehicles+0x76c",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", ILLEGAL_OVERTAKE_6}},
    {.site = "Sess_Misconduct_UpdateWatchedVehicles+0x802",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", ILLEGAL_OVERTAKE_7}},
    {.site = "0x1435c3e10+0x86d", .field = Field::wide, .old_value = 32, .fn = {"<image>", ILLEGAL_OVERTAKE_8}},
    {.site = "0x1435c3e10+0xa41", .field = Field::wide, .old_value = 32, .fn = {"<image>", ILLEGAL_OVERTAKE_9}},
    {.site = "Game_Engineer_OnSafetyCarMessage+0x417",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", ILLEGAL_OVERTAKE_10}},
    {.site = "Sess_Misconduct_UpdatePerVehicleBlockingAndOvertake+0x2c8",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", ILLEGAL_OVERTAKE_11}},
};
