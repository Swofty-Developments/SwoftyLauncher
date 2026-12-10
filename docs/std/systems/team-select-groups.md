---
title: Team select groups
description: Several teams of a box shown as one tile on the Grand Prix and Time Trial team select, the special liveries button stepping through them, as team.select_group records. Experimental.
---

# Team select groups

Show several teams of a box as one tile on the Grand Prix and Time Trial team select: a GT3 box shows one tile per make, and the special liveries button steps the tile, and the car on the turntable, through that make's models. Picking the tile picks the model it shows.

::: warning Experimental
`team.select_group` is new in 1.10.132. `SWOFTY_TEAM_GROUPS=0` turns it off. The tiles keep the stock carousel until the grid layout lands.
:::

## The header

```cpp
#include <swofty/systems/teams.hpp>

namespace swofty::teams {

struct SelectGroupMember {
    Ref<Identity> team;
    Text title;       // the model's name in the special liveries panel; empty: the team's row label
    Text description; // a line under the name, before the member's place ("2 / 5")
};

struct SelectGroup {
    std::vector<Ref<content::Package>> lists; // the packages whose entrant lists show the group
    Text name;                                // the tile's name (a make)
    int order = 0;                            // lowest first among the list's groups, then by id
    std::vector<SelectGroupMember> members;
};

inline Registry<SelectGroup> select_groups{"team.select_group", { .applies = Applies::read }};

}
```

## What the core does

- **When the team select builds its tiles** for a list that a group's `lists` names (by the package's `entrant_list`), each group with a member in the list gets one tile, in `order`, then every team no group names gets its own tile in list order. A list no group names keeps the stock tiles.
- **A group's tile stands for one member**: the one last browsed, else the first of `members` the list holds. A member the list does not hold is left out of the tile; a team two groups name stays in the first.
- **The special liveries button** (Menu Extra1) on a group's tile with two or more members steps to the next member: the turntable spawns its car and the panel shows its `title` and its place ("2 / 5"). On any other tile the button keeps its stock livery cycle.
- **Picking the tile** picks the member it shows, so the session runs that team's own car, handling and AI.
- **Each tile** gets `group_name` and three booleans per pip (up to 9). `group_pip_<k>` indicates an available model, `group_pip_<k>_selected` its selected pip, and `group_pip_<k>_inactive` an available model whose pip is dim.

## A GT3 make, as data

```json
{
  "team.select_group": {
    "bmw": {
      "lists": ["swofty.gt3/gt3", "swofty.gt3/gt3_tt"],
      "name": "lng_gt3_make_bmw",
      "order": 2,
      "members": [
        { "team": "swofty.gt3/g3_bmw01", "title": "lng_gt3_bmw_m4_gt3" },
        { "team": "swofty.gt3/g3_bmw02", "title": { "literal": "BMW M6 GT3" } }
      ]
    }
  }
}
```

The same in code:

```cpp
#include <swofty/registry.hpp>
#include <swofty/systems/teams.hpp>

using namespace swofty;

SWOFTY_REGISTER
{
    teams::select_groups.add("bmw", {.lists = {content::packages["swofty.gt3/gt3"], content::packages["swofty.gt3/gt3_tt"]},
                                     .name = "lng_gt3_make_bmw",
                                     .order = 2,
                                     .members = {{.team = teams::identities["swofty.gt3/g3_bmw01"], .title = "lng_gt3_bmw_m4_gt3"},
                                                 {.team = teams::identities["swofty.gt3/g3_bmw02"],
                                                  .title = Text::literal("BMW M6 GT3")}}});
}
```
