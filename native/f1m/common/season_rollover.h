#pragma once
// career.season_rollover: the pre-season start deadline (1 January) builds the game's settings and takes today's year
// being the settings' first season (2024) for a career in its first season, which skips the change of season. A career
// of an earlier season (a season pack's) then stays on 1 January 2024 with no 2024 season. For such a career alone the
// first season is set aside; a career that started in 2024 never has a current season before it.
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace f1m {

constexpr int64_t GAME_FIRST_SEASON = 2024;
constexpr size_t SETTINGS_FIRST_SEASON = 8;

inline bool season_before_game(int64_t current_season) { return current_season > 1900 && current_season < GAME_FIRST_SEASON; }

// SWOFTY_F1M_SEASON_ROLLOVER=0 (or off) leaves the game as it is.
inline bool season_rollover_off(const char *value)
{
    return value && (std::strcmp(value, "0") == 0 || std::strcmp(value, "off") == 0);
}

} // namespace f1m
