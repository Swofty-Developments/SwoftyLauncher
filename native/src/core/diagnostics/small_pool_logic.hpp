#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>

// The game's GLOBAL_SMALL_ALLOCS pool (NeMemorySmallblockAllocatorLockfree, Steam 1.0.145 layout): the game's allocations of
// up to 0x300 bytes come from one 1 GiB reservation. [pool+0xc8] is its base address, [pool+0xd0] its size and [pool+0xd8]
// how much of it is committed, an offset from the base and not an address: commitMoreBlocks (0x396ec90) refuses to grow when
// [+0xd8] + 1 MiB > [+0xd0]. The game commits the first 570 MiB at start. When the pool is full the allocator (0x396dfd0)
// calls commitMoreBlocks again and again until another thread frees a block, so the thread that asks can spin for ever. The
// stack of the first failure is whoever asked next, which need not be what filled the pool.
namespace runtime::small_pool {

constexpr uint64_t kBase = 0xc8;
constexpr uint64_t kCapacity = 0xd0;
constexpr uint64_t kCommitted = 0xd8;
constexpr uint64_t kMaxCapacity = 1ull << 36;

using Read = bool (*)(uint64_t at, void *out, size_t n);

enum class Verdict : uint8_t { ok, unread, shape };

struct Reading {
    Verdict verdict = Verdict::unread;
    uint64_t base = 0;
    uint64_t capacity = 0;
    uint64_t committed = 0;
};

inline Reading capture(Read read, uint64_t pool)
{
    Reading r;
    if (!pool || !read || !read(pool + kBase, &r.base, 8) || !read(pool + kCapacity, &r.capacity, 8) ||
        !read(pool + kCommitted, &r.committed, 8))
        return r;
    bool shaped = r.base && r.capacity && r.capacity <= kMaxCapacity && r.committed <= r.capacity;
    r.verdict = shaped ? Verdict::ok : Verdict::shape;
    return r;
}

inline int line(const Reading &r, const char *when, char *out, size_t cap)
{
    if (r.verdict == Verdict::ok)
        return std::snprintf(out, cap, "GLOBAL_SMALL_ALLOCS pool: %llu of %llu MiB committed at %s",
                             (unsigned long long)(r.committed >> 20), (unsigned long long)(r.capacity >> 20), when);
    return std::snprintf(out, cap, "GLOBAL_SMALL_ALLOCS pool: %s at %s",
                         r.verdict == Verdict::shape ? "the fields do not look like the pool" : "not readable", when);
}

}
