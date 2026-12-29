#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>

// When a time advance in the career hub has stopped (time_advance.cpp). Healthy advances move a day, and a co-op one
// gets both players ready 10-11 s after it begins. A stopped one raises no hang signal and leaves the flow in
// StateTeamHQTimeAdvance, so nothing else in the log says it happened.
//
// The only progress counted is the career day: screens and flow transitions come from a player waiting, too. A line is
// due kFirstMs after the advance began or its day last moved, and again at kSecondMs, at most kMaxLines a process.

namespace runtime::time_advance {

constexpr uint64_t kFirstMs = 30000;
constexpr uint64_t kSecondMs = 120000;
constexpr uint64_t kPollMs = 1000;
constexpr int kMaxLines = 8;

struct Due {
    bool report = false;
    uint64_t still_ms = 0; // since the advance began or its day last moved
    uint64_t in_ms = 0;    // since the advance began
    bool day_read = false;
    unsigned day = 0;
    unsigned days_passed = 0;
};

class Watch {
public:
    void flow(bool advancing, uint64_t now)
    {
        if (advancing && !inside_) {
            entered_ = moved_ = polled_ = now;
            said_ = 0;
            day_read_ = false;
            days_ = 0;
        }
        inside_ = advancing;
    }

    bool due(uint64_t now) const { return inside_ && lines_ < kMaxLines && now - polled_ >= kPollMs; }

    Due poll(uint64_t now, bool day_read, unsigned day)
    {
        Due d;
        if (!inside_ || lines_ >= kMaxLines || now < moved_)
            return d;
        polled_ = now;
        if (day_read) {
            if (day_read_ && day != day_) {
                days_ += day > day_ ? day - day_ : 0;
                moved_ = now;
                said_ = 0;
            }
            day_ = day;
            day_read_ = true;
        }
        const uint64_t still = now - moved_;
        if (said_ >= 2 || still < (said_ ? kSecondMs : kFirstMs))
            return d;
        said_ = still >= kSecondMs ? 2 : 1;
        lines_++;
        d.report = true;
        d.still_ms = still;
        d.in_ms = now - entered_;
        d.day_read = day_read_;
        d.day = day_;
        d.days_passed = days_;
        return d;
    }

private:
    bool inside_ = false;
    uint64_t entered_ = 0, moved_ = 0, polled_ = 0;
    int said_ = 0, lines_ = 0;
    bool day_read_ = false;
    unsigned day_ = 0, days_ = 0;
};

inline size_t line(const Due &d, const char *screen, const char *flow, const char *coop, char *out, size_t cap)
{
    if (!out || !cap)
        return 0;
    char day[64];
    if (d.day_read)
        std::snprintf(day, sizeof day, "%u (%u day(s) passed in this advance)", d.day, d.days_passed);
    else
        std::snprintf(day, sizeof day, "not readable");
    int n = std::snprintf(out, cap,
                          "[career] time advance: no day has passed for %llu s, %llu s after it began: career day %s, newest "
                          "screen \"%s\", last flow \"%s\", co-op %s",
                          static_cast<unsigned long long>(d.still_ms / 1000), static_cast<unsigned long long>(d.in_ms / 1000),
                          day, screen && screen[0] ? screen : "none seen", flow && flow[0] ? flow : "none seen", coop);
    return n < 0 ? 0 : size_t(n) >= cap ? cap - 1 : size_t(n);
}

}
