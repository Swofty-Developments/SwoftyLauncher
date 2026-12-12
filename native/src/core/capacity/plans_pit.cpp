#include "core/capacity/plans_pit.hpp"

#include "core/runtime/build.hpp"

#include <windows.h>

// The pit lane's capacity plans (plans_pit.hpp).
//
// The system plan (not listed yet, plans.cpp) moves the car state pairs and the garage states; its rows come from
// re/db/relocations/pit_system.tsv through relocations.py emit. The replay recordable stream pair (Serialize and
// Deserialize) runs on the system's base at +0x20, so its garage state rows read this+0x1f0 for sys+0x210 and take
// SYS_GARAGE - 0x20; the stream keeps its stock 13 words.
//
// The manager plan keeps the 27 stock {allocator, vehicle record} pairs at +0x930 where they are and puts the pairs of
// vehicles 27 to VEHICLES - 1 in an extension past the manager's stock 0xca0 bytes (extension_logic.hpp). Its rows come
// from re/db/relocations/pit_manager.tsv: the manager's allocation size and the loops of
// Game_PitLane_AssignGarageIndices that read a record for every vehicle with no 27 bound, which stock read the
// manager's own members past the pairs (+0xae8 for vehicle 27) and write through them, and its record loop, which now
// makes a record for every vehicle id (pit_lane.cpp frees the extension's records at release). The ready hook follows
// the allocation in Game_PitLane_Ctor (the manager is built inline there) and zeroes the extension.
//
// SWOFTY_CAP_PIT_SYSTEM=0 turns the system plan off. The manager plan applies only with SWOFTY_CAP_PIT_MANAGER=1, on the
// Steam 1.0.145 build and the KB build its rows were checked on.

namespace swofty_core::capacity::pit {

namespace cap = swofty_core::capacity;

#include "core/capacity/plans_pit_system.inc"

#include "core/capacity/plans_pit_manager.inc"

namespace {

bool prepare_manager()
{
    char value[2] = {};
    if (GetEnvironmentVariableA("SWOFTY_CAP_PIT_MANAGER", value, sizeof value) != 1 || value[0] != '1')
        return false;
    runtime::build_proof::Build b = runtime::running_build();
    return (b == runtime::build_proof::Build::steam_1_0_145 || b == runtime::build_proof::Build::kb) &&
           manager_hooks_ready();
}

}

// The garage states keep one word past the last box, as the stock 0x38 bytes hold 14 words for 13 boxes.
constexpr cap::Move SYSTEM_MOVES[] = {
    {.from = SYSTEM_PAIRS_OLD, .to = SYSTEM_GARAGE_OLD, .size = VEHICLES * PAIR},
    {.from = SYSTEM_GARAGE_OLD, .to = SYSTEM_GARAGE_END_OLD, .size = (BOXES + 1) * 4},
};

constexpr cap::Extension MANAGER_EXTENSIONS[] = {MANAGER_RECORDS};

constexpr cap::Plan system_plan{.name = "pit system",
                                .env = "SWOFTY_CAP_PIT_SYSTEM",
                                .owner = cap::Owner::heap("site_Game_PitLane_SystemAllocSize", SYSTEM_SIZE),
                                .moves = SYSTEM_MOVES,
                                .accessors = SYSTEM_ACCESSORS};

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
