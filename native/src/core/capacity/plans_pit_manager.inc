// Generated: the tables and rows are the output of re/tools/relocations.py emit re/db/relocations/pit_manager.tsv --kb <KB exe>,
// with the rows inside the accessor array. Regenerate rather than edit. Included by plans_pit.cpp.

constexpr cap::FnAt AT_1434B5682[] = {{cap::Build::kb, 0x572, "4f8b4c0b08"}, {cap::Build::steam_1_0_145, 0x572, "4f8b4c0b08"}};
static_assert(cap::fn_table_ok(AT_1434B5682));
constexpr cap::FnAt AT_1434B5960[] = {{cap::Build::kb, 0x850, "498b541308"}, {cap::Build::steam_1_0_145, 0x850, "498b541308"}};
static_assert(cap::fn_table_ok(AT_1434B5960));

constexpr cap::Accessor MANAGER_ACCESSORS[] = {
    {"site_Game_PitLane_ManagerAllocSize", cap::Field::imm, 0xca0},
    {.site = "Game_PitLane_AssignGarageIndices+0x572", .field = cap::Field::ext_scaled, .old_value = 0x938, .value = 8, .fn = {"Game_PitLane_AssignGarageIndices", AT_1434B5682}},
    {.site = "Game_PitLane_AssignGarageIndices+0x850", .field = cap::Field::ext_scaled, .old_value = 0x938, .value = 8, .fn = {"Game_PitLane_AssignGarageIndices", AT_1434B5960}},
};
