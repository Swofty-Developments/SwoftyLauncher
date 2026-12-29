// Host-native unit test for the core's stopped time advance log (native/src/core/career/time_advance_logic.hpp): an
// advance whose day stops gets a line at 30 s and at 120 s, and a moving one gets none. Built and run by
// native/test/run_tests.sh time_advance.

#include "core/career/time_advance_logic.hpp"

#include <cstdio>
#include <cstring>

namespace ta = runtime::time_advance;

static int g_fail;

#define CHECK(c)                                                                                                                 \
    do {                                                                                                                         \
        if (!(c)) {                                                                                                              \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                                              \
            g_fail++;                                                                                                            \
        }                                                                                                                        \
    } while (0)

struct Game {
    ta::Watch w;
    uint64_t now = 1000;
    unsigned day = 500;
    bool read = true;
    int lines = 0;
    ta::Due last;

    void begin() { w.flow(true, now); }
    void end() { w.flow(false, now); }

    // A tick every 100 ms; a day passes every day_ms.
    void run(uint64_t ms, uint64_t day_ms = 0)
    {
        for (uint64_t at = 100; at <= ms; at += 100) {
            now += 100;
            if (day_ms && at % day_ms == 0)
                day++;
            if (!w.due(now))
                continue;
            ta::Due d = w.poll(now, read, day);
            if (d.report) {
                lines++;
                last = d;
            }
        }
    }
};

static void stopped()
{
    Game g;
    g.run(60000);
    CHECK(g.lines == 0);
    g.begin();
    g.run(ta::kFirstMs - 100);
    CHECK(g.lines == 0);
    g.run(1100);
    CHECK(g.lines == 1 && g.last.day_read && g.last.day == 500 && g.last.days_passed == 0);
    g.run(ta::kSecondMs - ta::kFirstMs - 2000);
    CHECK(g.lines == 1);
    g.run(3000);
    CHECK(g.lines == 2 && g.last.still_ms >= ta::kSecondMs);
    g.run(600000);
    CHECK(g.lines == 2);
}

static void moving_then_stopped()
{
    Game g;
    g.begin();
    g.run(200000, 5000);
    CHECK(g.lines == 0);
    g.run(ta::kFirstMs + 1000);
    CHECK(g.lines == 1 && g.last.days_passed == 40 && g.last.day == 540 && g.last.in_ms >= 229000);
    g.run(2000, 1000);
    g.run(ta::kFirstMs + 1000);
    CHECK(g.lines == 2);
}

static void left_and_entered_again()
{
    Game g;
    g.begin();
    g.run(20000);
    g.end();
    g.run(60000);
    g.begin();
    g.run(20000);
    CHECK(g.lines == 0);
    g.run(11000);
    CHECK(g.lines == 1 && g.last.in_ms < 32000);
}

static void unread_day_and_the_limit()
{
    Game g;
    g.read = false;
    g.begin();
    g.run(ta::kFirstMs + 1000, 1000);
    CHECK(g.lines == 1 && !g.last.day_read);

    for (int i = 0; i < 20; i++) {
        g.end();
        g.run(100);
        g.begin();
        g.run(ta::kFirstMs + 1000);
    }
    CHECK(g.lines == ta::kMaxLines);
}

static void text()
{
    ta::Due d;
    d.still_ms = 30400;
    d.in_ms = 45000;
    d.day_read = true;
    d.day = 540;
    d.days_passed = 3;
    char out[512];
    ta::line(d, "TeamHQ", "StateTeamHQTimeAdvance", "yes (host)", out, sizeof out);
    CHECK(std::strstr(out, "for 30 s, 45 s after it began: career day 540 (3 day(s) passed"));
    CHECK(std::strstr(out, "newest screen \"TeamHQ\""));
    CHECK(std::strstr(out, "co-op yes (host)"));
    d.day_read = false;
    ta::line(d, "", nullptr, "no", out, sizeof out);
    CHECK(std::strstr(out, "career day not readable"));
    CHECK(std::strstr(out, "newest screen \"none seen\""));
}

int main()
{
    stopped();
    moving_then_stopped();
    left_and_entered_again();
    unread_day_and_the_limit();
    text();
    if (g_fail)
        std::printf("%d check(s) failed\n", g_fail);
    return g_fail ? 1 : 0;
}
