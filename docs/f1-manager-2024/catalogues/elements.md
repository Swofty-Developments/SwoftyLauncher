---
title: Element keys
description: The stock elements of F1 Manager 2024's interface that a ui.element record can hide or replace, by key, with the screen each is on.
---

# Element keys

A [`ui.element`](/f1-manager-2024/registries/ui-element) record names a stock element by its key. Swofty Std knows on which screen each one is, how to find it, how to hide it, and where a replacement goes.

| Key | Screen | What it is |
|---|---|---|
| `race.timing_tower` | race view | The live standings tower, with the lap counter at its top |
| `race.lap_counter` | race view | LAP n / N above the timing tower in the race and the sprint, with the flag strip under it |
| `race.session_timer` | race view | The time left above the timing tower in practice and qualifying (the same stock element as race.lap_counter, which it is in the race) |
| `race.flag_banner` | race view | The safety car, virtual safety car and red flag pop-ups. std.race.session.flag says which flag it is |
| `race.drs_banner` | race view | The DRS enabled / disabled pop-up |
| `race.track_banner` | race view | The track conditions pop-up |
| `race.fastest_lap` | race view | The fastest lap pop-up |
| `race.penalty_banner` | race view | The penalty pop-up |
| `race.chequered_banner` | race view | The chequered flag pop-up |
| `race.start_banner` | race view | The lights-out pop-up |
| `race.pit_card` | race view | The pit stop time card in the left column |
| `race.team_radio` | race view | The team radio message box (also in the strategy screens). Dilemma choices stay with the game's own panel |
| `race.results` | race view | The results table after practice, qualifying, sprint and race, and in the session overview |
| `race.starting_grid` | race view | The starting grid table in the session overview |
| `race.intro_banner` | race view | The round / circuit banner in the weekend cinematics |
| `race.weather` | race view | Time of day, air temperature and weather in the race view panel |
| `race.track_conditions` | race view | Track temperature, water, rubber and grip in the race view panel |
| `race.minimap` | race view | The live track map in the race view panel |
| `race.sim_speed` | race view | The pause / speed indicator shown when the sim speed changes |
| `menu.news` | main menu | The news / DLC carousel on the right of the main menu |

<!-- TODO(docs): generated from the uicore lane's catalogue, games/f1_manager_24/core/std/elements.js (51356a712); regenerate when it changes. -->

New keys come in later 1.x versions. A record with a key that isn't in the catalogue is left out, and the log says `there is no stock element <key>`.
