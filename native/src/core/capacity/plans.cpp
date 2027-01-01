#include "core/capacity/plans_ai_divebomb.hpp"
#include "core/capacity/plans_ai_nearby_cars.hpp"
#include "core/capacity/plans_ai_safe_to_pull.hpp"
#include "core/capacity/plans_ai_lateral_gaps.hpp"
#include "core/capacity/plans_ai_masks.hpp"
#include "core/capacity/plans_ai_neighbours.hpp"
#include "core/capacity/plans_ai_obstruction.hpp"
#include "core/capacity/plans_ai_yellow.hpp"
#include "core/capacity/plans_ai_overtake_sides.hpp"
#include "core/capacity/plans_ai_track_space.hpp"
#include "core/capacity/plans_car_physics_slots.hpp"
#include "core/capacity/plans_engine_modes.hpp"
#include "core/capacity/plans_ers_use_data.hpp"
#include "core/capacity/plans_illegal_overtake.hpp"
#include "core/capacity/plans_marshal_zone.hpp"
#include "core/capacity/plans_vehicle_caches.hpp"
#include "core/capacity/plans_vehicle_helper.hpp"
#include "core/capacity/plans_misconduct_pairs.hpp"
#include "core/capacity/plans_pit.hpp"
#include "core/capacity/plans_pit_crew.hpp"
#include "core/capacity/plans_skidmark_records.hpp"
#include "core/capacity/plans_steering_wheel.hpp"
#include "core/capacity/plans_terminal_damage.hpp"
#include "core/capacity/plans_track_surface.hpp"
#include "core/capacity/plans_vehicle_system.hpp"
#include "core/capacity/plans_yellow_flags.hpp"
#include "core/capacity/relocate.hpp"
#include "core/capacity/vehicle_table.hpp"

namespace swofty_core::capacity {

namespace {

constexpr const Plan *PLANS[] = {&vehicle_table_plan,
                                 &terminal_damage::plan,
                                 &pit::crew_plan,
                                 &vehicle_system::plan,
                                 &ai_masks::plan,
                                 &ai_yellow::plan,
                                 &ai_neighbours::plan,
                                 &ai_divebomb::plan,
                                 &ai_nearby_cars::plan,
                                 &ai_safe_to_pull::plan,
                                 &ai_obstruction::plan,
                                 &vehicle_helper::channel_plan,
                                 &vehicle_helper::plan,
                                 &pit::system_plan,
                                 &pit::manager_plan,
                                 &pit::manager_masks_plan,
                                 &ai_track_space::plan,
                                 &ers_use_data::plan,
                                 &marshal_zone::plan,
                                 &yellow_flags::plan,
                                 &vehicle_caches::tether_plan,
                                 &vehicle_caches::formation_plan,
                                 &ai_lateral_gaps::plan,
                                 &ai_overtake_sides::plan,
                                 &steering_wheel::plan,
                                 &misconduct_pairs::plan,
                                 &engine_modes::plan,
                                 &car_physics_slots::plan,
                                 &illegal_overtake::plan,
                                 &track_surface::plan,
                                 &skidmark_records::plan};

}

std::span<const Plan *const> plans() { return PLANS; }

}
