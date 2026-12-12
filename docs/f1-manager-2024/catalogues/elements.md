---
title: Element keys
description: The stock elements of F1 Manager 2024's interface that a ui.element record can hide or replace, by key, with the screen each is on.
---

# Element keys

A [`ui.element`](/f1-manager-2024/registries/ui-element) record names a stock element by its key. Swofty Std knows on which screen each one is, how to find it, how to hide it, and where a replacement goes.

```text
race.timing_tower     race view       the standings down the side: position, driver, gap
race.flag_banner      race view       the banner for a flag, the safety car and the virtual safety car
race.lap_counter      race view       the lap count
race.session_timer    race view       the time left in a timed session
race.pit_card         race view       the card for a pit stop and its time
race.fastest_lap      race view       the card for a new fastest lap
race.team_radio       race view       the team radio messages
race.results          race view       the results after the flag
race.starting_grid    race view       the starting grid before the start
menu.news             main menu       the news panel
```

<!-- TODO(docs): the keys are STD.md's list ("race.timing_tower ... menu.news, ..."); the uicore lane keeps the catalogue (games/f1_manager_24/std/). Check every key, the screen and the description against it, add the keys it adds, and note any element it can only hide. -->

New keys come in later 1.x versions. A record with a key this version doesn't know is left out with a warning.
