#pragma once

#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/boxes/era/continue_pick.hpp"

namespace runtime::era {

// Co-op career load. The save names its entrant list by a stat id (preloaded_entrant_list, a byte that
// Game_Read_GameSetup looks up in the entrants system's list slots). Added rows get their stat ids per install, so on
// the other player's PC the slot can be empty: the entrants manager's list (+0xe18) is null, and the garage step
// (Sess_Assign_GarageSlotsByClass, garage_assignment 0 and 3) reads it without a check.
//
// The setup mode's only list is the career's list on any install, since it is found by the mode and not by its number.
// The rest of the save holds stat ids too: with the other install's, the game looks up cars it does not have, or finds
// another season's cars and writes them into the career. So the list is taken only when every entrant's team, car and
// driver is known to mean the same here: it is in that list (a car: with its team), or it is loaded and no added row or
// record of this install took its number, which leaves the game's own rows, numbered alike on every install.
enum class CoopTable { team, vehicle, driver };

struct CoopCar {
    // The kind byte of each ref: only kind 0 names a row of the database.
    uint8_t team_kind = 0, vehicle_kind = 0, driver_kind = 0;
    uint16_t team = NO_TEAM, vehicle = NO_TEAM, driver = NO_TEAM;
};

struct CoopList {
    std::string name;
    bool loaded = false;
    std::vector<CoopCar> cars;
};

// The numbers this install's added rows and records took. known: they could be read; without them a number that is not
// in the list can be anyone's.
struct CoopAdded {
    bool known = false;
    std::set<uint16_t> teams, vehicles, drivers;

    const std::set<uint16_t> &of(CoopTable t) const
    {
        return t == CoopTable::team ? teams : t == CoopTable::vehicle ? vehicles : drivers;
    }
};

using CoopLoaded = std::function<bool(CoopTable, uint16_t)>;

struct CoopPick {
    int64_t index = -1;
    std::string line;
};

inline std::string coop_numbers(const char *what, const std::set<uint16_t> &ids)
{
    std::string out;
    size_t n = 0;
    for (uint16_t id : ids) {
        if (n == 12) {
            out += " and " + std::to_string(ids.size() - n) + " more";
            break;
        }
        out += (n++ ? "," : std::string(what) + " ") + std::to_string(id);
    }
    return out;
}

inline std::string coop_misfit(const CoopList &list, const std::vector<CoopCar> &saved, const CoopAdded &added,
                               const CoopLoaded &loaded)
{
    std::set<uint16_t> teams, drivers;
    std::set<std::pair<uint16_t, uint16_t>> cars;
    for (const CoopCar &c : list.cars) {
        if (!c.team_kind)
            teams.insert(c.team);
        if (!c.driver_kind)
            drivers.insert(c.driver);
        if (!c.team_kind && !c.vehicle_kind)
            cars.insert({c.team, c.vehicle});
    }
    static constexpr const char *NAMES[] = {"team", "car", "driver"};
    std::set<uint16_t> missing[3], unsure[3];
    size_t entrants = 0;
    auto check = [&](CoopTable t, uint8_t kind, uint16_t id, bool listed) {
        if (kind || id == NO_TEAM)
            return;
        ++entrants;
        if (!loaded(t, id))
            missing[size_t(t)].insert(id);
        else if (!listed && (!added.known || added.of(t).count(id)))
            unsure[size_t(t)].insert(id);
    };
    for (const CoopCar &c : saved) {
        check(CoopTable::team, c.team_kind, c.team, teams.count(c.team) != 0);
        check(CoopTable::vehicle, c.vehicle_kind, c.vehicle, !c.team_kind && cars.count({c.team, c.vehicle}) != 0);
        check(CoopTable::driver, c.driver_kind, c.driver, drivers.count(c.driver) != 0);
    }
    if (!entrants)
        return "the career has no entrants to check it with";
    std::string gone, other;
    for (size_t t = 0; t < 3; ++t) {
        if (!missing[t].empty())
            gone += (gone.empty() ? "" : ", ") + coop_numbers(NAMES[t], missing[t]);
        if (!unsure[t].empty())
            other += (other.empty() ? "" : ", ") + coop_numbers(NAMES[t], unsure[t]);
    }
    if (!gone.empty())
        gone = "not loaded here: " + gone;
    if (!other.empty())
        other = "an add-on's number here, so it may be another one: " + other;
    return gone + (gone.empty() || other.empty() ? "" : "; ") + other;
}

// narrowed: a box press left lists out of the setup mode, so the one that is left was not the game's only one.
inline CoopPick coop_list(const std::vector<CoopList> &lists, const std::string &setup_mode, bool narrowed,
                          const std::vector<CoopCar> &saved, const CoopAdded &added, const CoopLoaded &loaded)
{
    CoopPick p;
    int64_t only = -1;
    size_t count = 0;
    for (size_t i = 0; i < lists.size(); ++i)
        if (lists[i].loaded) {
            only = int64_t(i);
            ++count;
        }
    p.line = "the saved entrant list is not on this PC; setup mode " + (setup_mode.empty() ? std::string("?") : setup_mode) +
             " offers ";
    if (count != 1 || narrowed) {
        p.line += std::to_string(count) + " loaded list(s)" + (narrowed ? ", with others left out by a box" : "") +
                  ", so none is certain";
        return p;
    }
    const CoopList &list = lists[size_t(only)];
    p.line += "one list, " + (list.name.empty() ? std::string("?") : list.name) + ", ";
    std::string why = coop_misfit(list, saved, added, loaded);
    if (!why.empty()) {
        p.line += "but the career's numbers don't fit this PC (" + why + ")";
        return p;
    }
    p.index = only;
    p.line += "and every team, car and driver of the career is known here; loading it";
    return p;
}

// The game is about to read the entrant list of a load that left `why`.
inline bool coop_stops(uint64_t list, const std::string &why) { return !list && !why.empty(); }

// The launcher reads the start of this line (packages/core/src/diagnostics/known_problems/career_numbers.rs).
inline std::string coop_stop(const std::string &why)
{
    return "Co-op career load stopped: " + why +
           ". The career was saved with other add-on numbers than this PC uses. F1 25 closes now instead of crashing on it";
}

}
