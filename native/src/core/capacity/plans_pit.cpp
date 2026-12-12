#include "core/capacity/plans_pit.hpp"

#include "core/capacity/cache_plan.hpp"
#include "core/capacity/pit_system_pairs.hpp"
#include "core/runtime/build.hpp"

#include <windows.h>

// The pit lane's capacity plans (plans_pit.hpp).
//
// The system plan keeps the 27 stock {allocator, car state} pairs at +0x60 where they are and puts the pairs of vehicles
// 27 to VEHICLES - 1 past the system's stock 0x320 bytes (+0x320..+0x570, pit_system_pairs.hpp). Its rows come from
// re/db/relocations/pit_system.tsv: the system's allocation size, the car state reads of the Game_PitLane_*
// functions, [sys + (id << 4) + 0x68], and the step of the pit lane state count walk in Game_PitLane_UpdateLimitZones,
// which runs over the whole vehicle list from the car state of pair 0 (Extension::step_at 8). The same walk in the
// system's per-frame tick, Game_PitLaneSystem_VSlot31, has no function binding, so its step is an exact image row on
// the two builds the plan applies to. The ready hook follows the allocation in Game_GameConfig_AddAllSystems, checked
// against the call to Game_PitLane_Ctor after it, and zeroes the extension; the constructor hook (pit_lane.cpp) then
// makes the car states of vehicles 27 and up through the allocator of the stock ones, and the release hook frees them.
//
// The manager plan keeps the 27 stock {allocator, vehicle record} pairs at +0x930 where they are and puts the pairs of
// vehicles 27 to VEHICLES - 1 in an extension past the manager's stock 0xca0 bytes (extension_logic.hpp). Its rows come
// from re/db/relocations/pit_manager.tsv: the manager's allocation size, the loops of
// Game_PitLane_AssignGarageIndices that read a record for every vehicle with no 27 bound, which stock read the
// manager's own members past the pairs (+0xae8 for vehicle 27) and write through them, its record loop, which now
// makes a record for every vehicle id (pit_lane.cpp frees the extension's records at release), and the record reads
// [mgr + (id << 4) + 0x938] of the Game_PitLane_* functions, so one called for vehicle 27 or up reads its own record.
// The ready hook follows the allocation in Game_PitLane_Ctor (the manager is built inline there) and zeroes the
// extension.
//
// Readers that bound the id at 26 keep skipping vehicles 27 and up until their bounds are raised. Each plan applies only
// when its switch is 1 (SWOFTY_CAP_PIT_SYSTEM, SWOFTY_CAP_PIT_MANAGER), on the Steam 1.0.145 build and the KB build its
// rows were checked on, and once its hooks went on.

namespace swofty_core::capacity::pit {

namespace cap = swofty_core::capacity;

#include "core/capacity/plans_pit_system.inc"

#include "core/capacity/plans_pit_manager.inc"

constexpr cap::FnAt TICK_COUNT_STEP[] = {{cap::Build::kb, 0x34cd414, "48 83 c2 10"},
                                         {cap::Build::steam_1_0_145, 0x34cf9a4, "48 83 c2 10"}};
static_assert(cap::fn_table_ok(TICK_COUNT_STEP));

constexpr cap::Accessor SYSTEM_IMAGE_ACCESSORS[] = {
    {.site = "Game_PitLaneSystem_VSlot31+0x64", .field = cap::Field::ext_step, .old_value = PAIR, .fn = {"<image>", TICK_COUNT_STEP}},
};

constexpr auto SYSTEM_ALL_ACCESSORS = cap::cache_plan::join(SYSTEM_ACCESSORS, SYSTEM_IMAGE_ACCESSORS);

namespace {

bool switched_on(const char *name)
{
    char value[2] = {};
    if (GetEnvironmentVariableA(name, value, sizeof value) != 1 || value[0] != '1')
        return false;
    runtime::build_proof::Build b = runtime::running_build();
    return b == runtime::build_proof::Build::steam_1_0_145 || b == runtime::build_proof::Build::kb;
}

bool prepare_system() { return switched_on("SWOFTY_CAP_PIT_SYSTEM") && system_hooks_ready(); }

bool prepare_manager() { return switched_on("SWOFTY_CAP_PIT_MANAGER") && manager_hooks_ready(); }

}

constexpr cap::Extension SYSTEM_EXTENSIONS[] = {SYSTEM_PAIR_EXTENSION};

constexpr cap::Extension MANAGER_EXTENSIONS[] = {MANAGER_RECORDS};

constexpr cap::Plan system_plan{.name = "pit system",
                                .env = "SWOFTY_CAP_PIT_SYSTEM",
                                .owner = cap::Owner::heap("site_Game_PitLane_SystemAllocSize", SYSTEM_SIZE),
                                .accessors = SYSTEM_ALL_ACCESSORS,
                                .extensions = SYSTEM_EXTENSIONS,
                                .ready = "site_Game_PitLane_SystemAllocSize",
                                .prepare = prepare_system,
                                .ready_handoff = {SYSTEM_ALLOCATOR_CALL, SYSTEM_CONSTRUCTOR_CALL, "Game_PitLane_Ctor"},
                                .owner_ready = system_owner_ready};

constexpr cap::Plan manager_plan{.name = "pit manager",
                                 .env = "SWOFTY_CAP_PIT_MANAGER",
                                 .owner = cap::Owner::heap("site_Game_PitLane_ManagerAllocSize", MANAGER_SIZE),
                                 .accessors = MANAGER_ACCESSORS,
                                 .extensions = MANAGER_EXTENSIONS,
                                 .ready = "site_Game_PitLane_ManagerAllocSize",
                                 .prepare = prepare_manager,
                                 .ready_handoff = {.allocator_call = MANAGER_ALLOCATOR_CALL},
                                 .owner_ready = manager_owner_ready};

}
