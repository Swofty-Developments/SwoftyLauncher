#include "core/capacity/session_bounds_logic.hpp"

#include <array>
#include <bit>
#include <cassert>
#include <cmath>
#include <vector>

namespace sb = swofty_core::capacity::session_bounds;

namespace {

// The game's sort (Hud_SpeedTrap_OnSpeedRecorded's call under 33 ids): insert each id after the ones whose speed is
// not lower, then search the ids for the player.
std::optional<uint32_t> game_place(const std::vector<float> &speeds, uint32_t player)
{
    std::vector<uint32_t> ids;
    for (uint32_t i = 0; i < speeds.size(); i++) {
        size_t at = ids.size();
        while (at > 0 && speeds[i] > speeds[ids[at - 1]])
            at--;
        ids.insert(ids.begin() + at, i);
    }
    for (uint32_t k = 0; k < ids.size(); k++)
        if (ids[k] == player)
            return k;
    return std::nullopt;
}

}

int main()
{
    const uint32_t mask = 0x5a5aa5a5;
    assert(sb::speed_key(std::bit_cast<uint32_t>(312.5f) ^ mask, mask) == 312.5f);

    std::vector<float> speeds{300.f, 310.f, 305.f, 310.f, 290.f};
    assert(sb::speed_trap_place(speeds, 1) == 0u);
    assert(sb::speed_trap_place(speeds, 3) == 1u);
    assert(sb::speed_trap_place(speeds, 2) == 2u);
    assert(sb::speed_trap_place(speeds, 0) == 3u);
    assert(sb::speed_trap_place(speeds, 4) == 4u);
    assert(!sb::speed_trap_place(speeds, 5));
    assert(!sb::speed_trap_place({}, 0));

    std::vector<float> grid(60);
    uint32_t seed = 12345;
    for (size_t round = 0; round < 200; round++) {
        for (float &v : grid) {
            seed = seed * 1664525u + 1013904223u;
            v = 250.f + float(seed >> 27);
        }
        for (uint32_t p = 0; p <= grid.size(); p++)
            assert(sb::speed_trap_place(grid, p) == game_place(grid, p));
    }

    assert(!sb::speed_trap_overflows(0));
    assert(!sb::speed_trap_overflows(26));
    assert(sb::speed_trap_overflows(27));
    assert(sb::speed_trap_overflows(60));

    assert(!sb::past_ruleset_entries(25));
    assert(sb::past_ruleset_entries(26));
    assert(sb::past_ruleset_entries(63));
    // The 33rd participant's store lands on the pit system pointer at +0x318.
    static_assert(0x18 + 32 * 0x18 == 0x318);
    static_assert(0x8 + sb::RULESET_ENTRIES * 0x18 == 0x278);

    assert(!sb::extended_grid(-1));
    assert(!sb::extended_grid(26));
    assert(sb::extended_grid(27));
    assert(sb::extended_grid(swofty_core::capacity::VEHICLES));
    assert(!sb::extended_grid(swofty_core::capacity::VEHICLES + 1));
    return 0;
}
