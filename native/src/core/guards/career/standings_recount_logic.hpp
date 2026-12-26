#pragma once

#include <cstdint>

// A career's standings the game built before the season's points were in, and the one rebuild they get for it, without
// the game: standings_drop.cpp reports each rebuild and asks take() from the flow frame. The game keeps the results and
// not the totals, so a rebuild with the points in is right. One rebuild per loaded career: whatever the game or an add-on
// does in answer to it, it never brings another.

namespace runtime::standings_recount {

// What a rebuild counted with: the career season's rules, none of them, or whatever a session load holds.
enum class Rules { in, out, unchanged };

// The list the game rebuilds (the championship's, at Championship::list_vtable) and whether it was handed points of its
// own, which a second rebuild would lose.
struct List {
    uint64_t at = 0, vtable = 0;
    bool extras = false;
};

constexpr uint64_t SETTLED_MS = 750;
constexpr uint32_t UPDATING = 2;

inline constexpr const char *BUSY[] = {"StateTeamHQTimeAdvance", "StateTeamHQToSession", "StateTeamHQEndOfSeason",
                                       "StateTeamHQSeasonBreak", "StateLoadSession",     "StateSession",
                                       "StateUnloadSession"};

// Whether the game sits in Team HQ with nothing under way. status(name, age_ms) is the flow state's status, 0 for none.
template <class Status> bool settled_in_team_hq(Status &&status)
{
    uint64_t age = 0;
    for (const char *name : BUSY)
        if (status(name, age))
            return false;
    age = 0;
    return status("StateTeamHQUpdate", age) == UPDATING && age >= SETTLED_MS;
}

enum class Act { wait, rebuild, extras };

class Recount {
public:
    void rebuilt(const List &list, Rules with)
    {
        if (with == Rules::in)
            owed_ = {};
        else if (with == Rules::out)
            owed_ = list;
    }

    bool owed() const { return owed_.at && !done_; }

    // `current` is the loaded career's own list, `points_in` whether its season's points are in the setup mode now.
    Act take(const List &current, bool points_in)
    {
        if (!owed() || !points_in || current.at != owed_.at || current.vtable != owed_.vtable)
            return Act::wait;
        const bool extras = owed_.extras;
        owed_ = {};
        done_ = true;
        return extras ? Act::extras : Act::rebuild;
    }

    void unload() { done_ = false; }

private:
    List owed_;
    bool done_ = false;
};

}
