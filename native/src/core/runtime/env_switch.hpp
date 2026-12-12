#pragma once

#include <windows.h>

#include <cstring>
#include <string_view>

// On/off switches read from the environment (SWOFTY_CAP_*=1 and the like), with what was read for a refusal's log line.
namespace runtime::env_switch {

inline constexpr size_t VALUE = 16;

// Whether every launcher passes a variable of this name to the game. Launchers built before session::game_env
// (packages/core) kept SWOFTY_ names drop every name ending in FLAGS as a build-shell variable, so a switch named that
// way never arrives there (runs 20261212-214246-f1 and 20261212-215119-f1 lost SWOFTY_CAP_YELLOW_FLAGS that way).
consteval bool reaches_game(std::string_view name) { return !name.ends_with("FLAGS"); }

// The variable as read into `value`: its first 15 characters, "(unset)" or "(too long)". True when it is exactly "1".
inline bool read(const char *name, char (&value)[VALUE])
{
    std::memset(value, 0, sizeof value);
    const DWORD n = GetEnvironmentVariableA(name, value, sizeof value);
    if (!n) {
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
