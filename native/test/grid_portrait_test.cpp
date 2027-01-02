// Host-native unit test for the grid portrait timeout's decisions (core/guards/session/grid_portrait_logic.hpp): when it
// is due, when it is not, once per load, and the list left after none, one or several ids are taken out. Built and run
// by native/test/run_tests.sh grid_portrait.

#include "core/guards/session/grid_portrait_logic.hpp"

#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace gp = runtime::grid_portraits;
namespace sl = runtime::session_loader;

static int g_fail;

#define CHECK(c)                                                                                                                 \
    do {                                                                                                                         \
        if (!(c)) {                                                                                                              \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                                              \
            g_fail++;                                                                                                            \
        }                                                                                                                        \
    } while (0)

static sl::LoadWait load(std::initializer_list<uint32_t> states)
{
    sl::LoadWait w{};
    w.read = true;
    w.state = 1;
    w.cutscene = w.g24 = w.subtasks = w.g0c = w.g14 = w.g18 = w.assets = 2;
    w.g10c = w.spawn_made = 1;
    w.grid.read = true;
    uint32_t id = 1;
    for (uint32_t state : states) {
        sl::IdState &e = w.grid.id[w.grid.shown];
        e.id = id++;
        e.where = sl::Found;
        e.state = state;
        w.grid.shown = w.grid.got = ++w.grid.total;
        if (!e.ready())
            w.grid.waiting = true;
    }
    return w;
}

static bool run(gp::Watch &s, const sl::LoadWait &w, uint64_t from, uint64_t to, uint64_t &at)
{
    for (uint64_t now = from; now <= to; now += gp::kPollMs) {
        uint64_t waited = 0;
        if (gp::due(s, w, now, waited)) {
            at = now;
            return true;
        }
    }
    return false;
}

static void due_after_the_wait_and_once()
{
    gp::Watch s;
    uint64_t at = 0;
    sl::LoadWait w = load({2, 1, 2});
    CHECK(run(s, w, 1000, 100000, at));
    CHECK(at == 1000 + gp::kWaitMs);
    CHECK(!run(s, w, at, at + 100000, at));
    gp::follow(s, 1, 2);
    CHECK(run(s, w, 200000, 300000, at));
}

static void not_due()
{
    uint64_t at = 0;
    gp::Watch s;
    CHECK(!run(s, load({2, 2}), 1000, 100000, at));
    CHECK(!run(s, load({}), 1000, 100000, at));
    auto breaks = [&](auto change) {
        gp::Watch fresh;
        sl::LoadWait w = load({2, 1});
        change(w);
        CHECK(!run(fresh, w, 1000, 100000, at));
    };
    breaks([](sl::LoadWait &w) { w.read = false; });
    breaks([](sl::LoadWait &w) { w.state = 7; });
    breaks([](sl::LoadWait &w) { w.cutscene = 1; });
    breaks([](sl::LoadWait &w) { w.g24 = 0; });
    breaks([](sl::LoadWait &w) { w.subtasks = 1; });
    breaks([](sl::LoadWait &w) { w.spawn_made = 0; });
    breaks([](sl::LoadWait &w) { w.assets = 1; });
    breaks([](sl::LoadWait &w) { w.g10c = 0; });
    breaks([](sl::LoadWait &w) { w.g110 = 1; });
    breaks([](sl::LoadWait &w) { w.g114 = 1; });
    breaks([](sl::LoadWait &w) { w.thumbs_done = 1; });
    breaks([](sl::LoadWait &w) { w.grid.unknown = 1; });
    breaks([](sl::LoadWait &w) { w.grid.total = 70; });
}

static void the_clock_restarts()
{
    gp::Watch s;
    uint64_t at = 0;
    CHECK(!run(s, load({1, 1}), 1000, 21000, at));
    CHECK(run(s, load({2, 1}), 21500, 100000, at));
    CHECK(at == 21500 + gp::kWaitMs);

    gp::Watch t;
    sl::LoadWait other = load({2, 1});
    other.assets = 1;
    CHECK(!run(t, load({2, 1}), 1000, 21000, at));
    CHECK(!run(t, other, 21500, 22000, at));
    CHECK(run(t, load({2, 1}), 22500, 100000, at));
    CHECK(at == 22500 + gp::kWaitMs);

    gp::Watch u;
    CHECK(!run(u, load({2, 1}), 1000, 21000, at));
    CHECK(run(u, load({2, 1}), 60000, 200000, at));
    CHECK(at == 60000 + gp::kWaitMs);
}

static void the_list_left()
{
    sl::LoadWait w = load({2, 1, 2, 0});
    uint32_t keep[sl::kShownIds];
    bool drop[sl::kShownIds] = {};
    CHECK(gp::compact(w.grid, drop, keep) == 4 && keep[0] == 1 && keep[3] == 4);
    drop[1] = true;
    CHECK(gp::compact(w.grid, drop, keep) == 3 && keep[0] == 1 && keep[1] == 3 && keep[2] == 4);
    drop[3] = true;
    CHECK(gp::compact(w.grid, drop, keep) == 2 && keep[0] == 1 && keep[1] == 3);
    drop[0] = drop[2] = true;
    CHECK(gp::compact(w.grid, drop, keep) == 0);
}

static void the_released_driver()
{
    uint8_t memory[0x400] = {};
    auto read = [&](uint64_t at, void *out, size_t n) {
        if (at < 0x1000 || at - 0x1000 + n > sizeof memory)
            return false;
        std::memcpy(out, memory + (at - 0x1000), n);
        return true;
    };
    auto put = [&](uint64_t at, auto v) { std::memcpy(memory + (at - 0x1000), &v, sizeof v); };
    const uint64_t loader = 0x1000, entrants = 0x1200;
    put(loader + gp::kEntrantsBegin, entrants);
    put(loader + gp::kEntrantsEnd, entrants + 2 * gp::kEntrantStride);
    put(entrants + gp::kEntrantDriver, uint32_t(0x00010000));
    put(entrants + gp::kEntrantStride + gp::kEntrantDriver, uint32_t(0x00d30000));
    CHECK(gp::sole_entrant(read, loader, 1, 2) == 0x00d30000u);
    CHECK(gp::sole_entrant(read, loader, 0, 2) == 0x00010000u);
    CHECK(!gp::sole_entrant(read, loader, 2, 2));
    CHECK(!gp::sole_entrant(read, loader, 0, 1));
    CHECK(!gp::sole_entrant(read, 0, 0, 2));

    CHECK(gp::never_rendered(0) && gp::never_rendered(3) && gp::never_rendered(6));
    CHECK(!gp::never_rendered(7) && !gp::never_rendered(8) && !gp::never_rendered(10) && !gp::never_rendered(0xff));
}

int main()
{
    due_after_the_wait_and_once();
    not_due();
    the_clock_restarts();
    the_list_left();
    the_released_driver();
    if (g_fail)
        std::printf("grid portraits: %d failure(s)\n", g_fail);
    else
        std::printf("grid portraits: ok\n");
    return g_fail ? 1 : 0;
}
