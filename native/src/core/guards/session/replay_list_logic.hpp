#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

namespace runtime::replay_list {

// A recordable whose stored state is a u64 count and that many records, read into the items of a pointer list it holds at
// `list` (begin, end) with no look at how many there are. It is known by the first bytes of its read, `??` for any byte.
struct Shape {
    const char *read;
    uint32_t list;
};

constexpr Shape SHAPES[] = {
    // VehicleResetToPitLineSystem: 4 bytes per car.
    {"4C 8B 42 08 49 8B 00 49 83 C0 08 4C 89 42 08 48 85 C0 74 74 48 83 F8 01 75 05 45 31 C9 EB 52 49 89 C2 49 83 E2 FE 45 31 "
     "C9 0F 1F 80 00 00 00 00 4C 8B 59 28 4F 8B 1C CB 45 8B 00 45 89 43 30",
     0x28},
    // 66 bytes per car, then three fields of its own (Steam 0x143610ec0).
    {"4C 8B 4A 08 49 8B 01 49 83 C1 08 4C 89 4A 08 48 85 C0 0F 84 ?? ?? ?? ?? 45 31 C0 0F 1F 44 00 00 4C 8B 51 28 4F 8B 14 C2 45 "
     "0F B6 09 45 88 4A 41",
     0x28},
    // 8 bytes per car (Steam 0x14364be90).
    {"56 4C 8B 4A 08 49 8B 01 49 83 C1 08 4C 89 4A 08 48 85 C0 0F 84 ?? ?? ?? ?? 48 83 F8 01 75 08 45 31 C0 E9 ?? ?? ?? ?? 49 89 "
     "C2 49 83 E2 FE 45 31 C0 66 66 66 66 66 66 2E 0F 1F 84 00 00 00 00 00 4C 8B 59 10 4F 8B 1C C3 45 8B 09 45 89 8B 60 10 00 00",
     0x10},
};
constexpr int SHAPE_COUNT = sizeof SHAPES / sizeof SHAPES[0];
constexpr size_t LONGEST = 96;

inline int hex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

constexpr size_t length(const char *pattern)
{
    size_t n = 0;
    while (pattern[n])
        n++;
    return (n + 1) / 3;
}

inline bool matches(const char *pattern, const uint8_t *code, size_t size)
{
    const size_t n = length(pattern);
    if (n > size)
        return false;
    for (size_t i = 0; i < n; i++) {
        const char *p = pattern + 3 * i;
        if (p[0] != '?' && code[i] != uint8_t(hex(p[0]) << 4 | hex(p[1])))
            return false;
    }
    return true;
}

inline int shape_of(const uint8_t *code, size_t size)
{
    for (int i = 0; i < SHAPE_COUNT; i++)
        if (matches(SHAPES[i].read, code, size))
            return i;
    return -1;
}

inline uint64_t items(uint64_t begin, uint64_t end) { return begin && end > begin ? (end - begin) / 8 : 0; }

// A state of fewer than 8 bytes has no count; the game's code sees it as it is.
inline bool overruns(uint64_t stored, uint64_t records, uint64_t held) { return stored >= 8 && records > held; }

// The shape of every recordable class seen, by its vtable.
class Known {
    static constexpr size_t N = 512;
    std::atomic<uint64_t> slots[N] = {};

public:
    static constexpr int UNSEEN = -2;

    int find(uintptr_t vtable) const
    {
        for (size_t k = 0, h = vtable >> 4; k < N; k++) {
            const uint64_t v = slots[(h + k) % N].load(std::memory_order_relaxed);
            if (!v)
                return UNSEEN;
            if (v >> 4 == vtable)
                return int(v & 15) - 1;
        }
        return UNSEEN;
    }

    void add(uintptr_t vtable, int shape)
    {
        const uint64_t v = uint64_t(vtable) << 4 | uint64_t(shape + 1);
        for (size_t k = 0, h = vtable >> 4; k < N; k++) {
            uint64_t empty = 0;
            if (slots[(h + k) % N].compare_exchange_strong(empty, v) || empty == v)
                return;
        }
    }
};
static_assert(SHAPE_COUNT < 15);

inline std::string line(const std::string &recordable, uint64_t records, uint64_t held)
{
    char buf[320];
    snprintf(buf, sizeof buf,
             "[replay] %s: the replay holds %llu record(s) and this session has %llu item(s) for them; the state is not applied "
             "and it keeps its current one",
             recordable.empty() ? "?" : recordable.c_str(), static_cast<unsigned long long>(records),
             static_cast<unsigned long long>(held));
    return buf;
}

}
