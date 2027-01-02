#pragma once

#include <cstdint>

namespace runtime::driver_look {

// The entry the driver of the day screen is built from holds its packed driver id and its packed look, and the screen keeps
// the entrants system it asks for the look.
constexpr uintptr_t ENTRANTS_AT = 0x290;
constexpr uintptr_t ENTRY_DRIVER_AT = 0x50;
constexpr uintptr_t ENTRY_LOOK_AT = 0x54;

// A packed driver or look is {u8 domain, u8, u16 stat id}. Id 0x3fff names no look.
constexpr uint32_t NO_ID = 0x3fff;
constexpr uint32_t domain(uint32_t look) { return look & 0xff; }
constexpr uint32_t stat_id(uint32_t look) { return look >> 16; }

// The first record of domain 0, the game's preloaded looks, whose own packed look resolves: the screen reads nothing
// else from the record and passes that look on. `lookup` takes a packed look and returns the record or null.
template <class Lookup, class LookOf> auto fallback(Lookup lookup, LookOf look_of) -> decltype(lookup(uint32_t{}))
{
    for (uint32_t id = 0; id < NO_ID; id++) {
        const auto record = lookup(id << 16);
        if (!record)
            continue;
        const uint32_t own = look_of(record);
        if (stat_id(own) != NO_ID && lookup(own))
            return record;
    }
    return nullptr;
}

}
