#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/career/bag_scan_logic.hpp"
#include "core/career/calendar_hash_logic.hpp"
#include "core/career/calendar_needs_logic.hpp"

// The race weekends each career slot's data holds, read from the slot's own bytes, so a career that is not open is
// counted too. A race weekend is a bag with the stat id of a race weekend row next to the hash of that row's label:
// a live row, or one row-ids.json keeps for an add-on that is off, whose weekends the game drops as it loads. A weekend
// of any other row is not counted.

namespace career::slot_weekends {

namespace bs = career::bag_scan;

constexpr uint64_t MAX_DATA = 64ull << 20;
constexpr size_t MAX_STATS = 64;
constexpr const char *LOST = "[saves] race dates lost:";

using Keys = std::set<std::pair<uint16_t, uint32_t>>;

inline Keys keys_of(const career::calendar_hash::Rows &rows)
{
    Keys keys;
    for (const auto &[stat, labels] : rows)
        for (const std::string &label : labels)
            keys.emplace(stat, career::calendar_hash::name_hash(label));
    return keys;
}

// The keys of the race weekend rows row-ids.json gives an id to that no live row has.
inline Keys off_keys(const career::calendar_needs::Owners &rows, const Keys &live)
{
    Keys off;
    for (const auto &[id, owners] : rows)
        for (const auto &[addon, labels] : owners)
            for (const std::string &label : labels) {
                const std::pair<uint16_t, uint32_t> key{uint16_t(id), career::calendar_hash::name_hash(label)};
                if (id >= 0 && id < 0xffff && !live.count(key))
                    off.insert(key);
            }
    return off;
}

// The race weekends a slot holds, and how many of them are of rows that are not live.
struct Found {
    size_t all = 0, off = 0;
    Found() = default;
    Found(size_t all, size_t off = 0) : all(all), off(off) {}
    bool operator==(const Found &) const = default;
};

// Both walks take bytes that bs::whole_bag has passed.
inline size_t walk_bag(const uint8_t *d, size_t n, size_t pos, const Keys &keys, Keys &found);

inline size_t walk_value(const uint8_t *d, size_t n, size_t pos, uint32_t type, const Keys &keys, Keys &found)
{
    if (type == bs::PBAG)
        return walk_bag(d, n, pos, keys, found);
    if (type != bs::PLST)
        return bs::skip_value(d, n, pos, type, 0);
    uint64_t count = bs::le(d + pos + 8, 8);
    pos += 16;
    for (uint64_t i = 0; i < count; i++)
        pos = walk_value(d, n, pos + 4, uint32_t(bs::le(d + pos, 4)), keys, found);
    return pos;
}

inline size_t walk_bag(const uint8_t *d, size_t n, size_t pos, const Keys &keys, Keys &found)
{
    uint64_t count = bs::le(d + pos + 8, 8);
    pos += 16;
    std::vector<uint32_t> stats, numbers;
    for (uint64_t i = 0; i < count; i++) {
        pos += 1 + d[pos];
        uint32_t type = uint32_t(bs::le(d + pos, 4));
        pos += 4;
        if (type == bs::fourcc("ui16") || type == bs::fourcc("si16") || type == bs::fourcc("ui32") ||
            type == bs::fourcc("si32")) {
            uint32_t v = uint32_t(bs::le(d + pos, bs::fixed_size(type)));
            if (v < 0xffff)
                stats.push_back(v);
            if (bs::fixed_size(type) == 4)
                numbers.push_back(v);
        } else if (type == bs::fourcc("dbrf") && d[pos]) {
            for (size_t k = 0; k < d[pos + 1]; k++)
                numbers.push_back(uint32_t(bs::le(d + pos + 2 + k * 4, 4)));
        }
        pos = walk_value(d, n, pos, type, keys, found);
    }
    if (stats.size() <= MAX_STATS)
        for (uint32_t stat : stats)
            for (uint32_t number : numbers)
                if (keys.count({uint16_t(stat), number}))
                    found.emplace(uint16_t(stat), number);
    return pos;
}

// Turns a slot's bytes into the bag they hold (slot_data_unpack.hpp).
using Unpack = bool (*)(const uint8_t *d, size_t n, std::vector<uint8_t> &out);

// Nothing when the bytes, unpacked or as they are, are not one whole bag.
inline std::optional<Found> count(const uint8_t *d, size_t n, const Keys &keys, Unpack unpack = nullptr, const Keys &off = {})
{
    std::vector<uint8_t> plain;
    if (d && unpack && unpack(d, n, plain)) {
        d = plain.data();
        n = plain.size();
    }
    if (!d || !bs::whole_bag(d, n))
        return std::nullopt;
    Keys all = keys, found;
    all.insert(off.begin(), off.end());
    walk_bag(d, n, 0, all, found);
    Found out(found.size());
    for (const auto &key : found)
        out.off += off.count(key);
    return out;
}

inline uint64_t digest(const uint8_t *d, size_t n)
{
    uint64_t h = 0xcbf29ce484222325ull;
    for (; n >= 8; d += 8, n -= 8) {
        uint64_t word = 0;
        std::memcpy(&word, d, 8);
        h = (h ^ word) * 0x100000001b3ull;
        h ^= h >> 32;
    }
    for (; n; d++, n--)
        h = (h ^ *d) * 0x100000001b3ull;
    return h;
}

// count() for a slot whose bytes or rows changed since it was last counted; otherwise the count it gave then.
class Counts {
    struct Counted {
        size_t size = 0;
        uint64_t hash = 0;
        std::optional<Found> weekends;
    };
    std::map<std::string, Counted> slots;
    Keys rows, off_rows;

public:
    size_t walked = 0;

