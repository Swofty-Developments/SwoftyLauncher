#pragma once

#include "core/capacity/capacity.hpp"
#include "core/capacity/plans_pit.hpp"

#include <cstddef>
#include <cstdint>

// Virtual session entrant pit steps on Steam 1.0.145: Game_VirtualSessionEntrant_SetNumPartialLapsAccordingToProgress
// skips an entrant whose id is past 26 at each of its pit lane steps: the read of its pit lane car state (the system's
// {allocator, car state} pair at +0x60 + id * 0x10), its two Game_PitLane_EnterLimitZone calls behind the inline
// local peer check, and its Game_PitLane_ExitLimitZone call. With the pit system plan's appended pairs (+0x320 on,
// pit_system_pairs.hpp) and the pit manager plan's raised Game_PitLane_* bounds, an entrant up to VEHICLES - 1 takes
// the same steps.
namespace swofty_core::capacity::virtual_entrant_pit {

inline constexpr uint32_t STOCK_ENTRANTS = pit::STOCK_VEHICLES;
inline constexpr size_t PAIR_STATE = 8;

inline constexpr bool extended(uint32_t id) { return id >= STOCK_ENTRANTS && id < VEHICLES; }

inline constexpr size_t state_slot(uint32_t id)
{
    return extended(id) ? pit::SYSTEM_SIZE + size_t(id - STOCK_ENTRANTS) * pit::PAIR + PAIR_STATE : 0;
}

} // namespace swofty_core::capacity::virtual_entrant_pit
