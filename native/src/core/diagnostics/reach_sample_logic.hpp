#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// The reach sampler's bookkeeping (reach_sample.cpp): one table per phase of the game functions seen on a sampled
// stack, the choice of the threads to sample, the switches and the log lines. No Windows calls, so it builds on the
// host (test/reach_sample_test.cpp).

namespace runtime::reach_sample {

// A key is the RVA where the game's .pdata entry for a frame's pc begins, or, for a pc no entry holds (a leaf with no
// unwind info), the pc's own RVA with LEAF set. RVA 0 is the image's headers, never code, so 0 marks an empty slot.
constexpr uint32_t LEAF = 0x80000000u;

enum Phase : uint8_t { BOOT = 0, SESSION = 1, RACE = 2 };
constexpr size_t PHASES = 3;

constexpr const char *phase_name(size_t p) { return p == RACE ? "race" : p == SESSION ? "session" : "boot"; }

// incl: samples with the function anywhere on the stack (once per sample); top: samples with it the first game frame;
// self: samples with it the first frame of all, the thread running the game's own code there.
struct Entry {
    uint32_t key = 0;
    uint32_t incl = 0;
    uint32_t top = 0;
    uint32_t self = 0;
    bool logged = false;
};

// Open addressing over storage the caller owns (a power of two), kept under 3/4 full; a key that finds no room counts
// as dropped.
struct Table {
    Entry *slots = nullptr;
    size_t mask = 0;
    size_t used = 0;
    uint64_t dropped = 0;

    Entry *add(uint32_t key)
    {
        if (!slots || !key)
            return nullptr;
        size_t i = (key * 0x9e3779b1u) & mask;
        for (size_t k = 0; k <= mask; k++, i = (i + 1) & mask) {
            Entry &e = slots[i];
            if (e.key == key)
                return &e;
            if (e.key)
                continue;
            if ((used + 1) * 4 > (mask + 1) * 3) {
                dropped++;
                return nullptr;
            }
            e.key = key;
            used++;
            return &e;
        }
        dropped++;
        return nullptr;
    }

    const Entry *find(uint32_t key) const
    {
        if (!slots || !key)
            return nullptr;
        size_t i = (key * 0x9e3779b1u) & mask;
        for (size_t k = 0; k <= mask; k++, i = (i + 1) & mask) {
            if (slots[i].key == key)
                return &slots[i];
            if (!slots[i].key)
                return nullptr;
        }
        return nullptr;
    }
};

// One sample of one thread: the keys of its game frames from the top of the stack down (0 for a frame outside the
// game), and whether the first frame of all is game code.
inline void record(Table &t, const uint32_t *keys, size_t n, bool on_game)
{
    bool first = true;
    for (size_t i = 0; i < n; i++) {
        if (!keys[i])
            continue;
        bool again = false;
        for (size_t j = 0; j < i && !again; j++)
            again = keys[j] == keys[i];
        if (again)
            continue;
        Entry *e = t.add(keys[i]);
        if (e) {
            e->incl++;
            if (first)
                e->top++;
            if (first && i == 0 && on_game)
                e->self++;
        }
        first = false;
    }
}

// A thread and the processor time it took since the last choice, in 100 ns units.
struct Busy {
    uint32_t tid = 0;
    uint64_t cpu = 0;
};

// Moves the busiest threads, at most max of them with at least floor each, to the front; returns how many.
inline size_t choose(Busy *b, size_t n, size_t max, uint64_t floor)
{
    size_t kept = 0;
    for (; kept < max && kept < n; kept++) {
        size_t best = kept;
        for (size_t i = kept + 1; i < n; i++)
            if (b[i].cpu > b[best].cpu)
                best = i;
        if (b[best].cpu < floor)
            break;
        Busy x = b[kept];
        b[kept] = b[best];
        b[best] = x;
    }
    return kept;
}

struct Settings {
    uint32_t period_ms = 10;
    uint32_t threads = 24;
    uint32_t depth = 32;
    uint32_t flush_s = 15;
};

constexpr uint32_t MAX_THREADS = 64;
constexpr uint32_t MAX_DEPTH = 64;

// A switch's value when it is a whole number in [lo, hi], else the default.
inline uint32_t setting(const char *text, uint32_t fallback, uint32_t lo, uint32_t hi)
{
    if (!text || !*text)
        return fallback;
    char *end = nullptr;
    unsigned long v = std::strtoul(text, &end, 10);
    if (*end || v < lo || v > hi)
        return fallback;
    return uint32_t(v);
}

// Appends " <key>:<incl>:<top>:<self>" to a line; false when it would not fit in cap with its terminator.
inline bool append(char *line, size_t &len, size_t cap, const Entry &e)
{
    char one[48];
    int n = std::snprintf(one, sizeof one, " %x:%u:%u:%u", e.key, e.incl, e.top, e.self);
    if (n <= 0 || len + size_t(n) + 1 > cap)
        return false;
    std::memcpy(line + len, one, size_t(n) + 1);
    len += size_t(n);
    return true;
}

// Calls emit(line) for lines of at most cap bytes, "<prefix>" then the entries; with fresh_only, only the entries not
// logged yet, which it marks logged. Returns the entries written.
template <class Emit> size_t lines(Table &t, const char *prefix, bool fresh_only, char *line, size_t cap, Emit emit)
{
    size_t written = 0, len = 0, in_line = 0;
    auto start = [&] {
        int n = std::snprintf(line, cap, "%s", prefix);
        len = n > 0 ? size_t(n) : 0;
        in_line = 0;
    };
    start();
    for (size_t i = 0; t.slots && i <= t.mask; i++) {
        Entry &e = t.slots[i];
        if (!e.key || (fresh_only && e.logged))
            continue;
        if (!append(line, len, cap, e)) {
            if (in_line)
                emit(line);
            start();
            if (!append(line, len, cap, e))
                continue;
        }
        e.logged = true;
        in_line++;
        written++;
    }
    if (in_line)
        emit(line);
    return written;
}

}
