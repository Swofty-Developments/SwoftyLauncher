#pragma once

#include "core/capacity/capacity.hpp"

#include <cstddef>
#include <cstdint>

namespace swofty_core::capacity::overtake_stats {

inline constexpr uint8_t STOCK_CARS = 26;
inline constexpr uint8_t NO_VEHICLE = 0xff;
inline constexpr std::size_t ROW_SIZE = 0x28;

// The original evaluator already skips the live contribution for NO_VEHICLE. A malformed span conveys no extra rows.
// Leave every stock index alone, including when the caller supplied an unreadable or incomplete span.
inline constexpr uint8_t live_vehicle(bool offline_grand_prix, int64_t entrants, uint8_t id, uintptr_t begin, uintptr_t end)
{
    if (!offline_grand_prix || entrants <= STOCK_CARS || entrants > VEHICLES || id < STOCK_CARS || id == NO_VEHICLE)
        return id;
    if (!begin || end <= begin || (end - begin) % ROW_SIZE)
        return NO_VEHICLE;
    const auto rows = (end - begin) / ROW_SIZE;
    return rows <= VEHICLES && id < rows ? id : NO_VEHICLE;
}

}
