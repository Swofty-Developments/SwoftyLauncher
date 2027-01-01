#pragma once

#include <cstdint>
#include <string>

namespace runtime::pit_garage_state {

// The pit lane system's per-garage state words (PitLaneSystem +0x210, u32 0, 1 or 2) are indexed by the slot the game
// takes from a car's pit lane box (+0xe0): box >> 1, 12 for the box 99. The game's own slots end at 13, the one
// Game_PitLane_PutVehicleInPitBox gives a car past index 26.
constexpr uint32_t SLOTS = 14;
constexpr uint32_t SPECIAL_BOX = 99, SPECIAL_SLOT = 12;

constexpr uint32_t slot_of(uint32_t box) { return box == SPECIAL_BOX ? SPECIAL_SLOT : box >> 1; }

constexpr bool slot_usable(uint64_t slot, uint32_t words = SLOTS) { return slot < words; }

// The store's pattern once the pit lane system plan has applied: its rows send the car state read
// mov rax, [rcx + rax + 0x68] (48 8B 44 01 68) that follows two of the stores through a jump to their stub, so those
// five bytes match anything. Every other byte stays, so a build whose stores differ still finds none.
inline std::string extension_pattern(const std::string &stock)
{
    std::string out = stock;
    const std::string from = "48 8B 44 01 68", to = "?? ?? ?? ?? ??";
    for (size_t at = out.find(from); at != std::string::npos; at = out.find(from, at + to.size()))
        out.replace(at, from.size(), to);
    return out;
}

}
