#include "core/capacity/overtake_stats_logic.hpp"

#include <cassert>

namespace stats = swofty_core::capacity::overtake_stats;

int main()
{
    constexpr uintptr_t begin = 0x1000;
    constexpr uintptr_t stock = begin + 26 * stats::ROW_SIZE;
    constexpr uintptr_t grown = begin + 60 * stats::ROW_SIZE;

    assert(stats::live_vehicle(true, 28, 25, begin, stock) == 25);
    assert(stats::live_vehicle(true, 28, 26, begin, stock) == stats::NO_VEHICLE);
    assert(stats::live_vehicle(true, 28, 27, begin, stock) == stats::NO_VEHICLE);
    assert(stats::live_vehicle(true, 28, 27, begin, grown) == 27);
    assert(stats::live_vehicle(false, 28, 27, begin, stock) == 27);
    assert(stats::live_vehicle(true, 26, 27, begin, stock) == 27);
    assert(stats::live_vehicle(true, -1, 27, begin, stock) == 27);
    assert(stats::live_vehicle(true, 28, 27, begin, stock + 1) == stats::NO_VEHICLE);
    assert(stats::live_vehicle(true, 28, 27, 0, 0) == stats::NO_VEHICLE);
    assert(stats::live_vehicle(true, 28, 27, stock, begin) == stats::NO_VEHICLE);
    assert(stats::live_vehicle(true, 28, 25, 0, 0) == 25);
}
