#include "core/capacity/plans_ai_lateral_gaps.hpp"
#include "core/capacity/plans_ai_track_space.hpp"
#include "core/capacity/plans_vehicle_helper.hpp"
#include "core/capacity/plans_pit.hpp"
#include "core/capacity/plans_pit_crew.hpp"
#include "core/capacity/plans_terminal_damage.hpp"
#include "core/capacity/plans_vehicle_system.hpp"
#include "core/capacity/relocate.hpp"
#include "core/capacity/vehicle_table.hpp"

namespace swofty_core::capacity {

namespace {

constexpr const Plan *PLANS[] = {
    &vehicle_table_plan,           &terminal_damage::plan, &pit::crew_plan,     &vehicle_system::plan,
    &vehicle_helper::channel_plan, &vehicle_helper::plan,  &pit::system_plan,   &pit::manager_plan,
    &ai_track_space::plan,         &ai_lateral_gaps::plan};

}

std::span<const Plan *const> plans() { return PLANS; }

}
