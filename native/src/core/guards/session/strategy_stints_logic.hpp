#pragma once

#include <cstdint>

namespace runtime::strategy_stints {

// Voice_Build_CommandList copies a strategy's stints after the current one into an array on its stack with room for
// five, and the count of entries follows the array.
constexpr uint32_t ROW_STINTS = 5;

// r12d counts the stints still to copy, this one included. Held at the array's room on the first pass of a copy loop,
// it then counts down with the loop.
inline uint64_t capped(uint64_t r12) { return static_cast<uint32_t>(r12) > ROW_STINTS ? ROW_STINTS : r12; }

}
