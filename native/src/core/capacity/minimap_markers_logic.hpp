#pragma once

#include "core/capacity/capacity.hpp"

#include <cstddef>
#include <cstdint>

// Minimap car markers on Steam 1.0.145: Hud_MiniMapControl_Setup (0x14381c430) makes 26 marker elements, numbering each
// from the control's byte counter at +0x2c0, and gives marker n the name hash of its two-digit number n + 1 ("01" to
// "26") from a 26-entry table (0x1458784d0). A marker shows the car at its number in the session's vehicle list,
// bounded by that list's count, so the cars past the 26th have no marker. The core makes a marker per vehicle and
// names the markers past the table the way the table does: the hash's last two characters are the number's digits.
namespace swofty_core::capacity::minimap_markers {

inline constexpr size_t STOCK_MARKERS = 26;
inline constexpr size_t MARKERS = VEHICLES;
inline constexpr uint32_t NAME_HASH_00 = 0xf47ec68c;
static_assert(MARKERS < 100);

inline constexpr uint32_t name_hash(size_t marker)
{
    const size_t number = marker + 1;
    return NAME_HASH_00 + uint32_t(33 * (number / 10) + number % 10);
}

} // namespace swofty_core::capacity::minimap_markers
