---
title: My Team economy
description: The loaded career's player team's cash, resource points, facilities, renown and sponsor loyalty from swofty/my_team.hpp, read from the game and written the game's way.
---

# My Team economy

`swofty/my_team.hpp` reads and changes the economy of the loaded career's player team: the bank balance, the resource points wallet, the facility upgrades, renown and the primary sponsor's loyalty. Writes go through the game's own paths, so Team HQ, the bank history and the save follow them: cash is a My Team reward bank transaction, resource points go through the game's wallet adjust, renown and loyalty are the game's award messages, and a facility level is built by completing its upgrade nodes the way a finished build does. A reward addon pays out for a pole, a challenge addon starts a team with no money, and an editor sets the facilities to a level.

```cpp [native/src/rewards.cpp]
#include <swofty/events.hpp>
#include <swofty/my_team.hpp>

namespace my_team = swofty::career::my_team;

// career.hub runs on the flow thread: a = 1 when the Team HQ is entered
static void on_hub(const SwoftyEvent *ev, void *)
{
    if (!ev->a)
        return;
    std::optional<int64_t> cash = my_team::cash();
    std::optional<my_team::Renown> renown = my_team::renown();
    swofty::log("[rewards] cash %lld, renown %.0f (level %d)", (long long)cash.value_or(-1),
                renown ? renown->points : -1.0, renown ? renown->level : -1);
    if (cash && *cash < 1000000) {
        my_team::add_cash(2000000);
        my_team::add_resource_points(500);
        my_team::add_renown(250);
    }
    my_team::set_facility_level("engineering", 2);
}

SWOFTY_ON_LOAD
{
    swofty::events::subscribe(SWOFTY_EVENT_CAREER_HUB, on_hub);
}
```

```cpp
namespace swofty::career::my_team {

std::optional<int64_t> cash();                        // the bank balance Team HQ shows
bool add_cash(int64_t amount);                        // non-zero, 32-bit; balance clamped to 0..INT32_MAX
std::optional<int64_t> resource_points();             // the team's RP wallet (the driver's in Driver Career)
bool add_resource_points(int64_t amount);             // clamped to 0..999999; false on an unlimited wallet
std::optional<std::string> facilities();              // JSON, below
int set_facility(std::string_view request);           // JSON, below; a SWOFTY_ASSET_* code or SWOFTY_REFUSED
int set_facility_level(std::string_view facility, int level);       // "engineering" | "personnel" | "corporate", 1..4
int complete_facility_builds(std::string_view facility = {});       // finish the builds in progress
std::optional<Renown> renown();                       // {double points, int32_t level}
bool add_renown(double delta);                        // clamped to 0..100000
bool add_sponsor_loyalty(int32_t amount, LoyaltyReason reason = LoyaltyReason::race_weekend_primary);
std::optional<std::string> snapshot();                // everything above as one JSON object

}
```

Call them on the game's flow thread: an events callback or `on_frame`. From another thread, with no career loaded, or when the game did not apply a write as asked, a read is empty and a write false. Cash, facilities, renown and sponsors are My Team only. Resource points work in both modes: My Team keeps one wallet per team, Driver Career one per driver. The player team is the career's one human entrant, so an adopted existing team works the same as a created one.

## Facilities

```json
{"team": 51, "team_kind": 1,
 "facilities": [{"facility": "engineering", "level": 1, "highest_phase_seen": 1, "workforce_cap": 12,
                 "nodes_total": 18, "nodes_built": 3, "nodes_available": 2,
                 "building": [{"node": 4021, "name": "...", "days": 14, "days_left": 6}],
                 "nodes": [{"node": 4020, "name": "...", "status": "built", "phase": 1, "cost": 500000, "days": 14}]}],
 "teams": [{"team": 51, "team_kind": 1, "player": true, "levels": {"engineering": 1, "personnel": 1, "corporate": 0}}]}
```

A facility's `level` is the highest phase among its built upgrades. `highest_phase_seen` is the Phase Team HQ shows. The game moves it on as built upgrades raise the workforce, so it can be past `level`: a level 2 request on a new team's Engineering built 50 upgrades, and Team HQ then showed Phase 3. `status` is `locked`, `available`, `building` or `built`. `teams` has every team's levels, the AI teams' included.

```cpp
my_team::set_facility(R"({"facility": "personnel", "level": 3})");   // build every personnel upgrade up to level 3
my_team::set_facility(R"({"complete": true})");                      // finish every build in progress
my_team::set_facility(R"({"facility": "engineering", "complete": true, "node": 4021})");   // one node
```

A level request builds the facility's unlocked upgrades up to that phase, pass after pass as each build unlocks the next. It never takes a facility down.

## Snapshot

```json
{"mode": "my_team", "team": 51, "team_kind": 1, "driver": 197,
 "cash": {"balance": 5000000, "accounts": [{"category": 1, "balance": 5000000, "minimum": 0}],
          "history": [{"type": "initial_cash", "amount": 5000000, "day": 0}]},
 "resource_points": {"points": 1150, "per": "team", "unlimited": false},
 "renown": {"points": 0, "level": 1, "tiers": [0, 1000, 2500]},
 "facilities": {"engineering": 1, "personnel": 1, "corporate": 1},
 "sponsors": {"primary": 12, "list": [{"sponsor": 12, "name": "...", "active": true, "slot": 0, "loyalty": 0,
                                       "level": 0, "max_loyalty": 4000}]},
 "cost_cap": {"season": 0, "seasons": [{"season": 0, "expenses": 0, "cost_cap": 140000000, "modifier": 1}]}}
```

`history` is the last 20 cash transactions. `facilities` has each facility's `level`. A part the mode does not have is `null`.

## Testing

`swofty test shell` reads and writes them through the test agent: `read my_team.snapshot` (or `cash`, `resource_points`, `renown`, `facilities`), and `{"cmd": "set", "args": {"path": "my_team.add_cash", "value": 1000000}}` (`add_resource_points`, `add_renown`, or `set_facility` with the request as its value: `set my_team.set_facility {"facility":"engineering","level":2}`). A set answers with the snapshot after it.

## C table

`SwoftyMyTeam` from the core export `SwoftyCoreMyTeam` (standard library 1.11, experimental): `cash`, `add_cash`, `resource_points`, `add_resource_points`, `facilities`, `set_facility`, `renown`, `add_renown`, `add_sponsor_loyalty` and `snapshot`. `swofty_api.h` describes each call.
