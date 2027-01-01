#pragma once

#include "core/capacity/capacity.hpp"

#include <cstddef>
#include <cstdint>

namespace swofty_core::capacity::overtake_stats {

inline constexpr uint8_t STOCK_CARS = 26;
inline constexpr uint8_t MASK_CARS = 32;
inline constexpr uint8_t NO_VEHICLE = 0xff;
inline constexpr std::size_t ROW_SIZE = 0x28;

inline constexpr bool extended_offline_gp(bool offline_grand_prix, int64_t entrants)
{
    return offline_grand_prix && entrants > STOCK_CARS && entrants <= VEHICLES;
}

// The native scanner trims only these 26 ego rows. It can track opponents 26 through 31 in its 32-bit mask.
inline constexpr bool skip_scan_vehicle(uint8_t id) { return id >= STOCK_CARS; }
inline constexpr uint8_t mask_vehicle(uint8_t id) { return id < MASK_CARS ? id : NO_VEHICLE; }

// The original evaluator already skips the live contribution for NO_VEHICLE. A malformed span conveys no extra rows.
// Leave every stock index alone, including when the caller supplied an unreadable or incomplete span.
inline constexpr uint8_t live_vehicle(bool offline_grand_prix, int64_t entrants, uint8_t id, uintptr_t begin, uintptr_t end)
{
    if (!extended_offline_gp(offline_grand_prix, entrants) || id < STOCK_CARS || id == NO_VEHICLE)
        return id;
    if (!begin || end <= begin || (end - begin) % ROW_SIZE)
        return NO_VEHICLE;
    const auto rows = (end - begin) / ROW_SIZE;
    return rows <= VEHICLES && id < rows ? id : NO_VEHICLE;
}

}
