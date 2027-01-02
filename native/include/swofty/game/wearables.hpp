#pragma once
#include <swofty/game/base.hpp>

namespace swofty::game {

using Wear_Get_DriverCustomisation_Thunk_t = void *(void *entrants_system, const uint8_t *packed_look);
inline constexpr fn<"Wear_Get_DriverCustomisation_Thunk", Wear_Get_DriverCustomisation_Thunk_t> Wear_Get_DriverCustomisation_Thunk{}; // L2 experimental
inline constexpr site<"site_Wear_DriverOfDay_LookRecordReturn"> site_Wear_DriverOfDay_LookRecordReturn{}; // L2 experimental

}
