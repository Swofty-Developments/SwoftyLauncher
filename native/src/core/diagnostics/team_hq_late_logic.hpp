#pragma once

#include "core/diagnostics/team_hq_cars_logic.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

// The load-stall report kept back for Team HQ's front end cars, and the one line that says what Team HQ waits for.
//
// The game's deadlock warning asks for both of a stall's reports, and one game thread held elsewhere is enough to make
// the game warn before the cars exist (report 11451: both reports taken 40 s before the six cars). So this report has a
// budget of its own: it is due when a car part has been spawning for kCarWaitMs while Team HQ is Entering, and again
// only when the waiting cars or their states have changed, kLateReports in all.
//
// No name of a car's model, livery or team can be read: only its slot, its states, its decal service's ids
// (team_hq_cars_logic.hpp) and the asset groups the game said it did not find while Team HQ was Entering.

namespace runtime::team_hq {

constexpr uint64_t kCarWaitMs = 30000;
constexpr uint64_t kLateGapMs = 30000;
constexpr int kLateReports = 2;
constexpr uint32_t kPartSpawning = 1;
constexpr size_t kWaitSlots = kShownCars + 1;
constexpr size_t kMissingPaths = 3;
constexpr size_t kPathMax = 95;

inline bool waiting(const Car &c) { return c.part.read && c.part.state == kPartSpawning; }

// Takes every look at the cars while Team HQ is Entering, from one thread. A car that could not be read keeps its time.
class Late {
public:
    bool due(const Cars &cars, uint64_t now)
    {
        bool long_wait = false, single = false;
        uint64_t signature = 0;
        for (size_t i = 0; i < cars.got; i++) {
            const Car &c = cars.car[i];
            const size_t slot = c.single ? kShownCars : c.index;
            single = single || c.single;
            if (!c.part.read)
                continue;
            if (!waiting(c)) {
                since_[slot] = 0;
                continue;
            }
            if (!since_[slot] || (c.handle_read && handle_[slot] != c.handle)) {
                since_[slot] = now;
                handle_[slot] = c.handle;
            }
            long_wait = long_wait || now - since_[slot] >= kCarWaitMs;
            signature =
                signature * 1099511628211u ^
                (uint64_t(slot + 1) << 48 | uint64_t(handle_[slot]) << 24 | uint64_t(c.object_read ? c.load : 0xff) << 16 |
                 uint64_t(c.request_read ? c.request_state : 0xff) << 8 | uint64_t(c.decal.service_read ? c.decal.state : 0xff));
        }
        if (cars.read) {
            for (size_t i = cars.total; i < kShownCars; i++)
                since_[i] = 0;
            if (!single)
                since_[kShownCars] = 0;
        }
        seen_ = signature;
        if (!long_wait || taken_ >= kLateReports)
            return false;
        return !taken_ || (signature != signature_ && now - taken_at_ >= kLateGapMs);
    }

    void taken(uint64_t now)
    {
        taken_++;
        taken_at_ = now;
        signature_ = seen_;
    }

    int index() const { return taken_ + 1; }

    uint64_t longest(uint64_t now) const
    {
        uint64_t ms = 0;
        for (uint64_t at : since_)
            if (at && now - at > ms)
                ms = now - at;
        return ms;
    }

    // A new Entering of Team HQ: the cars are new, the budget is the process's.
    void restart()
    {
        for (uint64_t &at : since_)
            at = 0;
    }

private:
    uint64_t since_[kWaitSlots] = {};
    uint16_t handle_[kWaitSlots] = {};
    uint64_t seen_ = 0, signature_ = 0, taken_at_ = 0;
    int taken_ = 0;
};

// The distinct paths of the game's "Asset group not found" lines. A path with anything but a game path's characters is
// not kept.
struct Missing {
    size_t got = 0;
    bool more = false;
    char path[kMissingPaths][kPathMax + 1] = {};

    void clear() { *this = Missing{}; }

    void line(const char *text)
    {
        constexpr const char *kKey = "requested-path=\"";
        if (!text || std::strncmp(text, "[game] ", 7))
            return;
        const char *at = std::strstr(text + 7, "Asset group not found");
        at = at ? std::strstr(at, kKey) : nullptr;
        if (!at)
            return;
        at += std::strlen(kKey);
        char found[kPathMax + 1] = {};
        size_t n = 0;
        for (; *at && *at != '"'; at++) {
            const char c = *at;
            const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                               c == '.' || c == '/' || c == '-';
            if (!plain)
                return;
            if (n < kPathMax)
                found[n++] = c;
        }
        if (*at != '"')
            return;
        found[n] = 0;
        if (!n)
            std::snprintf(found, sizeof found, "(an empty path)");
        for (size_t i = 0; i < got; i++)
            if (!std::strcmp(path[i], found))
                return;
        if (got == kMissingPaths)
            more = true;
        else
            std::memcpy(path[got++], found, sizeof found);
    }
};

// The line support quotes; false and an empty line where no car is waiting. waited_ms 0 leaves the time out.
inline bool summary(const Cars &cars, const Missing &missing, uint64_t waited_ms, char *out, size_t cap)
{
    stall_order::Out o(out, cap);
    const Car *first = nullptr;
    size_t count = 0;
    for (size_t i = 0; i < cars.got; i++)
        if (waiting(cars.car[i])) {
            if (!first)
                first = &cars.car[i];
            count++;
        }
    if (!first)
        return false;
    if (first->single)
        o.put("Team HQ waits for the single car");
    else
        o.put("Team HQ waits for car #%zu", first->index);
    if (first->object_read && first->vehicle != kNoVehicle)
        o.put(" (vehicle %u)", unsigned(first->vehicle));
    o.put(", %zu car(s) still loading", count);
    if (waited_ms)
        o.put(" after %llu s", (unsigned long long)(waited_ms / 1000));
    const char *words = first->decal.service_read ? decal_wait_words(first->decal.state) : nullptr;
    if (words)
        o.put(": its decal service is %s", words);
    else if (first->request_read)
        o.put(": its vehicle request is in state %u %s", unsigned(first->request_state),
              sl::request_state_text(first->request_state));
    else if (first->object_read)
        o.put(": its load is %s", load_name(first->load));
    else
        o.put(": what it waits for is not readable");
    o.put("; asset groups not found:");
    for (size_t i = 0; i < missing.got; i++)
        o.put("%s %s", i ? "," : "", missing.path[i]);
    if (!missing.got)
        o.put(" none seen");
    if (missing.more)
        o.put(" and more");
    return true;
}

}
