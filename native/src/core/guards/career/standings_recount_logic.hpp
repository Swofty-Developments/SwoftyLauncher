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

// Whether the rebuild may run now. status(name, age_ms) is the flow state's status, 0 for none. Team HQ takes input as soon
// as it updates and a player can end the season from there, so the rebuild may run from the first frame on. With Team HQ's
// own state not seen updating it waits until the update has settled, and looks only when `due`.
template <class Status> bool team_hq_ready(Status &&status, bool due)
{
    uint64_t age = 0;
    for (const char *name : BUSY)
        if (status(name, age))
            return false;
    if (status("StateTeamHQUpdate", age) != UPDATING)
        return false;
    uint64_t hq = 0;
    return status("StateTeamHQ", hq) == UPDATING || (due && age >= SETTLED_MS);
}

enum class Act { wait, rebuild, extras };

class Recount {
public:
    void rebuilt(const List &list, Rules with)
    {
        if (with == Rules::in)
            owed_ = {};
        else if (with == Rules::out) {
            if (!owed_.at)
                first_update_ = 0;
            owed_ = list;
        }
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

    // When Team HQ first updated with this rebuild owed.
    uint64_t first_update(uint64_t at)
    {
        if (!first_update_)
            first_update_ = at;
        return first_update_;
    }

    void unload()
    {
        done_ = false;
        first_update_ = 0;
    }

private:
    List owed_;
    bool done_ = false;
    uint64_t first_update_ = 0;
};

}
