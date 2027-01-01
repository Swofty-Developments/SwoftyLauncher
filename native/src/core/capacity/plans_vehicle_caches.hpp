#pragma once

#include "core/capacity/relocate_logic.hpp"

namespace swofty_core::capacity::vehicle_caches {

// The NetworkSafetyCarTether's per-vehicle cache (SWOFTY_CAP_TETHER_CACHE=1).
extern const Plan tether_plan;
// The FormationLapLogicSystem's per-vehicle cache (SWOFTY_CAP_FORMATION_CACHE=1).
extern const Plan formation_plan;

}
