#pragma once

#include "core/guards/engine/phys_nonfinite_logic.hpp"

#include <mutex>

// The repair of a car whose velocity is not finite while its position is: before the update's steps both velocities and
// every wheel value that is not finite are set to zero. It stops the value from spreading, not from being made.
namespace runtime::phys_nonfinite::repair {

constexpr uintptr_t WHEEL_SPIN = 0x188, WHEEL_SLIP_ANGLE = 0x3b0, WHEEL_SLIP_RATIO = 0x3b4;
// Lines per launch.
constexpr int LOG_LINES = 128;

enum class Action : uint8_t { none, repair, position_bad };

// `bad` is the chassis's fields (fields()). A car whose values are all finite is never touched, nor one whose position
// is not finite: no velocity of zero brings it back.
inline Action action(uint8_t bad)
{
    if (bad & position)
        return Action::position_bad;
    return bad ? Action::repair : Action::none;
}

inline void zero_velocities(uintptr_t body)
{
    std::memset(reinterpret_cast<void *>(body + BODY_LINEAR), 0, 3 * sizeof(float));
    std::memset(reinterpret_cast<void *>(body + BODY_ANGULAR), 0, 3 * sizeof(float));
}

// Sets the wheel's spin, slip angle and slip ratio to zero where they are not finite; how many it set.
inline int zero_wheel(uintptr_t wheel)
{
    int n = 0;
    for (uintptr_t off : {WHEEL_SPIN, WHEEL_SLIP_ANGLE, WHEEL_SLIP_RATIO}) {
        float v;
        std::memcpy(&v, reinterpret_cast<const void *>(wheel + off), sizeof v);
        if (std::isfinite(v))
            continue;
        std::memset(reinterpret_cast<void *>(wheel + off), 0, sizeof v);
        n++;
    }
    return n;
}

// What each car of the session had done to it, by table slot: a line the first time, and at the session's end the count
// with the first step.
class Tally {
public:
    using Log = void (*)(const std::string &line);

    constexpr explicit Tally(Log log) : log_(log) {}

    void repaired(uint64_t session, int slot, uint64_t step, const std::string &owner, int wheels)
    {
        std::lock_guard<std::mutex> hold(lock_);
        Car *car = of(session, slot);
        if (!car || car->repairs++)
            return;
        car->first_step = step;
        char head[64], tail[160];
        std::snprintf(head, sizeof head, "[phys] repair: step %llu: ", (unsigned long long)step);
        std::snprintf(tail, sizeof tail,
                      ": velocity not finite, position finite; both velocities and %d wheel value(s) set to zero", wheels);
        say(head + owner + tail);
    }

    void position_bad(uint64_t session, int slot, uint64_t step, const std::string &owner)
    {
        std::lock_guard<std::mutex> hold(lock_);
        Car *car = of(session, slot);
        if (!car || car->position_said)
            return;
        car->position_said = true;
        char head[64];
        std::snprintf(head, sizeof head, "[phys] repair: step %llu: ", (unsigned long long)step);
        say(head + owner + ": position not finite, so the car is left as it is");
    }

    void end_session()
    {
        std::lock_guard<std::mutex> hold(lock_);
        flush();
    }

private:
    struct Car {
        uint64_t repairs = 0, first_step = 0;
        bool position_said = false;
    };

    // The slot's record; a new session first closes the one before it.
    Car *of(uint64_t session, int slot)
    {
        if (session != session_) {
            flush();
            session_ = session;
        }
        return slot >= 0 && slot < int(MAX_CARS) ? &cars_[slot] : nullptr;
    }

    void flush()
    {
        for (int slot = 0; slot < int(MAX_CARS); slot++) {
            const Car &c = cars_[slot];
            if (c.repairs) {
                char buf[160];
                std::snprintf(buf, sizeof buf,
                              "[phys] repair: session over: the car in table slot %d was repaired %llu time(s), first at "
                              "step %llu",
                              slot, (unsigned long long)c.repairs, (unsigned long long)c.first_step);
                say(buf);
            }
            cars_[slot] = {};
        }
    }

    void say(const std::string &line)
    {
        if (lines_ >= LOG_LINES)
            return;
        log_(++lines_ == LOG_LINES ? line + " (further repair lines are not logged)" : line);
    }

    Log log_;
    std::mutex lock_;
    Car cars_[MAX_CARS] = {};
    uint64_t session_ = 0;
    int lines_ = 0;
};

}
