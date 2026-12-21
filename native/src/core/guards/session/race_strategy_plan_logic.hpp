#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace runtime::race_strategy_plan {

constexpr int LOG_FIRST = 10;

constexpr uint64_t PLAN_TABLE = 0x128;
constexpr int PLAN_COUNT = 8;
constexpr uint64_t PLAN_STINTS_BEGIN = 0x8;
constexpr uint64_t PLAN_STINTS_END = 0x10;
constexpr uint64_t WORKING_BEGIN = 0xd0;
constexpr uint64_t SELECTED = 0x178;
constexpr uint64_t CAR_INDEX = 0xc4;

constexpr uint64_t SKIP_FROM_WRITE = 0x113;
constexpr uint8_t SKIP_TARGET[] = {0x48, 0x89, 0xf1, 0x48, 0x89, 0xfa};

struct Selection {
    int32_t a = 0, b = 0, c = 0;
};

inline bool valid(const Selection &s) { return (s.a | s.b | s.c) >> 1 == 0 && (s.a | s.b | s.c) >= 0; }

inline int slot_of(const Selection &s) { return s.a * 4 + s.b * 2 + s.c; }

inline Selection selection_of(int slot) { return {slot >> 2 & 1, slot >> 1 & 1, slot & 1}; }

struct Plans {
    uint64_t begin[PLAN_COUNT] = {};
    uint64_t end[PLAN_COUNT] = {};
};

inline bool has_stints(const Plans &p, int slot) { return p.begin[slot] != p.end[slot]; }

inline int count_with_stints(const Plans &p)
{
    int n = 0;
    for (int i = 0; i < PLAN_COUNT; i++)
        n += has_stints(p, i);
    return n;
}

inline int first_with_stints(const Plans &p)
{
    for (int i = 0; i < PLAN_COUNT; i++)
        if (has_stints(p, i))
            return i;
    return -1;
}

inline bool writes_null(uint64_t working_begin, uint64_t plan_begin, uint64_t plan_end)
{
    return working_begin == 0 && plan_begin == plan_end;
}

inline bool skip_write(uint64_t working_begin) { return working_begin == 0; }

inline bool skip_target_matches(const uint8_t *code, size_t len)
{
    return len >= sizeof SKIP_TARGET && std::memcmp(code, SKIP_TARGET, sizeof SKIP_TARGET) == 0;
}

}
