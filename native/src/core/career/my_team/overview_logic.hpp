#pragma once

#include <cstdint>
#include <cstring>

// The My Team overview's tile rules (picker.cpp), apart from the game so the host test can run them: tile names, the
// setup record's done flag of each tile and which tile is enabled when hidden tiles count as done.
namespace career::my_team::overview_logic {

inline constexpr int TILE_COUNT = 5, TILE_ADVANCE = 5, BACKGROUND = 1, CORPORATE = 3;
inline constexpr const char *TILES[TILE_COUNT] = {"owner", "background", "team", "corporate", "race_gear"};
inline constexpr uintptr_t REC_DONE = 0x3c;

inline int tile_index(const char *name)
{
    for (int i = 0; name && i < TILE_COUNT; i++)
        if (!std::strcmp(name, TILES[i]))
            return i;
    return -1;
}

inline bool has_flag(int tile) { return tile >= 0 && tile < TILE_COUNT && tile != BACKGROUND; }

inline uintptr_t done_flag(int tile) { return REC_DONE + (tile == 0 ? 0 : uintptr_t(tile - 1)); }

inline bool hidden(uint32_t mask, int tile) { return tile >= 0 && tile < TILE_COUNT && (mask >> tile & 1); }

inline bool enabled(uint32_t mask, const bool (&done)[TILE_COUNT], int index)
{
    bool on = true;
    for (int i = 0; i < index && i < TILE_COUNT; i++)
        if (!hidden(mask, i))
            on = on && done[i];
    return on;
}

}
