#include "core/capacity/plans_ai_track_space.hpp"
#include "core/capacity/plans_ers_use_data.hpp"
#include "core/capacity/plans_vehicle_helper.hpp"
#include "core/capacity/plans_pit.hpp"
#include "core/capacity/plans_pit_crew.hpp"
#include "core/capacity/plans_terminal_damage.hpp"
#include "core/capacity/plans_vehicle_system.hpp"
#include "core/capacity/relocate.hpp"
#include "core/capacity/vehicle_table.hpp"

namespace swofty_core::capacity {

namespace {

// The pit system plan (plans_pit.cpp) is not listed: code outside the pit lane reads the car state pairs it moves, so
// it waits for an append-only extension of those pairs. The pit manager plan appends its vehicle record pairs.
constexpr const Plan *PLANS[] = {
    &vehicle_table_plan,           &terminal_damage::plan, &pit::crew_plan,        &vehicle_system::plan,
    &vehicle_helper::channel_plan, &vehicle_helper::plan,  &pit::pair_owner_probe, &pit::manager_plan,
    &ai_track_space::plan,         &ers_use_data::plan};

}

std::span<const Plan *const> plans() { return PLANS; }

}
