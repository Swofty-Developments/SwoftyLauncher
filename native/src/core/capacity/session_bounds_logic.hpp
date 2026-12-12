#pragma once

#include "core/capacity/capacity.hpp"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace swofty_core::capacity::session_bounds {

// Hud_SpeedTrap_OnSpeedRecorded ranks the player's trap speed in two arrays on its stack: an id per car at rsp+0x70
// (room for 28) and a 16-byte row per car at rsp+0xe0 (room for 26, the next local follows at rsp+0x280). It fills
// both for every car in its list and sorts the ids with a stable insertion sort that puts the higher speed first.
inline constexpr uint8_t SPEED_TRAP_ROWS = 26;
// The rulesets keep 26 entries of 0x18 bytes from +0x8 (Sess_RaceRuleset_Ctor fills +0x8 to +0x278). The extra time
// setups set bit 1 of the flag byte at +0x18 + i * 0x18 for every i below the participant count, so a 33rd car's
// store lands on the low byte of the pit system pointer at +0x318.
inline constexpr uint8_t RULESET_ENTRIES = 26;

// A row's speed: the float whose bits are the row's first dword xor its third.
inline float speed_key(uint32_t first, uint32_t third) { return std::bit_cast<float>(first ^ third); }

// The player's place in that sort, 0 for the fastest: a car with a higher speed goes first and a car with the same
// speed keeps its id order. None when the player is not one of the cars.
inline std::optional<uint32_t> speed_trap_place(std::span<const float> speeds, size_t player)
{
    if (player >= speeds.size())
        return std::nullopt;
    const float mine = speeds[player];
    uint32_t place = 0;
    for (size_t i = 0; i < speeds.size(); i++)
        place += speeds[i] > mine || (i < player && !(speeds[i] < mine));
    return place;
}

inline constexpr bool extended_grid(int64_t entrants) { return entrants > RULESET_ENTRIES && entrants <= VEHICLES; }
inline constexpr bool speed_trap_overflows(uint8_t cars) { return cars > SPEED_TRAP_ROWS; }
inline constexpr bool past_ruleset_entries(uint64_t index) { return index >= RULESET_ENTRIES; }

}
