// Generated: the tables and rows are the output of re/tools/relocations.py emit re/db/relocations/pit_manager_masks.tsv --kb <KB exe>,
// with the rows inside the accessor array. Regenerate rather than edit. Included by plans_pit.cpp.

constexpr cap::FnAt AT_1434B8802[] = {{cap::Build::kb, 0x422, "4180fc1a"}, {cap::Build::steam_1_0_145, 0x422, "4180fc1a"}, {cap::Build::ea, 0x422, "4180fc1a"}, {cap::Build::ea_1_0_145, 0x422, "4180fc1a"}};
static_assert(cap::fn_table_ok(AT_1434B8802));

constexpr cap::Accessor MANAGER_MASK_ACCESSORS[] = {
    {.site = "Game_PitLane_UpdateMovement+0x422", .field = cap::Field::imm, .old_value = 0x1a, .value = cap::VEHICLES - 1, .fn = {"Game_PitLane_UpdateMovement", AT_1434B8802}},
};
