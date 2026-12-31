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

static void install()
{
    int installed = 0, removed = 0;
    auto resolve = [](size_t i) { return uintptr_t(0x1000 + i * 0x100); };
    auto free_bytes = [](uintptr_t) { return false; };
    auto put = [&](size_t) { return ++installed, true; };
    auto take = [&](size_t) { removed++; };
    CHECK(pm::install_all(4, resolve, free_bytes, put, take) == 4 && installed == 4 && !removed);

    installed = 0;
    auto missing = [](size_t i) { return uintptr_t(i == 2 ? 0 : 0x1000); };
    CHECK(pm::install_all(4, missing, free_bytes, put, take) == 2 && !installed);
    auto taken = [](uintptr_t a) { return a == 0x1300; };
    CHECK(pm::install_all(4, resolve, taken, put, take) == 3 && !installed);
    auto fails = [&](size_t i) { return i != 2 && (++installed, true); };
    CHECK(pm::install_all(4, resolve, free_bytes, fails, take) == 2 && installed == 2 && removed == 2);
}

int main()
{
    sessions();
    table();
    install();
    if (g_fail)
        return 1;
    std::printf("pit manual: ok\n");
    return 0;
}
