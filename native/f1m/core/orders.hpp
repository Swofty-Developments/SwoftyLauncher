#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "platform.hpp"
#include "race.hpp"

// A car's pending orders and what became of them. Each car has a 0x50-byte block at sim + sim::DRIVER_COMMANDS: the
// game's own order methods write a {changed, value} pair there and URaceSimManager's second step (rva 0x22725a0) takes
// every car's block in race order, whichever team the car is of.
namespace f1m::orders {

inline constexpr uintptr_t RETIRE = 0x11, PIT = 0x48, PIT_ON = 0x49, PIT_PARTS = 0x4a, PIT_TYRES = 0x4b, PIT_PENALTY = 0x4c,
                           TYRE = 0x34, FUEL = 0x38, FUEL_KG = 0x3c;
// RaceSimCar's pit run state: 0 none, 1 called in, 2 in the pits.
inline constexpr uintptr_t CAR_PIT_RUN = 0x8a8;
// The release from the garage in the block: its changed flag and value.
inline constexpr uintptr_t RELEASE = 0x46, RELEASED = 0x47;
// Delegation in the block: its changed flag and value.
inline constexpr uintptr_t DELEGATION = 0x43, DELEGATED = 0x44;
// The session's strategists, one per car: [[sim + STRATEGY] + STRATEGISTS][car], URaceSimCarAI. Its RaceSimCar, and who
// decides for the car: 0 its player, 1 or 2 the game.
inline constexpr uintptr_t STRATEGY = 0xa0d438, STRATEGISTS = 0x130, AI_CAR = 0x28, AI_DECIDES = 0x9a;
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
// Lets another player's car out of its garage. The game's own release also turns off the run plan of its player's car in
// the same seat (rva 0x22baa70), so only the car's block is written.
std::optional<std::string> pit_release(Platform &p, uintptr_t sim, unsigned car);
// Why the order did not reach the car, read from the block after its handler ran, when it did not. An order the block
// does not show is not judged.
std::optional<std::string> not_taken(Platform &p, uintptr_t sim, unsigned car, std::string_view command, uint8_t value);

// Keeps the game's AI off the cars of a player in the room and gives it those of a player who is gone, in the session
// that runs: the controller the core answers counts only when the game sets a session's cars up, before the room can
// say whose they are in a weekend's first one, and not for a player who drops out or comes back during it.
class Drivers {
public:
    // Seconds the game gets to take a change before `trouble` names the car.
    static constexpr unsigned PATIENCE = 3;
    // A new session's cars: nobody has handed over a car yet.
    void session() { delegated_.clear(), asked_.clear(); }
    // What the car's own player last chose for it.
    void delegate(unsigned car, bool on) { delegated_[car] = on; }
    // Asks the game for every car whose decisions are not with whom the map says. How many it asked for.
    unsigned keep(Platform &p, uintptr_t sim, const std::map<uint8_t, Controller> &who);
    // Once a second of the session: the cars that still did not change after PATIENCE, each named once.
    std::string trouble();

private:
    std::map<unsigned, bool> delegated_;
    // Per car the game has not changed yet: the seconds since it was asked.
    std::map<unsigned, unsigned> asked_;
};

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
