#pragma once

#include "core/capacity/relocate_logic.hpp"

namespace swofty_core::capacity::car_physics_slots {

// The RacingVehicles physics slots, grown to 64 (SWOFTY_CAP_CAR_PHYSICS_SLOTS=1).
extern const Plan plan;
bool grown();

}
