#pragma once

#include "core/capacity/relocate_logic.hpp"

#include <cstdint>

namespace swofty_core::capacity::yellow_flags {

extern const Plan plan;

// The grown Sess_Flags layout the plan's hooks address (checked against the computed layout before the plan applies).
inline constexpr uint32_t FRAME = 0x40;
inline constexpr uint32_t GROWN_REASONS = 0x1d40;
inline constexpr uint32_t GROWN_MATRIX = 0x1e4c;
inline constexpr uint32_t GROWN_ROW = 0x100;
inline constexpr uint32_t STOCK_ROW = 0x6c;
inline constexpr uint32_t STOCK_SLOTS = 27;

// True once the plan applied: the yellow reasons and the pair matrix hold every vehicle id.
bool grown();

}
