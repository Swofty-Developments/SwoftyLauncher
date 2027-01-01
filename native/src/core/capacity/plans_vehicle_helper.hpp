#pragma once

#include "core/capacity/relocate_logic.hpp"

namespace swofty_core::capacity::vehicle_helper {

extern const Plan channel_plan;
extern const Plan plan;

// True once the plan runs the safety car logic graph's MessageVehicleTerminallyDamaged handler as a port onto the cache
// extension, so the message may be posted for every vehicle up to VEHICLES - 1.
bool safety_car_ported();

}
