#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

// The manual pit stop and box release of one car (pit_manual.cpp). The game decides a manual stop with bit 34
// (manual_pit_stops) of its content-set feature mask, which every car shares. The core answers that bit as set at the
// reads made for an enabled car, and leaves the game's answer everywhere else. It works in single-player sessions: in a
// room, an online or LAN session, Time Trial, or a session it cannot identify, every read gets the game's answer.

namespace swofty_core::hooks::pit_manual {

inline constexpr uint32_t CARS = 27;
inline constexpr uint64_t MANUAL_PIT_STOPS = 1ull << 34;
inline constexpr int32_t TIME_TRIAL = 18;

enum class Minigame : uint32_t { play = 0, press_for_me = 1, skip = 2 };
enum class Release : uint32_t { game = 0, no_wait = 1, no_wait_ignore_traffic = 2 };

// What is known of the running session. An empty value is one that could not be read.
struct Session {
    std::optional<bool> room;
    std::string_view mode;
    int32_t session_type = -1;
    std::optional<uint32_t> human_cars;
    std::optional<uint32_t> local_cars;
};

// Why the operations have no effect in this session, or "" when they may.
inline const char *refusal(const Session &s)
{
    if (!s.room)
        return "whether this game is in a room is unknown";
    if (*s.room)
        return "this game is in a room";
    if (s.mode == "time_trial" || s.session_type == TIME_TRIAL)
        return "Time Trial";
    bool local = false;
    for (std::string_view m : {"grand_prix", "split_screen", "driver_career", "my_team", "story", "f1_world"})
        local = local || s.mode == m;
    if (!local)
        return "an online or unrecognised game mode";
    if (s.session_type < 0)
        return "the session type is unknown";
    if (!s.human_cars || !s.local_cars)
        return "the cars' drivers cannot be read";
    if (*s.human_cars & ~*s.local_cars)
        return "a car is driven over the network";
    return "";
}

// Whether car is one a player on this machine drives, in a session the operations work in.
inline bool allowed(const Session &s, uint32_t car) { return car < CARS && !*refusal(s) && (*s.local_cars >> car & 1u); }

class Table {
public:
    bool set_manual(uint32_t car, bool on, Minigame m)
    {
        if (car >= CARS || uint32_t(m) > uint32_t(Minigame::skip))
            return false;
        cars_[car].minigame = uint32_t(on ? m : Minigame::play);
        cars_[car].manual = on;
        return true;
    }

    bool set_release(uint32_t car, Release r)
    {
        if (car >= CARS || uint32_t(r) > uint32_t(Release::no_wait_ignore_traffic))
            return false;
        cars_[car].release = uint32_t(r);
        return true;
    }

    bool manual(uint32_t car) const { return car < CARS && cars_[car].manual.load(std::memory_order_relaxed); }

    Minigame minigame(uint32_t car) const
    {
        return car < CARS ? Minigame(cars_[car].minigame.load(std::memory_order_relaxed)) : Minigame::play;
    }

    Release release(uint32_t car) const
    {
        return car < CARS ? Release(cars_[car].release.load(std::memory_order_relaxed)) : Release::game;
    }

    void reset_all()
    {
        for (auto &c : cars_) {
            c.manual = false;
            c.minigame = 0;
            c.release = 0;
        }
    }

private:
    struct Car {
        std::atomic<bool> manual{false};
        std::atomic<uint32_t> minigame{0};
        std::atomic<uint32_t> release{0};
    };
    Car cars_[CARS];
};

// The sites go in together or not at all. resolve(i) is site i's address; prepare(i) makes its hook, switched off, and
// refuses one whose bytes another core patch holds; enable(i) switches it on. remove(i) takes a prepared hook out
// again. Returns the number of sites, or the index of the first that failed.
template <class Resolve, class Prepare, class Enable, class Remove>
size_t install_all(size_t n, Resolve resolve, Prepare prepare, Enable enable, Remove remove)
{
    for (size_t i = 0; i < n; i++)
        if (!resolve(i))
            return i;
    for (size_t i = 0; i < n; i++)
        if (!prepare(i)) {
            for (size_t j = 0; j <= i; j++)
                remove(j);
            return i;
        }
    for (size_t i = 0; i < n; i++)
        if (!enable(i)) {
            for (size_t j = 0; j < n; j++)
                remove(j);
            return i;
        }
    return n;
}

}
