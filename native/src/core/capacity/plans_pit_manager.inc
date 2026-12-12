// Generated: the tables and rows are the output of re/tools/relocations.py emit re/db/relocations/pit_manager.tsv --kb <KB exe>,
// with the rows inside the accessor array. Regenerate rather than edit. Included by plans_pit.cpp.

constexpr cap::FnAt AT_1434B5682[] = {{cap::Build::kb, 0x572, "4f8b4c0b08"}, {cap::Build::steam_1_0_145, 0x572, "4f8b4c0b08"}};
static_assert(cap::fn_table_ok(AT_1434B5682));
constexpr cap::FnAt AT_1434B5960[] = {{cap::Build::kb, 0x850, "498b541308"}, {cap::Build::steam_1_0_145, 0x850, "498b541308"}};
static_assert(cap::fn_table_ok(AT_1434B5960));
constexpr cap::FnAt AT_1434B51BD[] = {{cap::Build::kb, 0xad, "4889bc2e30090000"}, {cap::Build::steam_1_0_145, 0xad, "4889bc2e30090000"}};
static_assert(cap::fn_table_ok(AT_1434B51BD));
constexpr cap::FnAt AT_1434B51CC[] = {{cap::Build::kb, 0xbc, "4881fdb0010000"}, {cap::Build::steam_1_0_145, 0xbc, "4881fdb0010000"}};
static_assert(cap::fn_table_ok(AT_1434B51CC));
constexpr cap::FnAt AT_1434B549A[] = {{cap::Build::kb, 0x38a, "4c8bb42e38090000"}, {cap::Build::steam_1_0_145, 0x38a, "4c8bb42e38090000"}};
static_assert(cap::fn_table_ok(AT_1434B549A));
constexpr cap::FnAt AT_1434B54A2[] = {{cap::Build::kb, 0x392, "48899c2e38090000"}, {cap::Build::steam_1_0_145, 0x392, "48899c2e38090000"}};
static_assert(cap::fn_table_ok(AT_1434B54A2));
constexpr cap::FnAt AT_1434B54B3[] = {{cap::Build::kb, 0x3a3, "488b9c2e30090000"}, {cap::Build::steam_1_0_145, 0x3a3, "488b9c2e30090000"}};
static_assert(cap::fn_table_ok(AT_1434B54B3));

constexpr cap::Accessor MANAGER_ACCESSORS[] = {
    {"site_Game_PitLane_ManagerAllocSize", cap::Field::imm, 0xca0},
    {.site = "Game_PitLane_AssignGarageIndices+0x572", .field = cap::Field::ext_scaled, .old_value = 0x938, .value = 8, .fn = {"Game_PitLane_AssignGarageIndices", AT_1434B5682}},
    {.site = "Game_PitLane_AssignGarageIndices+0x850", .field = cap::Field::ext_scaled, .old_value = 0x938, .value = 8, .fn = {"Game_PitLane_AssignGarageIndices", AT_1434B5960}},
    {.site = "Game_PitLane_AssignGarageIndices+0xad", .field = cap::Field::ext_scaled, .old_value = 0x930, .fn = {"Game_PitLane_AssignGarageIndices", AT_1434B51BD}},
    {.site = "Game_PitLane_AssignGarageIndices+0xbc", .field = cap::Field::imm, .old_value = 0x1b0, .value = cap::VEHICLES * 0x10, .fn = {"Game_PitLane_AssignGarageIndices", AT_1434B51CC}},
    {.site = "Game_PitLane_AssignGarageIndices+0x38a", .field = cap::Field::ext_scaled, .old_value = 0x938, .fn = {"Game_PitLane_AssignGarageIndices", AT_1434B549A}},
    {.site = "Game_PitLane_AssignGarageIndices+0x392", .field = cap::Field::ext_scaled, .old_value = 0x938, .fn = {"Game_PitLane_AssignGarageIndices", AT_1434B54A2}},
    {.site = "Game_PitLane_AssignGarageIndices+0x3a3", .field = cap::Field::ext_scaled, .old_value = 0x930, .fn = {"Game_PitLane_AssignGarageIndices", AT_1434B54B3}},
};