    std::optional<Found> of(const std::string &key, const uint8_t *d, size_t n, const Keys &keys, Unpack unpack = nullptr,
                            const Keys &off = {})
    {
        if (keys != rows || off != off_rows) {
            slots.clear();
            rows = keys;
            off_rows = off;
        }
        const uint64_t hash = digest(d, n);
        auto it = slots.find(key);
        if (it != slots.end() && it->second.size == n && it->second.hash == hash)
            return it->second.weekends;
        ++walked;
        return (slots[key] = {n, hash, count(d, n, keys, unpack, off)}).weekends;
    }
};

constexpr double SLOW_MS = 20;

// The time of a profile save's count is logged once a session, and again whenever it is slow.
inline bool say_time(double ms, bool &said)
{
    const bool say = !said || ms > SLOW_MS;
    said = true;
    return say;
}

// The size and first bytes of data that did not read: format bytes, nothing of the player's.
inline std::string head(const uint8_t *d, size_t n)
{
    std::string out = std::to_string(n) + " bytes, start ";
    for (size_t i = 0; i < n && i < 16; i++) {
        char hex[3];
        snprintf(hex, sizeof hex, "%02x", d[i]);
        out += hex;
    }
    return out;
}

struct Slot {
    std::string key, where;
    std::optional<Found> weekends;
    std::string unread = {};
};

// A slot's count is logged when it is first read, when it changes and at every profile load that reads none. A slot
// that had race weekends at the profile load and is saved with none, or with fewer of add-ons that are off, gets one
// warning.
class Tracker {
    struct State {
        Found loaded, last;
        bool warned = false, unread = false;
    };
    std::map<std::string, State> slots;

public:
    std::vector<std::string> note(const std::vector<Slot> &read, bool at_load)
    {
        std::vector<std::string> lines;
        const std::string when = at_load ? "profile load" : "profile save";
        for (const Slot &s : read) {
            auto it = slots.find(s.key);
            const bool known = it != slots.end() && !it->second.unread;
            State &state = slots[s.key];
            if (!s.weekends) {
                if (at_load || it == slots.end())
                    lines.push_back("[saves] career dates: " + s.where + ": its career data did not read at " + when +
                                    (s.unread.empty() ? "" : " (" + s.unread + ")"));
                if (!known)
                    state.unread = true;
                continue;
            }
            const Found n = *s.weekends;
            if (!known || n != state.last || (at_load && !n.all))
                lines.push_back("[saves] career dates: " + s.where + ": " + std::to_string(n.all) +
                                " race weekend(s) in its save data at " + when +
                                (n.off ? ", " + std::to_string(n.off) + " of them of add-ons that are off" : ""));
            if (at_load || !known) {
                state.loaded = n;
                state.warned = false;
            } else if (!state.warned && ((!n.all && state.loaded.all) || n.off < state.loaded.off)) {
                const std::string kept = n.all ? std::to_string(n.all) + " race weekend(s)" : "no race weekend";
                lines.push_back(std::string(LOST) + " " + s.where + ": this profile save writes it with " + kept + ", it had " +
                                std::to_string(state.loaded.all) + " at the profile load");
                state.warned = true;
            }
            state.last = n;
            state.unread = false;
        }
        return lines;
    }
};

}
