#pragma once

#include "core/capacity/capacity.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

// Session result rows on Steam 1.0.145: 0x1c-byte rows in a 0x2e0-byte block that holds 26 rows and keeps its u64 row
// count at +0x2d8. Game_Entrants_BuildResultRowsWithBestLap (0x140beaed0) appends one row per entrant with no bound,
// into a weekend results history block (the race records written when a race's results are finalised) or into the
// results table's stack block. The core keeps a block's rows past the block's own rows, so a block counts every car
// and the game never writes past its last row; a reader that walks more rows than the block holds reads a view of the
// block's rows followed by the core's.
namespace swofty_core::capacity::result_rows {

inline constexpr size_t ROW = 0x1c;
inline constexpr size_t STOCK_ROWS = 26;
inline constexpr size_t COUNT_OFFSET = 0x2d8;
inline constexpr size_t ROWS = VEHICLES;
static_assert(STOCK_ROWS * ROW == COUNT_OFFSET);

struct Shadow {
    uintptr_t block = 0;
    // Rows the core has seen appended in order since the block's count was last zero.
    uint64_t count = 0;
    uint64_t used = 0;
    std::array<uint8_t, ROWS * ROW> rows{};
};

template <size_t N> struct Shadows {
    std::array<Shadow, N> slots{};
    uint64_t clock = 0;

    Shadow *find(uintptr_t block)
    {
        for (Shadow &s : slots)
            if (s.block == block && block) {
                s.used = ++clock;
                return &s;
            }
        return nullptr;
    }

    Shadow &take(uintptr_t block)
    {
        Shadow *s = find(block);
        if (!s) {
            s = &slots[0];
            for (Shadow &o : slots)
                if (o.used < s->used)
                    s = &o;
            s->block = block;
            s->used = ++clock;
        }
        s->count = 0;
        return *s;
    }
};

// Appends row `at` of a block (the block's count before the append). The core keeps it when it extends the rows it
// has seen in order; the return value says whether the block keeps it too, which it does below `limit`.
inline bool append(Shadow &s, uint64_t at, const uint8_t *row, size_t limit)
{
    if (at == 0)
        s.count = 0;
    if (at < ROWS && s.count == at) {
        std::memcpy(s.rows.data() + at * ROW, row, ROW);
        s.count = at + 1;
    }
    return at < limit;
}

// Writes the first `count` rows of a block into `out`: the block's own rows below `limit`, the core's from `limit`.
// Returns how many rows it wrote: `count` (at most ROWS), or `limit` when the core does not have the rows past it.
inline size_t view(const uint8_t *block, uint64_t count, const Shadow *s, size_t limit, uint8_t *out)
{
    const size_t n = count < ROWS ? count : ROWS;
    const size_t own = n < limit ? n : limit;
    if (out != block)
        std::memmove(out, block, own * ROW);
    if (n == own)
        return n;
    if (!s || s->count < n)
        return own;
    if (out != s->rows.data())
        std::memmove(out + own * ROW, s->rows.data() + own * ROW, (n - own) * ROW);
    return n;
}

// Copies `count` rows from block `from` to block `to`, the way the game's memcpy of count * 0x1c bytes would without
// the bound: `to` gets the rows below `limit` and the core keeps all of them, contiguous in `into`, for the readers
// that walk them. Returns the rows copied (see view).
inline size_t copy(const uint8_t *from, const Shadow *from_core, uint64_t count, uint8_t *to, Shadow &into, size_t limit)
{
    const size_t n = view(from, count, from_core, limit, into.rows.data());
    into.count = n;
    std::memmove(to, into.rows.data(), (n < limit ? n : limit) * ROW);
    return n;
}

struct Found {
    uint64_t value;
    uint64_t at;
};

// The results table's entrant lookup (0x141837b00..0x141837b73) over the first `rows_in` of `count` rows: the first row
// whose byte at +0 and word at +2 match gives its index, or for any other table its dword at +4; with no match the
// value is the count. `at` is the last row compared.
inline Found find(const uint8_t *rows, uint64_t count, uint64_t rows_in, uint8_t key_byte, uint16_t key_word, bool index_only)
{
    for (uint64_t i = 0; i < rows_in && i < count; i++) {
        const uint8_t *row = rows + i * ROW;
        uint16_t word;
        std::memcpy(&word, row + 2, sizeof word);
        if (word != key_word || row[0] != key_byte)
            continue;
        if (index_only)
            return {i, i};
        uint32_t value;
        std::memcpy(&value, row + 4, sizeof value);
        return {value, i};
    }
    const uint64_t seen = rows_in < count ? rows_in : count;
    return {count, seen ? seen - 1 : 0};
}

} // namespace swofty_core::capacity::result_rows
