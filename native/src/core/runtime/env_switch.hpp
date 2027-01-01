#pragma once

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <iterator>
#include <string_view>

// On/off switches read from the environment (SWOFTY_CAP_*=1 and the like), with what was read for a refusal's log line.
namespace runtime::env_switch {

inline constexpr size_t VALUE = 16;

// Whether every launcher passes a variable of this name to the game. Launchers built before session::game_env
// (packages/core) kept SWOFTY_ names drop every name ending in FLAGS as a build-shell variable, so a switch named that
// way never arrives there (runs 20261212-214246-f1 and 20261212-215119-f1 lost SWOFTY_CAP_YELLOW_FLAGS that way).
consteval bool reaches_game(std::string_view name) { return !name.ends_with("FLAGS"); }

// The switches of a field past the stock 26 cars. Unset, each is on while big_field is set (capacity::field_size_setup,
// before the first of them is read) and off otherwise; "0" or "off" turns one off whatever the field.
inline constexpr std::string_view BIG_FIELD_SWITCHES[] = {
    "SWOFTY_CAP_AI_ALONGSIDE",
    "SWOFTY_CAP_AI_DIVEBOMB",
    "SWOFTY_CAP_AI_FAILURE_WEIGHTS",
    "SWOFTY_CAP_AI_LATERAL_GAPS",
    "SWOFTY_CAP_AI_MASKS",
    "SWOFTY_CAP_AI_NEARBY_CARS",
    "SWOFTY_CAP_AI_NEIGHBOURS",
    "SWOFTY_CAP_AI_OBSTRUCTION",
    "SWOFTY_CAP_AI_OVERTAKE_SIDES",
    "SWOFTY_CAP_AI_SAFE_TO_PULL",
    "SWOFTY_CAP_AI_TRACK_SPACE",
    "SWOFTY_CAP_AI_YELLOW",
    "SWOFTY_CAP_AUDIO_CAR_DISTANCES",
    "SWOFTY_CAP_AUTO_RESET_CLAMP",
    "SWOFTY_CAP_BROADCAST_RUNDOWN_CARDS",
    "SWOFTY_CAP_BROADCAST_RUNDOWN_CLAMP",
    "SWOFTY_CAP_CAR_DISTANCE_BUFFER",
    "SWOFTY_CAP_CAR_PHYSICS_SLOTS",
    "SWOFTY_CAP_CAR_PHYSICS_SLOT_CLAMP",
    "SWOFTY_CAP_DIFFICULTY_CAR_TABLE",
    "SWOFTY_CAP_ENGINE_MODES",
    "SWOFTY_CAP_ERS_USE_CLAMP",
    "SWOFTY_CAP_ERS_USE_DATA",
    "SWOFTY_CAP_FORMATION_CACHE",
    "SWOFTY_CAP_GARAGE_CREW_SLOTS_CLAMP",
    "SWOFTY_CAP_GHOST_LISTS",
    "SWOFTY_CAP_GHOST_LIST_CLAMP",
    "SWOFTY_CAP_GRID_ORDER",
    "SWOFTY_CAP_GT3_EXTRA_TIME_GUARD",
    "SWOFTY_CAP_GT3_OVERTAKE_GUARD",
    "SWOFTY_CAP_GT3_PLACEMENT",
    "SWOFTY_CAP_GT3_RULESET_ENTRIES",
    "SWOFTY_CAP_GT3_SPEED_TRAP_GUARD",
    "SWOFTY_CAP_HELPER_PROPERTY_MASKS",
    "SWOFTY_CAP_ILLEGAL_OVERTAKE_CLAMP",
    "SWOFTY_CAP_MARSHAL_ZONE",
    "SWOFTY_CAP_MARSHAL_ZONE_CLAMP",
    "SWOFTY_CAP_MINIMAP_MARKERS",
    "SWOFTY_CAP_MISCONDUCT_CLAMP",
    "SWOFTY_CAP_MISCONDUCT_PAIRS",
    "SWOFTY_CAP_NETRESULT_BOUND",
    "SWOFTY_CAP_OFFLINE_GP_COMPONENTS",
    "SWOFTY_CAP_PARAM_STUDIO_SLOTS",
    "SWOFTY_CAP_PARAM_STUDIO_SLOT_CLAMP",
    "SWOFTY_CAP_PARTICLE_CARS_CLAMP",
    "SWOFTY_CAP_PIT_CREW",
    "SWOFTY_CAP_PIT_CREW_PORTS",
    "SWOFTY_CAP_PIT_MANAGER",
    "SWOFTY_CAP_PIT_SYSTEM",
    "SWOFTY_CAP_RENDERER_CAR_SLOTS",
    "SWOFTY_CAP_REPLAY_CHUNKS",
    "SWOFTY_CAP_RESULT_ROWS",
    "SWOFTY_CAP_RULE_BLACK_FLAG_MASKS",
    "SWOFTY_CAP_SESSION_FLAG_SLOTS_CLAMP",
    "SWOFTY_CAP_SKIDMARK_RECORDS",
    "SWOFTY_CAP_SKIDMARK_RECORDS_CLAMP",
    "SWOFTY_CAP_SMALLBLOCK_FALLBACK",
    "SWOFTY_CAP_STANDING_GRID_SETUP",
    "SWOFTY_CAP_STEERING_WHEEL",
    "SWOFTY_CAP_STEERING_WHEEL_CLAMP",
    "SWOFTY_CAP_STRATEGY_REPLAY_BOUND",
    "SWOFTY_CAP_TEAM_LIST",
    "SWOFTY_CAP_TELEMETRY_CLASSIFICATION_CLAMP",
    "SWOFTY_CAP_TERMINAL_DAMAGE",
    "SWOFTY_CAP_TETHER_CACHE",
    "SWOFTY_CAP_TRACK_INFO_CARS_CLAMP",
    "SWOFTY_CAP_TRACK_SURFACE",
    "SWOFTY_CAP_TRACK_SURFACE_CARS_CLAMP",
    "SWOFTY_CAP_TYRE_DAMAGE_NODES_GUARD",
    "SWOFTY_CAP_VEHICLE_HELPER",
    "SWOFTY_CAP_VEHICLE_SYSTEM",
    "SWOFTY_CAP_VIRTUAL_ENTRANT_PIT",
    "SWOFTY_CAP_YELLOW_FLAG_ARRAYS",
    "SWOFTY_CAP_YELLOW_LIST",
    "SWOFTY_CAP_YELLOW_REASONS",
    "SWOFTY_PIT_NATIVE_IDS",
};

inline std::atomic<bool> big_field{false};

inline bool follows_field(std::string_view name)
{
    return std::find(std::begin(BIG_FIELD_SWITCHES), std::end(BIG_FIELD_SWITCHES), name) != std::end(BIG_FIELD_SWITCHES);
}

// The variable as read into `value`: its first 15 characters, "(unset)" or "(too long)". True when it is exactly "1",
// or unset for a switch that follows a big field.
inline bool read(const char *name, char (&value)[VALUE])
{
    std::memset(value, 0, sizeof value);
    const DWORD n = GetEnvironmentVariableA(name, value, sizeof value);
    if (!n) {
        if (big_field.load(std::memory_order_acquire) && follows_field(name)) {
            std::strcpy(value, "1");
            return true;
        }
        std::strcpy(value, "(unset)");
        return false;
    }
    if (n >= sizeof value) {
        std::strcpy(value, "(too long)");
        return false;
    }
    return n == 1 && value[0] == '1';
}

inline bool on(const char *name)
{
    char value[VALUE];
    return read(name, value);
}

}
