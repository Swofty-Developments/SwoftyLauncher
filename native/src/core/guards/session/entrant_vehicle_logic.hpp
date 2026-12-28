#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace runtime::entrant_vehicle {

constexpr uint64_t CURSOR_ROW = 0x100;
constexpr uintptr_t EMPTY_FROM_SITE = 0xc;
constexpr size_t TEXT_CHARS = 0x100;
constexpr size_t LOG_LIMIT = 64;

enum class Row { present, missing, unknown };

constexpr uint32_t EMPTY_REF = 0x3fff0000;
// The two safety cars of the game's own database, the values its tracks name.
constexpr const char *STOCK_SAFETY_CARS[] = {"safety_car_mercedes", "safety_car_aml"};

// What a vehicle lookup gets: the game's own code, a stock vehicle's name in place of the missing one, or the empty ref.
enum class Answer { game, stock, none };

struct Miss {
    std::string list, entrant, vehicle;

    std::string key() const { return list + "." + entrant + "=" + vehicle; }
};

template <class Mem> bool missing(Mem &mem, uint64_t cursor, uint64_t name, Miss &out)
{
    std::string vehicle;
    if (!name || !mem.text(name, vehicle) || vehicle.empty() || mem.vehicle_row(vehicle) != Row::missing)
        return false;
    out.vehicle = vehicle;
    if (!cursor || !mem.text(cursor, out.list) || out.list.empty())
        out.list = "(unreadable)";
    if (!cursor || !mem.text(cursor + CURSOR_ROW, out.entrant) || out.entrant.empty())
        out.entrant = "(unreadable)";
    return true;
}

template <class Mem> Answer answer(Mem &mem, uint64_t name, bool safety_car, std::string &vehicle, const char *&stock)
{
    if (!name || !mem.text(name, vehicle) || vehicle.empty() || mem.vehicle_row(vehicle) != Row::missing)
        return Answer::game;
    if (safety_car)
        for (const char *car : STOCK_SAFETY_CARS)
            if (mem.vehicle_row(car) == Row::present) {
                stock = car;
                return Answer::stock;
            }
    return Answer::none;
}

}
