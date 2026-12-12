#pragma once

#include <array>
#include <cstdint>
#include <cstring>

// Ai_BehaviourTestAlongsideRecursive_Evaluate (re/bindings/ai/Ai_BehaviourTestAlongsideRecursive_Evaluate.json) for
// 64 cars.
//
// Every AI car's BehaviourTestAlongsideRecursive (0x178 bytes, built by Ai_Build_BehaviourSystem) works out how many
// cars deep the chain of cars alongside it runs. Its Evaluate resets the test (vtable slot 5 zeroes +0x50..+0x177),
// then walks the cars reachable from its own car through the neighbour masks of each AI record
// (Ai_BehaviourTestAlongsideRecursive_MarkReachable) three times: mask +0x50 only into the bit matrix at +0xb8, mask
// +0x58 only into +0x118, both into +0x58. Every pair it crosses sets bits a*27+b and b*27+a. It then stores the longest
// simple path from its own car in the +0xb8 matrix at +0x50 and in the +0x118 matrix at +0x54
// (Ai_BehaviourTestAlongsideRecursive_ChainDepth). Only Evaluate reads the matrices; the other behaviours read the two
// depths.
//
// Each matrix is 0x60 bytes (768 bits) with rows 27 bits apart. From 29 cars the bits of a high car land past the
// matrix, and those of the +0x118 matrix run past the end of the test into the next heap block; from 28 cars a row
// already overlaps the next one. Car ids are bits of 32-bit masks, so from 32 cars the walks alias car n + 32 with n.
//
// evaluate() is the same walk on 64x64 matrices with 64-bit visited sets. neighbour() is the one place that reads the
// game's neighbour masks: stock they are dwords (the dword after each holds 32), so a car past bit 31 is never a
// neighbour; once the alongside neighbours plan widened them (SWOFTY_CAP_AI_NEIGHBOURS, plans_ai_neighbours.hpp), the
// caller passes wide and each mask is a qword holding every car below 64. Every evaluation keeps to a budget of
// longest-path steps, far above what the game's grids need, so a pack of 60 cars side by side cannot stall the AI
// job; a depth cut by the budget is the longest found so far.
namespace runtime::ai_alongside {

constexpr uint32_t STOCK_CARS = 27;
constexpr uint32_t CARS = 64;

constexpr uint64_t TEST_CAR_AT = 0x1d;
constexpr uint64_t TEST_DEPTH_FIRST_AT = 0x50;
constexpr uint64_t TEST_DEPTH_SECOND_AT = 0x54;
constexpr uint64_t TEST_EITHER_AT = 0x58;
constexpr uint64_t TEST_FIRST_AT = 0xb8;
constexpr uint64_t TEST_SECOND_AT = 0x118;
constexpr uint64_t TEST_SIZE = 0x178;
constexpr uint64_t MATRIX_BYTES = 0x60;

constexpr uint64_t SYS_COUNT_AT = 0x8;
constexpr uint64_t SYS_RECORDS_AT = 0xa8;
constexpr uint64_t RECORD_STRIDE = 0x508;
constexpr uint64_t RECORD_CAR_AT = 0x0;
constexpr uint64_t RECORD_STATE_AT = 0x30;
constexpr uint64_t STATE_FLAGS_AT = 0x17c;
constexpr uint8_t STATE_SKIP = 0x20;
constexpr uint64_t RECORD_LINK_AT = 0x18;
constexpr uint64_t LINK_NEXT_AT = 0x10;
constexpr uint64_t NEXT_ENTRY_AT = 0x30;
constexpr uint64_t ENTRY_NEIGHBOURS_AT = 0x50;
constexpr uint64_t NEIGHBOURS_FIRST_AT = 0x50;
constexpr uint64_t NEIGHBOURS_SECOND_AT = 0x58;

constexpr uint32_t STEP_BUDGET = 1u << 16;
constexpr int LOG_FIRST = 4;

enum class Mode : uint8_t { first, second, either };

using Matrix = std::array<uint64_t, CARS>;

struct Car {
    bool valid = false;
    uint8_t id = 0;
    uint64_t first = 0;
    uint64_t second = 0;
};

struct Result {
    bool valid = false;
    bool skipped = false;
    bool cut = false;
    uint32_t cars = 0;
    uint8_t car = 0;
    uint32_t depth_first = 0;
    uint32_t depth_second = 0;
    Matrix either{};
    Matrix first{};
    Matrix second{};
};

inline bool neighbour(uint64_t mask, uint32_t car, bool wide)
{
    return car < (wide ? CARS : 32u) && ((mask >> car) & 1u);
}

inline bool selected(Mode mode, const Car &c, uint32_t i, bool wide)
{
    switch (mode) {
    case Mode::first:
        return neighbour(c.first, i, wide);
    case Mode::second:
        return neighbour(c.second, i, wide);
    case Mode::either:
        return neighbour(c.first | c.second, i, wide);
    }
    return false;
}

template <class Read> bool read_u64(Read &read, uint64_t at, uint64_t &out) { return read(at, &out, sizeof out); }

template <class Read> Car load_car(Read &read, uint64_t record, bool wide)
{
    Car c;
    const size_t mask_bytes = wide ? sizeof(uint64_t) : sizeof(uint32_t);
    uint64_t link = 0, next = 0, entry = 0, neighbours = 0;
    if (!read(record + RECORD_CAR_AT, &c.id, 1) || !read_u64(read, record + RECORD_LINK_AT, link) || !link ||
        !read_u64(read, link + LINK_NEXT_AT, next) || !next || !read_u64(read, next + NEXT_ENTRY_AT, entry) || !entry ||
        !read_u64(read, entry + ENTRY_NEIGHBOURS_AT, neighbours) || !neighbours ||
        !read(neighbours + NEIGHBOURS_FIRST_AT, &c.first, mask_bytes) ||
        !read(neighbours + NEIGHBOURS_SECOND_AT, &c.second, mask_bytes))
        return c;
    c.valid = true;
    return c;
}

struct Walk {
    std::array<Car, CARS> cars{};
    uint32_t count = 0;
    bool wide = false;
};

inline void mark(const Walk &w, uint32_t index, uint64_t &visited, Mode mode, Matrix &m)
{
    const Car &c = w.cars[index];
    if (!c.valid || c.id >= CARS || ((visited >> c.id) & 1u))
        return;
    visited |= uint64_t(1) << c.id;
    if ((c.first | c.second) == 0)
        return;
    for (uint32_t i = 0; i < w.count; i++) {
        if (!selected(mode, c, i, w.wide))
            continue;
        m[c.id] |= uint64_t(1) << i;
        m[i] |= uint64_t(1) << c.id;
        mark(w, i, visited, mode, m);
    }
}

struct Budget {
    uint32_t left = STEP_BUDGET;
    bool cut = false;
};

inline uint32_t depth(uint32_t count, uint32_t car, const Matrix &m, uint64_t visited, Budget &b)
{
    if (count == 0)
        return 0;
    visited |= uint64_t(1) << car;
    uint32_t best = 0;
    for (uint32_t j = 0; j < count; j++) {
        if (j == car || ((visited >> j) & 1u) || !((m[car] >> j) & 1u))
            continue;
        if (b.left == 0) {
            b.cut = true;
            break;
        }
        b.left--;
        uint32_t d = depth(count, j, m, visited, b) + 1;
        if (d > best)
            best = d;
    }
    return best;
}

template <class Read> Result evaluate(Read &read, uint64_t test, uint64_t sys, bool wide = false)
{
    Result r;
    uint8_t car = 0;
    uint32_t count = 0;
    uint64_t records = 0, state = 0;
    if (!read(test + TEST_CAR_AT, &car, 1) || !read(sys + SYS_COUNT_AT, &count, sizeof count) ||
        !read_u64(read, sys + SYS_RECORDS_AT, records) || !records || count > CARS || car >= count)
        return r;
    r.cars = count;
    r.car = car;
    uint8_t flags = 0;
    if (!read_u64(read, records + car * RECORD_STRIDE + RECORD_STATE_AT, state) || !state ||
        !read(state + STATE_FLAGS_AT, &flags, 1))
        return r;
    r.valid = true;
    if (flags & STATE_SKIP) {
        r.skipped = true;
        return r;
    }
    Walk w;
    w.count = count;
    w.wide = wide;
    for (uint32_t i = 0; i < count; i++)
        w.cars[i] = load_car(read, records + i * RECORD_STRIDE, wide);
    uint64_t visited = 0;
    mark(w, car, visited, Mode::either, r.either);
    visited = 0;
    mark(w, car, visited, Mode::first, r.first);
    visited = 0;
    mark(w, car, visited, Mode::second, r.second);
    Budget b;
    r.depth_first = depth(count, car, r.first, 0, b);
    Budget c;
    r.depth_second = depth(count, car, r.second, 0, c);
    r.cut = b.cut || c.cut;
    return r;
}

inline bool stock_bit(const uint8_t *matrix, uint32_t a, uint32_t b)
{
    uint32_t bit = a * STOCK_CARS + b;
    return (matrix[bit >> 3] >> (bit & 7)) & 1u;
}

// The game's matrix bytes for the pairs it can hold: both cars below 27.
inline void stock_matrix(const Matrix &m, uint8_t (&out)[MATRIX_BYTES])
{
    std::memset(out, 0, sizeof out);
    for (uint32_t a = 0; a < STOCK_CARS; a++)
        for (uint32_t b = 0; b < STOCK_CARS; b++)
            if ((m[a] >> b) & 1u) {
                uint32_t bit = a * STOCK_CARS + b;
                out[bit >> 3] |= uint8_t(1u << (bit & 7));
            }
}

struct Written {
    uint32_t depth_first = 0;
    uint32_t depth_second = 0;
    uint8_t either[MATRIX_BYTES] = {};
    uint8_t first[MATRIX_BYTES] = {};
    uint8_t second[MATRIX_BYTES] = {};
};

// What the game leaves in the test after Evaluate, for a result evaluate() made.
inline Written written(const Result &r)
{
    Written w;
    if (r.skipped)
        return w;
    w.depth_first = r.depth_first;
    w.depth_second = r.depth_second;
    stock_matrix(r.either, w.either);
    stock_matrix(r.first, w.first);
    stock_matrix(r.second, w.second);
    return w;
}

template <class Read> bool read_written(Read &read, uint64_t test, Written &w)
{
    return read(test + TEST_DEPTH_FIRST_AT, &w.depth_first, sizeof w.depth_first) &&
           read(test + TEST_DEPTH_SECOND_AT, &w.depth_second, sizeof w.depth_second) &&
           read(test + TEST_EITHER_AT, w.either, MATRIX_BYTES) && read(test + TEST_FIRST_AT, w.first, MATRIX_BYTES) &&
           read(test + TEST_SECOND_AT, w.second, MATRIX_BYTES);
}

struct Differs {
    bool depth_first = false;
    bool depth_second = false;
    bool either = false;
    bool first = false;
    bool second = false;
    bool any() const { return depth_first || depth_second || either || first || second; }
};

inline Differs compare(const Written &game, const Written &core)
{
    Differs d;
    d.depth_first = game.depth_first != core.depth_first;
    d.depth_second = game.depth_second != core.depth_second;
    d.either = std::memcmp(game.either, core.either, MATRIX_BYTES) != 0;
    d.first = std::memcmp(game.first, core.first, MATRIX_BYTES) != 0;
    d.second = std::memcmp(game.second, core.second, MATRIX_BYTES) != 0;
    return d;
}

}
