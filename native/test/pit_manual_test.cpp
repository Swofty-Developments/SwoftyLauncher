// Host-native unit test for the manual pit stop (native/src/core/hooks/pit_manual_logic.hpp): the operations work only
// in a single-player session that can be told apart, for a local player's car, and the sites install together or not at
// all. Built and run by native/test/run_tests.sh pit_manual.

#include "core/hooks/pit_manual_logic.hpp"

#include <cstdio>

namespace pm = swofty_core::hooks::pit_manual;

static int g_fail;

#define CHECK(c)                                                                                                                 \
    do {                                                                                                                         \
        if (!(c)) {                                                                                                              \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                                              \
            g_fail++;                                                                                                            \
        }                                                                                                                        \
    } while (0)

static pm::Session single_player()
{
    pm::Session s;
    s.room = false;
    s.mode = "grand_prix";
    s.session_type = 15;
    s.human_cars = 1u << 3;
    s.local_cars = 1u << 3;
    return s;
}

static void sessions()
{
    CHECK(pm::allowed(single_player(), 3));
    CHECK(!pm::allowed(single_player(), 4));
    CHECK(!pm::allowed(single_player(), pm::CARS));
    CHECK(!pm::allowed(pm::Session{}, 3));

    auto s = single_player();
    s.room = true;
    CHECK(!pm::allowed(s, 3));
    s.room.reset();
    CHECK(!pm::allowed(s, 3));

    for (std::string_view mode : {"split_screen", "driver_career", "my_team", "story", "f1_world"}) {
        s = single_player();
        s.mode = mode;
        CHECK(pm::allowed(s, 3));
    }
    for (std::string_view mode : {"time_trial", "online_career", "online", "unknown", ""}) {
        s = single_player();
        s.mode = mode;
        CHECK(!pm::allowed(s, 3));
    }

    s = single_player();
    s.session_type = pm::TIME_TRIAL;
    CHECK(!pm::allowed(s, 3));
    s.session_type = -1;
    CHECK(!pm::allowed(s, 3));

    s = single_player();
    s.human_cars = 1u << 3 | 1u << 7;
    CHECK(!pm::allowed(s, 3));
    s.local_cars = 1u << 3 | 1u << 7;
    CHECK(pm::allowed(s, 3) && pm::allowed(s, 7));

    s = single_player();
    s.human_cars.reset();
    CHECK(!pm::allowed(s, 3));
    s = single_player();
    s.local_cars.reset();
    CHECK(!pm::allowed(s, 3));
}

static void table()
{
    pm::Table t;
    CHECK(!t.manual(3) && t.release(3) == pm::Release::game);
    CHECK(t.set_manual(3, true, pm::Minigame::skip) && t.manual(3) && !t.manual(4));
    CHECK(t.minigame(3) == pm::Minigame::skip);
    CHECK(t.set_manual(3, false, pm::Minigame::skip) && !t.manual(3) && t.minigame(3) == pm::Minigame::play);
    CHECK(t.set_release(3, pm::Release::no_wait_ignore_traffic));
    CHECK(!t.set_manual(pm::CARS, true, pm::Minigame::play));
    CHECK(!t.set_manual(3, true, pm::Minigame(3)) && !t.set_release(3, pm::Release(3)));
    t.set_manual(3, true, pm::Minigame::press_for_me);
    t.reset_all();
    CHECK(!t.manual(3) && t.minigame(3) == pm::Minigame::play && t.release(3) == pm::Release::game);
}

