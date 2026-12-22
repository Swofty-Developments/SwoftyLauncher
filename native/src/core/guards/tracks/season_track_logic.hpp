#pragma once

#include <cstdint>

namespace runtime::season_track {

constexpr uintptr_t EVENTS_BEGIN = 0x288;
constexpr uintptr_t EVENTS_END = 0x290;
constexpr uintptr_t EVENT_TRACK = 0x278;
constexpr uint64_t MAX_EVENTS = 4096;

inline bool event_slot(uint64_t begin, uint64_t end, uint64_t index, uint64_t &slot)
{
    if (!begin || end < begin || (end - begin) % 8 || (end - begin) / 8 > MAX_EVENTS || index >= (end - begin) / 8)
        return false;
    slot = begin + index * 8;
    return true;
}

enum class Row { present, empty, past_end };

// What the tracks table (rows of 16 bytes by track id, `count` of them) has for `track`, `record` being the pointer its
// row holds. An id no loaded track has is an empty row below the highest id and past the end above it.
inline Row row_of(uint64_t track, uint64_t count, uint64_t record)
{
    if ((track & 0xff) >= count)
        return Row::past_end;
    return record ? Row::present : Row::empty;
}

// The track byte at the in-range site, where the game has already shifted it into a row offset.
inline uint64_t track_of_offset(uint64_t offset) { return (offset >> 4) & 0xff; }

enum class Fix { none, unanswered, filled };

// The event names `track`, which this game has no record of, and rdi is null. `tell` says whether a listener ends the
// join: then rdi becomes `no_track` and `zero` clears the event's stored byte. With no such listener nothing changes and
// the game faults as it does without the guard, since going on would put the player on another track than the host's.
template <typename Context, typename Tell, typename Zero>
Fix fill_missing(Context &c, uint64_t track, uint64_t no_track, Tell tell, Zero zero)
{
    if (!tell(uint32_t(track), uint32_t(c.rbp)))
        return Fix::unanswered;
    c.rdi = no_track;
    zero(track);
    return Fix::filled;
}

// The empty row site: only a row without a record is the guard's.
template <typename Context, typename Tell, typename Zero>
Fix fill_empty_row(Context &c, uint64_t no_track, Tell tell, Zero zero)
{
    uint64_t track = track_of_offset(c.r8);
    if (row_of(track, c.rdx, c.rdi) != Row::empty)
        return Fix::none;
    return fill_missing(c, track, no_track, tell, zero);
}

inline bool owns_track(uint64_t stored, uint64_t named) { return (stored & 0xff) == (named & 0xff); }

}
