#pragma once

#include "core/guards/session/penalty_car_logic.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

namespace runtime::race_event_car {

// The hooked walk starts SITE bytes into the pattern that proves it, and the handler's "next event" is BACK bytes before it.
inline constexpr size_t SITE = 0x19, BACK = 0x56;
inline constexpr uintptr_t EVENT_VEHICLE = 0x10, EVENT_TYPE = 0x11, EVENT_PLACES = 0x24;

// mov rcx, [r14+0x1bf8]; call pop; mov rsi, [r14+0x1bf8]; cmp byte [rsi+0x68], 0; je
inline constexpr std::array<uint8_t, 28> NEXT_CODE{0x49, 0x8b, 0x8e, 0xf8, 0x1b, 0x00, 0x00, 0xe8, 0x00, 0x00,
                                                   0x00, 0x00, 0x49, 0x8b, 0xb6, 0xf8, 0x1b, 0x00, 0x00, 0x80,
                                                   0x7e, 0x68, 0x00, 0x0f, 0x84, 0x00, 0x00, 0x00};

inline bool next_matches(const std::array<uint8_t, NEXT_CODE.size()> &code)
{
    for (size_t i = 0; i < code.size(); i++) {
        const bool displacement = (i >= 8 && i < 12) || i >= 25;
        if (!displacement && code[i] != NEXT_CODE[i])
            return false;
    }
    return true;
}

// The grid penalty events 0x39 to 0x3b carry the places of infringements 0x2f to 0x31.
inline constexpr uint8_t FIRST_EVENT = 0x39, FIRST_INFRINGEMENT = 0x2f, KINDS = 3;

inline constexpr bool grid_event(uint8_t type) { return type >= FIRST_EVENT && type < FIRST_EVENT + KINDS; }

// The last grid penalty the game queued of each kind, which names the driver an event without a car was for.
class Filed {
public:
    void note(uint8_t infringement, uint32_t driver, uint32_t places)
    {
        if (infringement >= FIRST_INFRINGEMENT && infringement < FIRST_INFRINGEMENT + KINDS)
            last_[infringement - FIRST_INFRINGEMENT] = uint64_t(driver) << 32 | places;
    }

    bool driver(uint8_t type, uint32_t places, uint32_t &out) const
    {
        if (!grid_event(type))
            return false;
        const uint64_t v = last_[type - FIRST_EVENT];
        if (!v || uint32_t(v) != places)
            return false;
        out = uint32_t(v >> 32);
        return true;
    }

private:
    std::atomic<uint64_t> last_[KINDS] = {};
};

// What the skip line adds for a grid penalty.
inline std::string detail(const Filed &filed, uint8_t type, uint32_t places)
{
    if (!grid_event(type))
        return {};
    char text[64];
    uint32_t driver = 0;
    if (filed.driver(type, places, driver))
        std::snprintf(text, sizeof text, ": %u grid places for driver id %u", places, driver);
    else
        std::snprintf(text, sizeof text, ": %u grid places", places);
    return text;
}

}