static void stops()
{
    pm::Table t;
    t.on_status(3, 1);
    CHECK(t.set_manual(3, true, pm::Minigame::play) && t.manual(3));

    for (uint32_t status : {2u, 3u, 4u, 5u, 6u, 7u, 14u}) {
        pm::Table in_stop;
        in_stop.on_status(3, status);
        CHECK(in_stop.set_manual(3, true, pm::Minigame::skip));
        CHECK(in_stop.requested(3) && !in_stop.manual(3) && in_stop.minigame(3) == pm::Minigame::play);
        in_stop.on_status(3, 1);
        CHECK(in_stop.manual(3) && in_stop.minigame(3) == pm::Minigame::skip);
        in_stop.on_status(3, status);
        CHECK(in_stop.set_manual(3, false, pm::Minigame::play));
        CHECK(!in_stop.requested(3) && in_stop.manual(3) && in_stop.minigame(3) == pm::Minigame::skip);
        in_stop.on_status(3, 9);
        CHECK(!in_stop.manual(3));
    }

    t.on_status(3, 4);
    t.reset_all();
    CHECK(t.set_manual(3, true, pm::Minigame::play) && t.manual(3));

    pm::Table taken;
    CHECK(!taken.first_takeover(3));
    taken.on_status(3, 4);
    CHECK(taken.first_takeover(3) && !taken.first_takeover(3) && taken.first_takeover(4) == false);
    taken.on_status(3, 1);
    CHECK(!taken.first_takeover(3));
    taken.on_status(3, 2);
    CHECK(taken.first_takeover(3));

    CHECK(pm::has_wheel(true, 0));
    CHECK(!pm::has_wheel(true, 1) && !pm::has_wheel(false, 0));
}

static void answers()
{
    pm::Table t;
    bool session = true;
    std::optional<bool> has = true;
    auto player = [&] { return has; };
    auto live = [&] { return session; };
    CHECK(!t.answer(3, player, live) && !t.active(3, player, live));
    t.on_status(3, 1);
    t.set_manual(3, true, pm::Minigame::skip);
    CHECK(t.answer(3, player, live) && t.active(3, player, live));
    session = false;
    CHECK(!t.answer(3, player, live) && !t.active(3, player, live));
    session = true;
    has = false;
    CHECK(!t.answer(3, player, live) && !t.active(3, player, live));
    has = std::nullopt;
    CHECK(!t.answer(3, player, live));

    has = true;
    CHECK(t.answer(3, player, live));
    t.on_status(3, 2);
    session = false;
    CHECK(t.answer(3, player, live) && t.active(3, player, live));
    has = std::nullopt;
    CHECK(t.answer(3, player, live));
    has = false;
    CHECK(!t.answer(3, player, live) && !t.active(3, player, live));
    has = true;
    CHECK(t.answer(3, player, live));
    t.on_status(3, 1);
    CHECK(!t.answer(3, player, live));

    t.on_status(3, 2);
    session = true;
    CHECK(!t.answer(3, player, live) && !t.active(3, player, live));
    t.end_stops();
    CHECK(t.requested(3) && t.status(3) == 0 && t.answer(3, player, live));
    t.on_status(3, 4);
    t.reset_all();
    CHECK(!t.requested(3) && !t.answer(3, player, live));
    t.set_manual(3, true, pm::Minigame::play);
    t.on_status(3, 4);
    CHECK(t.answer(3, player, live));
}

static void unseen_ends()
{
    pm::Table t;
    bool session = true;
    std::optional<bool> has = true;
    auto player = [&] { return has; };
    auto live = [&] { return session; };
    t.on_status(3, 1);
    t.set_manual(3, true, pm::Minigame::play);
    CHECK(t.answer(3, player, live));
    t.on_status(3, 4);
    t.set_manual(3, false, pm::Minigame::play);
    CHECK(t.answer(3, player, live));
    // A flashback puts the car on track and nothing reads it.
    CHECK(t.left_unseen(3, 1) && !t.left_unseen(3, 5) && !t.left_unseen(4, 1));
    CHECK(!t.active(3, player, live, 1u) && t.active(3, player, live, 4u) && t.active(3, player, live));
    CHECK(t.status(3) == 4 && t.manual(3));
    t.on_status(3, 1);
    CHECK(!t.left_unseen(3, 1) && !t.manual(3));
    t.on_status(3, 2);
    CHECK(!t.answer(3, player, live));

    t.on_status(3, 1);
    t.set_manual(3, true, pm::Minigame::play);
    t.on_status(3, 4);
    session = false;
    CHECK(!t.answer(3, player, live));
    session = true;
    CHECK(!t.answer(3, player, live) && t.active(3, player, live, 1u));

    CHECK(t.due(3, 1) && !t.due(3, 4) && !t.due(3, 16) && !t.due(pm::CARS, 1));
    t.change_begins();
    t.change_begins();
    CHECK(!t.due(3, 1));
    t.change_ends();
    CHECK(!t.due(3, 1));
    t.change_ends();
    CHECK(t.due(3, 1));
}

