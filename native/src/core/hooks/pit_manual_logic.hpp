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

// Whether the player has the car: its controller mode was read and is human (0).
inline bool has_wheel(bool read, uint32_t mode) { return read && mode == 0; }

// Whether manual may be switched for a car of this pit status: not in a stop, on track (1) or in the garage (9), or
// before its first status (0).
inline bool between_stops(uint32_t status) { return status == 0 || status == 1 || status == 9; }

// A change of manual made during a stop waits until the stop is over, so one stop is run one way from entry to exit.
class Table {
public:
    bool set_manual(uint32_t car, bool on, Minigame m)
    {
        if (car >= CARS || uint32_t(m) > uint32_t(Minigame::skip))
            return false;
        cars_[car].wanted = uint32_t(on ? m : Minigame::play) << 1 | uint32_t(on);
        if (between_stops(cars_[car].status))
            apply(car);
        return true;
    }

    // True the first time in a stop that this is asked of a car in one.
    bool first_takeover(uint32_t car)
    {
        return car < CARS && !between_stops(cars_[car].status) && !cars_[car].taken.exchange(true);
    }

    void on_status(uint32_t car, uint32_t status)
    {
        if (car >= CARS)
            return;
        cars_[car].status = status;
        if (between_stops(status)) {
            cars_[car].taken = false;
            apply(car);
        }
    }

    bool set_release(uint32_t car, Release r)
    {
        if (car >= CARS || uint32_t(r) > uint32_t(Release::no_wait_ignore_traffic))
            return false;
        cars_[car].release = uint32_t(r);
        return true;
    }

    bool requested(uint32_t car) const { return car < CARS && (cars_[car].wanted.load() & 1u); }

    Minigame requested_minigame(uint32_t car) const
    {
        return car < CARS ? Minigame(cars_[car].wanted.load() >> 1) : Minigame::play;
    }

    bool manual(uint32_t car) const { return car < CARS && (cars_[car].active.load(std::memory_order_relaxed) & 1u); }

    Minigame minigame(uint32_t car) const
    {
        return car < CARS ? Minigame(cars_[car].active.load(std::memory_order_relaxed) >> 1) : Minigame::play;
    }

    Release release(uint32_t car) const
    {
        return car < CARS ? Release(cars_[car].release.load(std::memory_order_relaxed)) : Release::game;
    }

    void reset_all()
    {
        for (auto &c : cars_) {
            c.wanted = 0;
            c.active = 0;
            c.status = 0;
            c.release = 0;
            c.taken = false;
        }
    }

private:
    void apply(uint32_t car) { cars_[car].active = cars_[car].wanted.load(); }

    // wanted and active: bit 0 manual, above it the Minigame.
    struct Car {
        std::atomic<uint32_t> wanted{0};
        std::atomic<uint32_t> active{0};
        std::atomic<uint32_t> status{0};
        std::atomic<bool> taken{false};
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
