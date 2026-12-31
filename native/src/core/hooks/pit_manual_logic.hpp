#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>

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

// A change of manual made during a stop waits until the stop is over, and the answer a car's reads get is held from
// the start of its stop until it is back on track or in the garage, so one stop is run one way from entry to exit.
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

    // Whether a read for the car gets the manual answer. player() says whether the player has the car (empty when
    // unread), live() whether the session lets the setting act. Both are judged anew between stops; in a stop the
    // last answer stands, except that a car read as the AI's gets the game's own.
    template <class Player, class Live> bool answer(uint32_t car, Player &&player, Live &&live)
    {
        if (!manual(car))
            return false;
        std::optional<bool> has = player();
        uint32_t held = cars_[car].held;
        if (!held || between_stops(cars_[car].status))
            cars_[car].held = held = live() && has.value_or(false) ? HELD_MANUAL : HELD_GAME;
        return held == HELD_MANUAL && has.value_or(true);
    }

    // What answer() would say, without holding or applying anything. seen is the status the game has now, when the
    // caller read one: a stop that ended without a change the core saw is judged as over.
    template <class Player, class Live>
    bool active(uint32_t car, Player &&player, Live &&live, std::optional<uint32_t> seen = {}) const
    {
        if (car >= CARS)
            return false;
        bool over = seen && left_unseen(car, *seen);
        if (!(over ? requested(car) : manual(car)))
            return false;
        std::optional<bool> has = player();
        uint32_t held = cars_[car].held;
        if (over || !held || between_stops(cars_[car].status))
            return live() && has.value_or(false);
        return held == HELD_MANUAL && has.value_or(true);
    }

    // Whether the core still has the car in a stop that the game, at now, does not: a flashback left it.
    bool left_unseen(uint32_t car, uint32_t now) const
    {
        return car < CARS && !between_stops(cars_[car].status) && between_stops(now);
    }

    // Around the game's status function, which may call itself: until it returns, its own reads belong to the status
    // it came from, and no other change is applied.
    void change_begins() { changing_++; }
    void change_ends() { changing_--; }

    // Whether a status read outside that function should be applied.
    bool due(uint32_t car, uint32_t now) const { return car < CARS && !changing_ && now <= 15 && now != status(car); }

    // Whether the box release drops a wait: the passing traffic one (traffic) or the start prompt one. Only for a car
    // the player has.
    template <class Player, class Live> bool drops_wait(uint32_t car, bool traffic, Player &&player, Live &&live) const
    {
        Release r = release(car);
        if (traffic ? r != Release::no_wait_ignore_traffic : r == Release::game)
            return false;
        return player().value_or(false) && live();
    }

    uint32_t status(uint32_t car) const { return car < CARS ? cars_[car].status.load() : 0; }

    // Every stop is over; what was asked for stays.
    void end_stops()
    {
        for (uint32_t car = 0; car < CARS; car++) {
            on_status(car, 0);
            cars_[car].held = 0;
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
            c.held = 0;
            c.taken = false;
        }
    }

private:
    static constexpr uint32_t HELD_GAME = 1, HELD_MANUAL = 2;

    void apply(uint32_t car)
    {
        cars_[car].active = cars_[car].wanted.load();
        cars_[car].held = 0;
    }

    // wanted and active: bit 0 manual, above it the Minigame.
    struct Car {
        std::atomic<uint32_t> wanted{0};
        std::atomic<uint32_t> active{0};
        std::atomic<uint32_t> status{0};
        std::atomic<bool> taken{false};
        std::atomic<uint32_t> release{0};
        std::atomic<uint32_t> held{0};
    };
    Car cars_[CARS];
    std::atomic<int> changing_{0};
};

// Which add-on asked for each car's settings, so that those of one that is switched off or has faulted can be dropped.
// An empty name is never dropped.
class Owners {
public:
    void manual(uint32_t car, std::string addon) { set(manual_, car, std::move(addon)); }
    void release(uint32_t car, std::string addon) { set(release_, car, std::move(addon)); }

    void faulted(const std::string &addon)
    {
        std::lock_guard<std::mutex> g(lock_);
        faulted_.insert(addon);
    }

    // Turns off what such an add-on left on for the car; on(addon) says whether it is switched on. Returns its name.
    template <class On> std::string sweep(Table &t, uint32_t car, On &&on)
    {
        if (car >= CARS)
            return {};
        std::lock_guard<std::mutex> g(lock_);
        std::string dropped;
        auto gone = [&](const std::string &a) { return !a.empty() && (faulted_.count(a) || !on(a)); };
        if (gone(manual_[car])) {
            t.set_manual(car, false, Minigame::play);
            dropped = std::exchange(manual_[car], {});
        }
        if (gone(release_[car])) {
            t.set_release(car, Release::game);
            dropped = std::exchange(release_[car], {});
        }
        return dropped;
    }

private:
    void set(std::string (&names)[CARS], uint32_t car, std::string addon)
    {
        if (car >= CARS)
            return;
        std::lock_guard<std::mutex> g(lock_);
        names[car] = std::move(addon);
    }

    std::mutex lock_;
    std::set<std::string> faulted_;
    std::string manual_[CARS], release_[CARS];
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
