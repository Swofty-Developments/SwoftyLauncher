#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "platform.hpp"

// A car's race plan: the stints its player chose. The game keeps the plans of its own player's two cars only, so
// another player's plan is given to the car's strategist, URaceSimCarAI, which carries out the plan it holds itself.
namespace f1m::race_plan {

struct Stint {
    uint8_t tyre = 0, type = 0, pace = 0;
    // The lap it starts on, from 1.
    int32_t lap = 0;
    bool operator==(const Stint &) const = default;
};
using Plan = std::vector<Stint>;
inline constexpr size_t MAX_STINTS = 8;

// The player's plans: [handlers + PLANS] + CARS + (car & 1) * CAR_STRIDE, whose first byte is the car (rva 0x222a6e0).
// Its active plan is at +ACTIVE, with the stints at +STINTS; STINT is the size of one (rva 0x23236e0 builds it).
inline constexpr uintptr_t PLANS = 0x48, CARS = 0xa0, CAR_STRIDE = 0x250, ACTIVE = 0x30, STINTS = 0x8, STINT = 0x24,
                           STINT_TYPE = 0x4, STINT_TYRE = 0x5, STINT_LAP = 0xc, STINT_PACE = 0x18;
// The strategist's own copy: an array of {tyre set, laps until it goes on, pace}, the tyres on the car first (rva
// 0x2325370), and the pace of now.
inline constexpr uintptr_t AI_PLAN = 0x108, AI_PACE = 0x9b;
inline constexpr size_t ENTRY = 3;
// RaceSimCar: the laps done, and the tyre set on it.
inline constexpr uintptr_t LAPS_DONE = 0x7e4, TYRE_ON = 0xef9;

struct Entry {
    uint8_t tyre = 0, laps = 0, pace = 0;
    bool operator==(const Entry &) const = default;
};

// The active plan of the player's own car, from the race handlers' `this`.
std::optional<Plan> read(Platform &p, uintptr_t handlers, unsigned car);
std::string dump(const Plan &plan);
std::optional<Plan> parse(std::string_view args, std::string *why);
// What is left of the plan for a car on `tyre` with `done` laps behind it, as the game reads its own player's.
std::vector<Entry> left(const Plan &plan, uint8_t tyre, int32_t done);
// Gives the strategist what is left of the plan. Why not, when it did not.
std::optional<std::string> give(Platform &p, uintptr_t strategist, const std::vector<Entry> &entries);

} // namespace f1m::race_plan
