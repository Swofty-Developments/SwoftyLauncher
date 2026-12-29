#pragma once

#include "core/diagnostics/crash/stall_order_logic.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>

// The last lines of the engine's decal, vehicle spawn and car manager channels, kept in memory for the load-stall
// report (core's Team HQ section reads them through SwoftyGameLogRecent). Nothing of them goes to loader.log. The same
// format in a row is one entry with its count, the first line and the latest one, and no more than PER_SECOND new
// entries are taken in a second. A state change line is kept apart, one entry each and outside the rate limit, so the
// busier lines neither push it out nor crowd it out.

namespace gamelog::recent {

inline constexpr const char *CHANNELS[] = {"CUSTOMISATION_DECALS", "VEHICLE_SPAWNING_SYSTEM", "FRONTEND_SCENE_CAR_MANAGER"};
constexpr size_t KEPT = 64, STEPS = 48, TEXT = 192;
constexpr uint32_t PER_SECOND = 100;
inline constexpr const char *TITLE = "\n== Game log, decal, vehicle spawn and car manager channels";

inline int channel(const char *name)
{
    for (size_t i = 0; i < sizeof CHANNELS / sizeof *CHANNELS; i++)
        if (!std::strcmp(name, CHANNELS[i]))
            return int(i);
    return -1;
}

class Ring {
public:
    // Where to write the line's TEXT bytes, the entry's first or its latest, or null when it is left out.
    char *add(int channel, const char *format, uint64_t now_ms)
    {
        if (std::strstr(format, "changing state from %s")) {
            Step &s = step[steps++ % STEPS];
            s = Step{};
            s.channel = channel;
            s.ms = now_ms;
            return s.text;
        }
        if (total) {
            Entry &last = entry[(total - 1) % KEPT];
            if (last.format == format && last.channel == channel) {
                last.times++;
                last.ms = now_ms;
                return last.latest;
            }
        }
        if (now_ms / 1000 != second) {
            second = now_ms / 1000;
            taken = 0;
        }
        if (taken >= PER_SECOND) {
            left_out++;
            return nullptr;
        }
        taken++;
        Entry &e = entry[total++ % KEPT];
        e = Entry{};
        e.channel = channel;
        e.format = format;
        e.ms = now_ms;
        e.times = 1;
        return e.first;
    }

    size_t write(char *out, size_t cap, uint64_t now_ms) const
    {
        runtime::stall_order::Out o(out, cap);
        const size_t shown = total < KEPT ? size_t(total) : KEPT;
        o.put("%s (last %zu of %llu entries, %llu over the rate limit)\n", TITLE, shown, (unsigned long long)total,
              (unsigned long long)left_out);
        for (size_t i = 0; i < shown; i++) {
            const Entry &e = entry[(total - shown + i) % KEPT];
            o.put("  %.1f s ago %s: %s\n", double(now_ms - e.ms) / 1000, CHANNELS[e.channel], e.first);
            if (e.times > 1)
                o.put("      x%u, latest: %s\n", e.times, e.latest);
        }
        const size_t kept = steps < STEPS ? size_t(steps) : STEPS;
        o.put("  state changes (last %zu of %llu)\n", kept, (unsigned long long)steps);
        for (size_t i = 0; i < kept; i++) {
            const Step &s = step[(steps - kept + i) % STEPS];
            o.put("  %.1f s ago %s: %s\n", double(now_ms - s.ms) / 1000, CHANNELS[s.channel], s.text);
        }
        return o.size();
    }

private:
    struct Step {
        uint64_t ms;
        int channel;
        char text[TEXT];
    };
    struct Entry {
        uint64_t ms;
        const char *format;
        int channel;
        uint32_t times;
        char first[TEXT], latest[TEXT];
    };
    Entry entry[KEPT] = {};
    Step step[STEPS] = {};
    uint64_t total = 0, steps = 0, left_out = 0, second = 0;
    uint32_t taken = 0;
};

}
