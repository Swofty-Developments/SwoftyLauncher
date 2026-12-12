#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

// Replay chunks (SWOFTY_CAP_REPLAY_CHUNKS): the replay recorder stores each recordable's state with a 16-bit size and
// serializes it into a static scratch of 0x10080 bytes, so a state past 0xff00 bytes (VehicleHelperSystem from about 50
// cars, SessionStrategySystem from about 55) is split. The parent writes its state as is up to the limit; past it, a
// header and the first slice, and three companion recordables registered right after it write a tag and the next
// slices in the same frame. The reader holds the parent's slice until every companion of the same sequence has
// delivered its own, then applies the whole state once; anything missing or mismatched drops the held state, so the
// parent keeps the state it has rather than reading a partial one.
namespace swofty_core::capacity::replay_chunks {

inline constexpr uint32_t MAGIC = 0x4b435753;
inline constexpr uint32_t HEADER = 16;
inline constexpr uint32_t TAG = 8;
inline constexpr uint32_t LIMIT = 0xff00;
inline constexpr uint32_t SMALLEST = 0x400;
inline constexpr uint32_t COMPANIONS = 3;

struct Header {
    uint32_t magic;
    uint32_t total;
    uint32_t seq;
    uint16_t chunks;
    uint16_t limit_pages;
};
static_assert(sizeof(Header) == HEADER);

struct Tag {
    uint32_t seq;
    uint32_t part;
};
static_assert(sizeof(Tag) == TAG);

struct Sizes {
    uint32_t limit = LIMIT;

    constexpr uint32_t first() const { return limit - HEADER; }
    constexpr uint32_t next() const { return limit - TAG; }
    constexpr uint64_t capacity() const { return first() + uint64_t(COMPANIONS) * next(); }
    constexpr uint16_t pages() const { return uint16_t(limit >> 8); }
};

inline constexpr Sizes sizes_for(uint64_t test_cap)
{
    if (!test_cap || test_cap >= LIMIT)
        return {};
    const uint64_t rounded = test_cap & ~uint64_t(0xff);
    return {rounded < SMALLEST ? SMALLEST : uint32_t(rounded)};
}

inline constexpr bool valid_pages(uint16_t pages) { return pages >= (SMALLEST >> 8) && pages <= (LIMIT >> 8); }

inline constexpr uint32_t chunks_for(const Sizes &s, uint64_t total)
{
    return total <= s.first() ? 0 : uint32_t((total - s.first() + s.next() - 1) / s.next());
}

struct Slice {
    uint64_t offset;
    uint32_t length;
};

inline constexpr Slice slice_of(const Sizes &s, uint64_t total, uint32_t part)
{
    if (!part)
        return {0, uint32_t(total < s.first() ? total : s.first())};
    const uint64_t offset = s.first() + uint64_t(part - 1) * s.next();
    if (offset >= total)
        return {offset, 0};
    const uint64_t left = total - offset;
    return {offset, uint32_t(left < s.next() ? left : s.next())};
}

enum class Write { plain, chunked, dropped };

struct WritePlan {
    Write how;
    uint32_t chunks;
};

inline constexpr WritePlan plan_write(const Sizes &s, uint64_t n, bool starts_with_magic)
{
    if (n <= s.limit && !starts_with_magic)
        return {Write::plain, 0};
    if (n > s.capacity())
        return {Write::dropped, 0};
    return {Write::chunked, chunks_for(s, n)};
}

inline bool starts_with_magic(const uint8_t *state, uint64_t n)
{
    uint32_t first = 0;
    if (n < sizeof first)
        return false;
    std::memcpy(&first, state, sizeof first);
    return first == MAGIC;
}

// The write side of one parent. Each frame the recorder serializes the parent and then its companions in order; a
// state that needs companions is chunked only when they followed the parent's previous write, which proves they are
// registered right after it in this registry, and is dropped otherwise.
struct Writer {
    uint32_t seq = 0;
    uint32_t total = 0;
    uint32_t chunks = 0;
    bool pending = false;
    bool seen = false;

    WritePlan parent(const Sizes &s, uint64_t n, bool magic)
    {
        if (pending)
            seen = false;
        WritePlan p = plan_write(s, n, magic);
        if (p.how == Write::chunked && p.chunks && !seen)
            p = {Write::dropped, 0};
        ++seq;
        total = n > 0xffffffffull ? 0xffffffffu : uint32_t(n);
        chunks = p.how == Write::chunked ? p.chunks : 0;
        pending = true;
        return p;
    }

    bool companion(uint32_t part)
    {
        const bool write = pending && part >= 1 && part <= chunks;
        if (part == COMPANIONS && pending) {
            pending = false;
            seen = true;
        }
        return write;
    }
};

enum class Step { stock, held, apply, dropped, stored, ignored };

// The read side of one parent: the parent's stored state, then its companions' records in the same pass.
struct Assembly {
    Sizes sizes{};
    uint32_t seq = 0;
    uint32_t total = 0;
    uint32_t chunks = 0;
    uint32_t have = 0;
    bool held = false;

    Step parent(const uint8_t *state, uint64_t len)
    {
        held = false;
        if (len < HEADER || !starts_with_magic(state, len))
            return Step::stock;
        Header h{};
        std::memcpy(&h, state, HEADER);
        if (!valid_pages(h.limit_pages))
            return Step::dropped;
        const Sizes s{uint32_t(h.limit_pages) << 8};
        if (h.total > s.capacity() || h.chunks != chunks_for(s, h.total) || len - HEADER != slice_of(s, h.total, 0).length)
            return Step::dropped;
        sizes = s;
        seq = h.seq;
        total = h.total;
        chunks = h.chunks;
        have = 0;
        if (!chunks)
            return Step::apply;
        held = true;
        return Step::held;
    }

    Step companion(const uint8_t *record, uint64_t len, Slice &into)
    {
        if (len < TAG)
            return Step::ignored;
        if (!held)
            return Step::ignored;
        Tag t{};
        std::memcpy(&t, record, TAG);
        const uint32_t bit = t.part >= 1 && t.part <= COMPANIONS ? 1u << t.part : 0;
        into = slice_of(sizes, total, t.part);
        if (t.seq != seq || !bit || t.part > chunks || (have & bit) || len - TAG != into.length) {
            held = false;
            return Step::dropped;
        }
        have |= bit;
        if (have != (((1u << chunks) - 1) << 1))
            return Step::stored;
        held = false;
        return Step::apply;
    }
};

} // namespace swofty_core::capacity::replay_chunks
