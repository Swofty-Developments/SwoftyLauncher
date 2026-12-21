// Host-native unit test for the core's session freeze watch (native/src/core/diagnostics/session_freeze_logic.hpp): a
// session whose frames or physics updates stop gets one report before Windows ends the game, and a load, a pause, an
// alt-tab, a debugger, a close or a stopped process gets none. Built and run by native/test/run_tests.sh session_freeze.

#include "core/diagnostics/session_freeze_logic.hpp"

#include <cstdio>
#include <cstring>

namespace sf = runtime::session_freeze;

static int g_fail;

#define CHECK(c)                                                                                                                 \
    do {                                                                                                                         \
        if (!(c)) {                                                                                                              \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                                              \
            g_fail++;                                                                                                            \
        }                                                                                                                        \
    } while (0)

struct Game {
    sf::Watch w;
    sf::Look l;
    int reports = 0;
    uint64_t first_at = 0;
    sf::Due last;

    Game()
    {
        w.flow(sf::Entering, "StateLoadSession", 1000);
        w.flow(sf::None, "StateLoadSession", 20000);
        w.flow(sf::Entering, "StateSession", 20000);
        w.flow(sf::Updating, "StateSession", 20500);
        l.now = 20500;
        play(10);
    }

    void poll()
    {
        l.now += 1000;
        sf::Due d = w.poll(l);
        if (!d.what)
            return;
        if (!reports++)
            first_at = l.now;
        last = d;
    }

    void play(int seconds)
    {
        for (int i = 0; i < seconds; i++) {
            l.frame_at = l.step_at = l.now + 1000;
            l.frames += 90;
            l.steps += 60;
            poll();
        }
    }

    void frozen(int seconds)
    {
        for (int i = 0; i < seconds; i++)
            poll();
    }
};

static void frames_stop()
{
    Game g;
    CHECK(g.reports == 0);
    uint64_t stopped = g.l.frame_at;
    g.frozen(40);
    CHECK(g.reports == 1);
    CHECK(g.last.what == sf::Frame && g.last.index == 1);
    CHECK(g.first_at - stopped >= sf::kSilentMs && g.first_at - stopped <= 7000);
    char why[256];
    sf::headline(g.last, why, sizeof why);
    CHECK(
        !std::strcmp(why, "the session froze: the game has drawn no frame for 6.0 s, 16.0 s after the session started running"));
}

static void budget()
{
    Game g;
    for (int i = 0; i < 6; i++) {
        g.frozen(8);
        g.play(5);
    }
    CHECK(g.reports == sf::kMaxReports);
}

static void hitch()
{
    Game g;
    g.frozen(5);
    g.play(30);
    CHECK(g.reports == 0);
}

static void step_stops()
{
    Game g;
    uint64_t step = g.l.step_at;
    g.l.steps_inside = 1;
    for (int i = 0; i < 20; i++) {
        g.l.frame_at = g.l.now + 1000;
        g.l.frames += 90;
        g.poll();
    }
    CHECK(g.reports == 1);
    CHECK(g.last.what == sf::Step && g.last.silent_ms >= sf::kSilentMs && g.first_at - step <= 7000);
}

static void paused_physics()
{
    Game g;
    g.l.paused = true;
    for (int i = 0; i < 120; i++) {
        g.l.frame_at = g.l.now + 1000;
        g.poll();
    }
    CHECK(g.reports == 0);
}

static void paused_frame()
{
    Game g;
    g.l.paused = true;
    g.frozen(7);
    CHECK(g.reports == 0);
    g.frozen(2);
    CHECK(g.reports == 1);
}

static void loads()
{
    Game g;
    g.l.loading = true;
    g.frozen(60);
    CHECK(g.reports == 0);

    Game u;
    u.w.flow(sf::Entering, "StateUnloadSession", u.l.now);
    u.frozen(60);
    CHECK(u.reports == 0);

    Game n;
    CHECK(!n.w.flow(sf::None, "StateSession", n.l.now));
    CHECK(n.w.flow(sf::Entering, "StateLoadSession", n.l.now));
    n.frozen(200);
    CHECK(n.reports == 0);
    n.w.flow(sf::None, "StateLoadSession", n.l.now);
    n.w.flow(sf::Updating, "StateSession", n.l.now);
    n.frozen(60);
    CHECK(n.reports == 0);
    n.play(3);
    n.frozen(8);
    CHECK(n.reports == 1);

    Game m;
    m.w.flow(sf::Exiting, "StateSession", m.l.now);
    m.frozen(60);
    CHECK(m.reports == 0);
}

static void alt_tab()
{
    Game before;
    before.l.away = true;
    before.play(1);
    before.frozen(300);
    CHECK(before.reports == 0);
    before.l.away = false;
    before.frozen(3);
    before.play(10);
    CHECK(before.reports == 0);

    Game with;
    with.l.away = true;
    with.frozen(300);
    CHECK(with.reports == 0);

    Game after;
    after.frozen(4);
    after.l.away = true;
    after.frozen(5);
    CHECK(after.reports == 1);
}

static void stopped_process()
{
    Game g;
    g.l.now += 3600000;
    g.poll();
    CHECK(g.reports == 0);
    g.play(5);
    CHECK(g.reports == 0);

    Game d;
    d.l.debugger = true;
    d.frozen(60);
    d.l.debugger = false;
    d.frozen(3);
    d.play(5);
    CHECK(d.reports == 0);

    Game c;
    c.l.closing = true;
    c.frozen(60);
    CHECK(c.reports == 0);
}

static void text()
{
    Game g;
    g.frozen(7);
    char b[2048];
    size_t n = g.w.describe(g.l, b, sizeof b);
    CHECK(n == std::strlen(b));
    CHECK(std::strstr(b, "last frame tick: 7.0 s ago, 900 since the core loaded\n"));
    CHECK(std::strstr(b, "last physics update: finished 7.0 s ago, 600 finished, 0 running now\n"));
    CHECK(std::strstr(b, "oldest first: 90/60 90/60 90/60 90/60 90/60 0/0 0/0 0/0 0/0 0/0 0/0 0/0\n"));
    char small[40];
    CHECK(g.w.describe(g.l, small, sizeof small) == sizeof small - 1 && std::strlen(small) == sizeof small - 1);
    CHECK(g.w.describe(g.l, nullptr, 0) == 0);
}

int main()
{
    frames_stop();
    budget();
    hitch();
    step_stops();
    paused_physics();
    paused_frame();
    loads();
    alt_tab();
    stopped_process();
    text();
    std::printf(g_fail ? "%d check(s) failed\n" : "session freeze: all checks passed\n", g_fail);
    return g_fail != 0;
}
