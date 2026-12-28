// When a human's teammate rivalry is rebuilt
// (native/src/core/career/ops/rival_logic.hpp) on the host.

#include <cstdio>
#include <string>
#include <vector>

#include "core/career/ops/rival_logic.hpp"

using namespace career::ops::rival;

static int failures = 0;
#define CHECK(c)                                                                                                                 \
    do {                                                                                                                         \
        if (!(c)) {                                                                                                              \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                                              \
            ++failures;                                                                                                          \
        }                                                                                                                        \
    } while (0)

static uint32_t key(uint32_t id) { return id << 16 | 1; }
static Seat seat(uint32_t d, uint32_t team) { return {key(d), key(team), true}; }
static Tracker tracker(uint32_t owner, uint32_t rival, bool finished = false)
{
    return {key(owner), {{0x1000, 1, false, key(30)}, {0x2000, kTeammate, finished, key(rival)}}};
}

// Player 1 and driver 2 at team 10, driver 3 at team 20; the rivalry names
// `rival`.
static State listing(uint32_t rival, bool finished = false)
{
    State s;
    s.lists_read = true;
    s.trackers = {tracker(1, rival, finished)};
    s.seats = {seat(1, 10), seat(2, 10), seat(3, 20)};
    s.season_read = true;
    s.weekends = 10;
    s.season_extra = true;
    s.component_ready = true;
    return s;
}

static Act act(const State &s, bool enabled = true, bool proven = true, bool bound = true)
{
    return decide(s, enabled, proven, bound).act;
}

int main()
{
    {
        CHECK(act(listing(2)) == Act::Nothing);
        CHECK(act(listing(2), false) == Act::Nothing);
    }
    {
        Decision d = decide(listing(3), true, true, true);
        CHECK(d.act == Act::Refresh);
        CHECK(d.stale.size() == 1 && d.stale[0].why == Why::OtherTeam && d.stale[0].rival_team == key(20));
        Decision off = decide(listing(3), false, true, true);
        CHECK(off.act == Act::Report && off.stale.size() == 1 && !off.why.empty());
        CHECK(act(listing(3), true, false) == Act::Report);
        CHECK(act(listing(3), true, true, false) == Act::Report);
    }
    {
        Decision d = decide(listing(2, true), true, true, true);
        CHECK(d.act == Act::Refresh && d.stale[0].why == Why::Finished);
    }
    {
        State s = listing(3);
        s.seats[2] = {key(3), kNone, false};
        Decision d = decide(s, true, true, true);
        CHECK(d.act == Act::Refresh && d.stale[0].why == Why::Released);
        // A rival who is no entrant at all is kept by the game, so there is nothing
        // to call it for.
        CHECK(act(listing(99)) == Act::Nothing);
    }
    {
        State s = listing(3);
        s.weekends = 0;
        CHECK(act(s) == Act::Wait);
        s.weekends = 10;
        s.weekend = 10;
        CHECK(act(s) == Act::Wait && act(s, false) == Act::Wait);
        s.weekend = 9;
        CHECK(act(s) == Act::Refresh);
    }
    {
        State s = listing(3);
        s.in_session = true;
        CHECK(act(s) == Act::Wait);
        s = listing(3);
        s.season_read = false;
        CHECK(act(s) == Act::Wait);
        s = listing(3);
        s.season_extra = false;
        CHECK(act(s) == Act::Wait);
        s = listing(3);
        s.component_ready = false;
        CHECK(act(s) == Act::Wait);
        s = listing(3);
        s.lists_read = false;
        CHECK(act(s) == Act::Nothing);
    }
    {
        // Two players: one rival is wrong, then the other player is without a seat.
        State s = listing(2);
        s.trackers.push_back(tracker(3, 2));
        Decision d = decide(s, true, true, true);
        CHECK(d.act == Act::Refresh && d.stale.size() == 1 && d.stale[0].owner == key(3));
        s = listing(3);
        s.trackers.push_back(tracker(4, 1));
        CHECK(act(s) == Act::Wait);
    }
    {
        Ledger ledger;
        std::string week = weekend_key("career", 0, 3);
        CHECK(!ledger.taken(week));
        CHECK(ledger.take(week));
        CHECK(ledger.taken(week) && !ledger.take(week));
        CHECK(!ledger.taken(weekend_key("career", 0, 4)));
        CHECK(!ledger.taken(weekend_key("career", 1, 3)));
        CHECK(!ledger.taken(weekend_key("other", 0, 3)));
    }
    {
        std::vector<Entry> before = {{1, 1, false, key(5)}, {2, 2, false, key(6)}, {3, kTeammate, false, key(3)}};
        std::vector<Entry> after = {{1, 1, false, key(5)}, {4, kTeammate, false, key(2)}};
        auto ended = ended_others(before, after);
        CHECK(ended.size() == 1 && ended[0].at == 2);
        CHECK(ended_others(before, before).empty());
    }
    {
        Label name = [](uint32_t id) { return std::to_string(id); };
        Decision d = decide(listing(3), false, true, true);
        std::string line = stale_line("Team HQ", d.stale[0], name, name, d.why);
        CHECK(line == "teammate rival (Team HQ): 1 of 10 has 3 of 20 listed, and "
                      "he drives for another team; "
                      "left as it is: the refresh is off");
    }
    if (failures)
        return 1;
    std::puts("rival_test: ok");
}
