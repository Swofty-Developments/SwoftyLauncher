#pragma once

#include "core/capacity/capacity.hpp"

#include <cstddef>
#include <cstdint>

// Broadcast grid rundown cards on Steam 1.0.145: Game_UI_BroadcastGridRundownViewModel_Setup (0x1415acf20) makes the
// starting line row and 26 driver rows ("driver_0" to "driver_25") under the vehicles_in_qualifying_order node; the
// stacker spawns a card for each of them, and the setup's car walk fills row grid index + 1. Slot 12 (0x1415aea00)
// moves the pole pair p on while the session has more than 2p + 2 cars, and the pole animation reads rows 2p + 1 and
// 2p + 2. The core makes the stock 26 driver rows for up to 26 cars, and above that a row per car rounded up to a
// whole pair, so the walk and the last pair stay inside the rows.
namespace swofty_core::capacity::broadcast_rundown_cards {

inline constexpr size_t STOCK_CARDS = 26;
inline constexpr size_t NAME_BUFFER = 12;
static_assert(VEHICLES % 2 == 0);
static_assert(VEHICLES < 1000);

inline constexpr size_t cards_for(size_t cars)
{
    if (cars <= STOCK_CARDS)
        return STOCK_CARDS;
    const size_t whole_pairs = cars + (cars & 1);
    return whole_pairs < VEHICLES ? whole_pairs : VEHICLES;
}

inline constexpr size_t last_pole_row(size_t cars)
{
    size_t pair = 0;
    while (cars > 2 * pair + 2)
        pair++;
    return 2 * pair + 2;
}

} // namespace swofty_core::capacity::broadcast_rundown_cards
