#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "core/boxes/era/continue_pick.hpp"

namespace runtime::era {

// Replay load. A replay saved on a box's session names swofty_f1, which holds one entrant list per box, and the game
// sets the entrants manager's list (+0xe18) only when a setup mode offers exactly one, so StateLoadSession reads
// [0+0x48]. The game's Theatre load restores the replay's session entrants, and the core picks the list that holds
// every one of their teams: the most of their drivers, then a race list over a Time Trial list, then setup order.
// With no such list, or a list the game did choose that holds none of the replay's teams (another season addon on),
// the load is stopped like a Continue's. The list the core set is taken back when the replay's session unloads.
struct ReplayList {
    std::string name;
    std::vector<uint16_t> teams, drivers;
    bool time_trial = false;
};

struct ReplayPick {
    int64_t index = -1;
    std::string line;
};

inline size_t shared_ids(const std::vector<uint16_t> &want, const std::vector<uint16_t> &have)
{
    std::vector<uint16_t> h = distinct_teams(have);
    size_t n = 0;
    for (uint16_t id : distinct_teams(want))
        n += std::binary_search(h.begin(), h.end(), id) ? 1 : 0;
    return n;
}

inline ReplayPick replay_list(const std::vector<ReplayList> &lists, const std::vector<uint16_t> &teams,
                              const std::vector<uint16_t> &drivers, const std::string &setup_mode)
{
    ReplayPick p;
    const size_t want = distinct_teams(teams).size();
    std::string mode = setup_mode.empty() ? std::string("?") : setup_mode;
    size_t best = 0;
    std::vector<size_t> ties;
    for (size_t i = 0; want && i < lists.size(); ++i) {
        if (shared_ids(teams, lists[i].teams) != want)
            continue;
        const size_t score = shared_ids(drivers, lists[i].drivers) * 2 + (lists[i].time_trial ? 0 : 1);
        if (ties.empty() || score > best) {
            best = score;
            ties.assign(1, i);
        } else if (score == best) {
            ties.push_back(i);
        }
    }
    if (ties.empty()) {
        p.line = "no entrant list of setup mode " + mode + " (" + std::to_string(lists.size()) +
                 " offered) holds the replay's teams (" + team_text(distinct_teams(teams)) + ")";
        return p;
    }
    const ReplayList &l = lists[ties[0]];
    p.index = int64_t(ties[0]);
    p.line = "setup mode " + mode + " left the list empty; loading " + l.name + ", which holds all " + std::to_string(want) +
             " teams and " + std::to_string(shared_ids(drivers, l.drivers)) + " of " +
             std::to_string(distinct_teams(drivers).size()) + " drivers of the replay";
    for (size_t i = 1; i < ties.size(); ++i)
        p.line += (i == 1 ? "; matching as well: " : ", ") + lists[ties[i]].name;
    return p;
}

inline bool replay_list_foreign(const std::vector<uint16_t> &list_teams, const std::vector<uint16_t> &teams)
{
    return !distinct_teams(list_teams).empty() && !distinct_teams(teams).empty() && !shared_ids(teams, list_teams);
}

inline std::string replay_stop(const std::string &why)
{
    return "Replay load stopped: " + why +
           ". F1 25 closes now instead of crashing on it; turn on the addons the replay was recorded with and open it "
           "again";
}

// pending is set by the game's full replay load (a job thread) and consumed by the next StateLoadSession.
struct ReplayHold {
    std::atomic<bool> pending{false};
    uintptr_t setup = 0, list = 0;

    void game_loaded(bool full, int result) { pending = full && !result; }
    bool take() { return pending.exchange(false); }
    void filled(uintptr_t at, uintptr_t with) { setup = at, list = with; }

    bool release(uintptr_t setup_now, uintptr_t selected_now)
    {
        const bool ours = list && setup == setup_now && list == selected_now;
        setup = list = 0;
        return ours;
    }
};

}
