#pragma once

#include "core/capacity/capacity.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

// The race's distinct teams (0x1407c4330 on Steam 1.0.145): one u32 per team, the dword at +0x58 of the first entrant
// record of that team, a team being the byte at +0x58 and the word at +0x5a (the byte at +0x59 is not compared), sorted
// by that byte and then that word. The game builds it into a caller's 0x70-byte block, 26 slots with the count at +0x68,
// and appends with no bound; the core builds it here with room for a team per vehicle.
namespace swofty_core::capacity::team_list {

inline constexpr size_t STOCK_SLOTS = 26;
inline constexpr size_t STOCK_COUNT_OFFSET = 0x68;
inline constexpr size_t SLOTS = VEHICLES;
static_assert(STOCK_SLOTS * sizeof(uint32_t) == STOCK_COUNT_OFFSET);

inline constexpr uint32_t ENTRANT_SIZE = 0x88;
inline constexpr uint32_t ENTRANT_TEAM = 0x58;

struct List {
    size_t count = 0;
    // Teams past SLOTS, which a field of at most VEHICLES entrants never has.
    size_t dropped = 0;
    std::array<uint32_t, SLOTS> keys{};
};

constexpr bool same_team(uint32_t a, uint32_t b) { return (a & 0xff) == (b & 0xff) && (a >> 16) == (b >> 16); }

constexpr bool before(uint32_t a, uint32_t b)
{
    return (a & 0xff) != (b & 0xff) ? (a & 0xff) < (b & 0xff) : (a >> 16) < (b >> 16);
}

constexpr void add(List &l, uint32_t key)
{
    for (size_t i = 0; i < l.count; i++)
        if (same_team(l.keys[i], key))
            return;
    if (l.count < SLOTS)
        l.keys[l.count++] = key;
    else
        l.dropped++;
}

constexpr void sort(List &l)
{
    for (size_t i = 1; i < l.count; i++) {
        const uint32_t key = l.keys[i];
        size_t at = i;
        for (; at > 0 && before(key, l.keys[at - 1]); at--)
            l.keys[at] = l.keys[at - 1];
        l.keys[at] = key;
    }
}

// The stock block a caller reads: the first 26 sorted teams and their count.
constexpr size_t fill_stock(const List &l, uint32_t *slots, uint64_t &count)
{
    const size_t n = l.count < STOCK_SLOTS ? l.count : STOCK_SLOTS;
    for (size_t i = 0; i < n; i++)
        slots[i] = l.keys[i];
    count = n;
    return n;
}

}