static void release_waits()
{
    pm::Table t;
    bool session = true;
    std::optional<bool> has = true;
    auto player = [&] { return has; };
    auto live = [&] { return session; };
    CHECK(!t.drops_wait(3, true, player, live) && !t.drops_wait(3, false, player, live));
    t.set_release(3, pm::Release::no_wait);
    CHECK(t.drops_wait(3, false, player, live) && !t.drops_wait(3, true, player, live));
    t.set_release(3, pm::Release::no_wait_ignore_traffic);
    CHECK(t.drops_wait(3, false, player, live) && t.drops_wait(3, true, player, live));
    has = false;
    CHECK(!t.drops_wait(3, false, player, live) && !t.drops_wait(3, true, player, live));
    has = std::nullopt;
    CHECK(!t.drops_wait(3, false, player, live));
    has = true;
    session = false;
    CHECK(!t.drops_wait(3, true, player, live));
    t.reset_all();
    session = true;
    CHECK(!t.drops_wait(3, false, player, live));
}

static void owners()
{
    pm::Table t;
    pm::Owners o;
    bool on = true;
    auto switched_on = [&](const std::string &) { return on; };
    t.set_manual(3, true, pm::Minigame::play);
    t.set_release(3, pm::Release::no_wait);
    o.manual(3, "a");
    o.release(3, "b");
    CHECK(o.sweep(t, 3, switched_on).empty() && t.requested(3) && t.release(3) == pm::Release::no_wait);
    o.faulted("a");
    CHECK(o.sweep(t, 3, switched_on) == "a" && !t.requested(3) && t.release(3) == pm::Release::no_wait);
    on = false;
    CHECK(o.sweep(t, 3, switched_on) == "b" && t.release(3) == pm::Release::game);
    t.set_manual(3, true, pm::Minigame::play);
    o.manual(3, "");
    CHECK(o.sweep(t, 3, switched_on).empty() && t.requested(3));

    on = true;
    t.on_status(3, 4);
    o.manual(3, "a");
    CHECK(o.sweep(t, 3, switched_on) == "a" && !t.requested(3) && t.manual(3));
    t.on_status(3, 1);
    CHECK(!t.manual(3));
}

static void install()
{
    int prepared = 0, enabled = 0, removed = 0;
    auto resolve = [](size_t i) { return uintptr_t(0x1000 + i * 0x100); };
    auto prepare = [&](size_t) { return ++prepared, true; };
    auto enable = [&](size_t) { return ++enabled, true; };
    auto take = [&](size_t) { removed++; };
    CHECK(pm::install_all(4, resolve, prepare, enable, take) == 4 && prepared == 4 && enabled == 4 && !removed);

    prepared = enabled = 0;
    auto missing = [](size_t i) { return uintptr_t(i == 2 ? 0 : 0x1000); };
    CHECK(pm::install_all(4, missing, prepare, enable, take) == 2 && !prepared && !enabled);
    auto taken = [&](size_t i) { return i != 3; };
    CHECK(pm::install_all(4, resolve, taken, enable, take) == 3 && !enabled && removed == 4);
    removed = 0;
    auto fails = [](size_t i) { return i != 2; };
    CHECK(pm::install_all(4, resolve, prepare, fails, take) == 2 && removed == 4);
}

int main()
{
    sessions();
    table();
    stops();
    answers();
    release_waits();
    unseen_ends();
    owners();
    install();
    if (g_fail)
        return 1;
    std::printf("pit manual: ok\n");
    return 0;
}
