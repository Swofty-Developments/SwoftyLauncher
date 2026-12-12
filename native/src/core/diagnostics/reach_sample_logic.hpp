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

// The x64 unwinder the sampler walks with: RtlVirtualUnwind faults on a garbage frame (a pc in code with no unwind
// entry, or one caught in an epilogue), and a fault while a sampled thread is suspended can wait forever on a lock that
// thread holds. This one reads the stack and the unwind data only through the caller's checks and ends the walk where
// they fail. It skips the epilogue check, so a pc in an epilogue unwinds as if past the prologue: the frames after it
// may be wrong, never a fault.
enum Reg : uint8_t { RAX, RCX, RDX, RBX, RSP, RBP, RSI, RDI, R8, R9, R10, R11, R12, R13, R14, R15 };

struct Regs {
    uint64_t r[16] = {};
    uint64_t rip = 0;
};

struct Function {
    uint32_t begin = 0, end = 0, unwind = 0;
};

enum Op : uint8_t {
    PUSH_NONVOL = 0,
    ALLOC_LARGE = 1,
    ALLOC_SMALL = 2,
    SET_FPREG = 3,
    SAVE_NONVOL = 4,
    SAVE_NONVOL_FAR = 5,
    EPILOG = 6,
    SPARE = 7,
    SAVE_XMM128 = 8,
    SAVE_XMM128_FAR = 9,
    PUSH_MACHFRAME = 10,
};
constexpr uint8_t CHAININFO = 4;
constexpr int MAX_CHAIN = 8;

// The slots an unwind code takes, 0 for one this unwinder does not know.
constexpr size_t slots_of(uint8_t op, uint8_t info, uint8_t version)
{
    switch (op) {
    case PUSH_NONVOL:
    case ALLOC_SMALL:
    case SET_FPREG:
    case PUSH_MACHFRAME:
        return 1;
    case ALLOC_LARGE:
        return info == 0 ? 2 : info == 1 ? 3 : 0;
    case SAVE_NONVOL:
    case SAVE_XMM128:
        return 2;
    case SAVE_NONVOL_FAR:
    case SAVE_XMM128_FAR:
        return 3;
    case EPILOG:
        return version == 2 ? 1 : 2;
    case SPARE:
        return version == 1 ? 3 : 0;
    default:
        return 0;
    }
}

// Unwinds one frame of the function f of the image at base: g's rip, rsp and the nonvolatile registers become the
// caller's. stack(address, value) reads 8 bytes of the sampled stack or fails; image(address, n) gives n bytes of the
// image or null. False, with g partly unwound, when a read fails or the unwind data is not understood.
template <class Stack, class Image> bool unwind(Regs &g, uint64_t base, Function f, Stack stack, Image image)
{
    const uint64_t pc_offset = g.rip - (base + f.begin);
    bool machframe = false, primary = true;
    for (int chain = 0; chain < MAX_CHAIN; chain++) {
        if (f.unwind & 1) {
            const uint8_t *entry = image(base + (f.unwind & ~1u), 12);
            if (!entry)
                return false;
            f.unwind = uint32_t(entry[8] | entry[9] << 8 | entry[10] << 16 | uint32_t(entry[11]) << 24);
            continue;
        }
        const uint8_t *head = image(base + f.unwind, 4);
        if (!head)
            return false;
        const uint8_t version = head[0] & 7, flags = head[0] >> 3, prolog = head[1], count = head[2], frame = head[3];
        if (version != 1 && version != 2)
            return false;
        const size_t even = (size_t(count) + 1) & ~size_t(1);
        const size_t bytes = 4 + 2 * even + (flags & CHAININFO ? 12 : 0);
        const uint8_t *info = image(base + f.unwind, bytes);
        if (!info)
            return false;
        auto code = [&](size_t i) { return uint16_t(info[4 + 2 * i] | info[5 + 2 * i] << 8); };
        const uint8_t frame_reg = frame & 15;
        const uint64_t frame_offset = uint64_t(frame >> 4) * 16;
        const bool in_prolog = primary && pc_offset < prolog;
        uint64_t frame_base = g.r[RSP];
        if (frame_reg) {
            bool established = !in_prolog;
            for (size_t i = 0; i < count && !established; i++)
                established = ((code(i) >> 8) & 15) == SET_FPREG && (code(i) & 0xff) <= pc_offset;
            if (established)
                frame_base = g.r[frame_reg] - frame_offset;
        }
        for (size_t i = 0; i < count;) {
            const uint16_t c = code(i);
            const uint8_t at = c & 0xff, op = (c >> 8) & 15, arg = c >> 12;
            const size_t slots = slots_of(op, arg, version);
            if (!slots || i + slots > count)
                return false;
            if (!(in_prolog && at > pc_offset)) {
                uint64_t v = 0;
                switch (op) {
                case PUSH_NONVOL:
                    if (!stack(g.r[RSP], v))
                        return false;
                    g.r[arg] = v;
                    g.r[RSP] += 8;
                    break;
                case ALLOC_LARGE:
                    g.r[RSP] += arg == 0 ? uint64_t(code(i + 1)) * 8 : uint64_t(code(i + 1)) | uint64_t(code(i + 2)) << 16;
                    break;
                case ALLOC_SMALL:
                    g.r[RSP] += uint64_t(arg) * 8 + 8;
                    break;
                case SET_FPREG:
                    if (!frame_reg)
                        return false;
                    g.r[RSP] = g.r[frame_reg] - frame_offset;
                    break;
                case SAVE_NONVOL:
                case SAVE_NONVOL_FAR: {
                    const uint64_t offset =
                        op == SAVE_NONVOL ? uint64_t(code(i + 1)) * 8 : uint64_t(code(i + 1)) | uint64_t(code(i + 2)) << 16;
                    if (!stack(frame_base + offset, v))
                        return false;
                    g.r[arg] = v;
                    break;
                }
                case PUSH_MACHFRAME: {
                    if (arg > 1)
                        return false;
                    const uint64_t top = g.r[RSP] + (arg ? 8 : 0);
                    uint64_t rsp = 0;
                    if (!stack(top, v) || !stack(top + 24, rsp))
                        return false;
                    g.rip = v;
                    g.r[RSP] = rsp;
                    machframe = true;
                    break;
                }
                default:
                    break;
                }
            }
            i += slots;
        }
        if (!(flags & CHAININFO))
            break;
        const uint8_t *next = info + 4 + 2 * even;
        f.begin = uint32_t(next[0] | next[1] << 8 | next[2] << 16 | uint32_t(next[3]) << 24);
        f.end = uint32_t(next[4] | next[5] << 8 | next[6] << 16 | uint32_t(next[7]) << 24);
        f.unwind = uint32_t(next[8] | next[9] << 8 | next[10] << 16 | uint32_t(next[11]) << 24);
        primary = false;
        if (chain + 1 == MAX_CHAIN)
            return false;
    }
    if (machframe)
        return true;
    uint64_t ret = 0;
    if (!stack(g.r[RSP], ret))
        return false;
    g.rip = ret;
    g.r[RSP] += 8;
    return true;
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
