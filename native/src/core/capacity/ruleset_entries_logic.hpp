#pragma once

#include "core/capacity/capacity.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace swofty_core::capacity::ruleset_entries {

// Every session ruleset keeps one 0x18-byte entry per vehicle from +0x8, room for 26 (Sess_RaceRuleset_Ctor, the base
// constructor, fills +0x8 to +0x278): an obfuscated bool (the byte at +0 xor bit 0 of the key at +8; the final lap
// fixups write it) and a flag byte at +0x10 (bit 0 counts the car in the end-of-session checks, bit 1 is the extra
// time mark). The game indexes them by vehicle id, or by participant position in the extra time loops, through an
// index register holding id * 3 that it scales by 8. The core keeps the entries of vehicles 26 to VEHICLES - 1 per
// ruleset and moves such an index by the distance to them, so the instruction lands in the core's entry instead.
inline constexpr uint32_t STOCK = 26;
inline constexpr uint32_t STRIDE = 0x18;
inline constexpr uint32_t FIRST = 0x8;
inline constexpr uint32_t STOCK_END = FIRST + STOCK * STRIDE;
inline constexpr uint32_t FLAGS = 0x10;
inline constexpr uint32_t SCALE = 8;
inline constexpr uint32_t STEP = STRIDE / SCALE;
inline constexpr uint32_t EXTRA = VEHICLES - STOCK;
static_assert(STOCK_END == 0x278);

struct Entry {
    uint8_t value = 0;
    uint8_t pad0[7]{};
    uint64_t key = 0;
    uint8_t flags = 0;
    uint8_t pad1[7]{};
};
static_assert(sizeof(Entry) == STRIDE && offsetof(Entry, key) == 8 && offsetof(Entry, flags) == FLAGS);

// An index register's value that names a vehicle past the stock entries.
inline constexpr bool redirects(uint64_t index)
{
    return index >= uint64_t(STOCK) * STEP && index < uint64_t(VEHICLES) * STEP && index % STEP == 0;
}

struct Extension {
    uintptr_t owner = 0;
    uintptr_t vtable = 0;
    uint64_t used = 0;
    std::array<Entry, EXTRA> entries{};

    void reset()
    {
        for (Entry &e : entries) {
            e.value = uint8_t(e.key & 1u);
            e.flags &= uint8_t(~2u);
        }
    }
};

// What to add to an index register so that [owner + index * 8 + disp] lands on the same field of the core's entry:
// the core's entry of vehicle STOCK sits where the owner's entry STOCK would.
inline uint64_t index_shift(uintptr_t owner, const Extension &x)
{
    const auto at = reinterpret_cast<uintptr_t>(x.entries.data());
    return (uint64_t(at) - uint64_t(owner) - STOCK_END) / SCALE;
}

inline uintptr_t moved_address(uintptr_t owner, uint64_t index, uint32_t disp, const Extension &x)
{
    return owner + (index + index_shift(owner, x)) * SCALE + disp;
}

// The rulesets with entries in the core, a few at a time (the session's own and the stack copies a virtual session
// builds). A ruleset is known by its address and vtable, and its constructor forgets it, so a new one at the same
// address starts over. Past SLOTS rulesets the one used longest ago is replaced.
template <size_t SLOTS> struct Store {
    std::array<Extension, SLOTS> slots{};
    uint64_t clock = 0;

    Extension *find(uintptr_t owner, uintptr_t vtable)
    {
        for (Extension &x : slots)
            if (x.owner == owner && owner) {
                if (x.vtable != vtable)
                    return nullptr;
                x.used = ++clock;
                return &x;
            }
        return nullptr;
    }

    // A fresh extension for `owner`: every entry false, with the owner's entry 0 flags (the constructor's, or the
    // extra time mark once the game set it on every entry).
    Extension &make(uintptr_t owner, uintptr_t vtable, uint8_t flags)
    {
        Extension *pick = nullptr;
        for (Extension &x : slots)
            if (x.owner == owner && owner)
                pick = &x;
        for (Extension &x : slots)
            if (!pick && !x.owner)
                pick = &x;
        if (!pick) {
            pick = &slots[0];
            for (Extension &x : slots)
                if (x.used < pick->used)
                    pick = &x;
        }
        *pick = Extension{};
        pick->owner = owner;
        pick->vtable = vtable;
        pick->used = ++clock;
        for (Entry &e : pick->entries)
            e.flags = flags;
        return *pick;
    }

    void forget(uintptr_t owner)
    {
        for (Extension &x : slots)
            if (x.owner == owner && owner)
                x = Extension{};
    }
};

}
