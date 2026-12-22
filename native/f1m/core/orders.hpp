#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "platform.hpp"

// A car's pending orders and what became of them. Each car has a 0x50-byte block at sim + sim::DRIVER_COMMANDS: the
// game's own order methods write a {changed, value} pair there and URaceSimManager's second step (rva 0x22725a0) takes
// every car's block in race order, whichever team the car is of.
namespace f1m::orders {

inline constexpr uintptr_t RETIRE = 0x11, PIT = 0x48, PIT_ON = 0x49, PIT_PARTS = 0x4a, PIT_TYRES = 0x4b, PIT_PENALTY = 0x4c,
                           TYRE = 0x34, FUEL = 0x38, FUEL_KG = 0x3c;
// RaceSimCar's pit run state: 0 none, 1 called in, 2 in the pits.
inline constexpr uintptr_t CAR_PIT_RUN = 0x8a8;
// PitLaneReason: PitStop 0 .. QualifyingSetup 8.
inline constexpr uintptr_t MAX_PIT_REASON = 8;

uintptr_t block(uintptr_t sim, unsigned car);
// Whether the car is of the team this game's player runs.
bool own_car(Platform &p, uintptr_t sim, unsigned car);
// Whether no session runs: the set-up and tyres then go to the weekend's stored set-up instead of the pending block.
bool before_session(Platform &p, uintptr_t sim);

// Why the game would ignore a pit call for the car, when it would.
std::optional<std::string> pit_refusal(Platform &p, uintptr_t sim, unsigned car);
// Takes back the car's pit call or stop as the game's own cancel does (rva 0x2275100), without its write to the player's
// panel, which is kept by seat and so would change the player's own car. Why not, when it did not.
std::optional<std::string> pit_cancel(Platform &p, uintptr_t sim, unsigned car);
// Why the order did not reach the car, read from the block after its handler ran, when it did not. An order the block
// does not show is not judged.
std::optional<std::string> not_taken(Platform &p, uintptr_t sim, unsigned car, std::string_view command, uint8_t value);

// The tyre set the car's stored set-up starts the coming session on, from the race handlers' `this`.
std::optional<uint8_t> start_tyre(Platform &p, uintptr_t handlers, unsigned car);

// Shows on a guest's screen what the host's game did with its orders: the values its own block holds for its own cars,
// which the race screen reads, against the host's. A value just asked for stays until the host's game has it, or for
// PATIENCE of the host's seconds.
class Echo {
public:
    static constexpr unsigned PATIENCE = 4;
    // Takes the host's race.read frame, once per second of the host's. How many values it changed.
    unsigned show(Platform &p, uintptr_t sim, std::string_view frame_json);
    void clear() { asked_.clear(); }

private:
    // Per car and value offset: the seconds the host's game has shown another value.
    std::map<std::pair<unsigned, uintptr_t>, unsigned> asked_;
};

} // namespace f1m::orders
