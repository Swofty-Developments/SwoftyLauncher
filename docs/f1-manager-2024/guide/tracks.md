---
title: Custom tracks
description: Custom tracks in F1 Manager 2024 take a track slot. The free Sochi and Paul Ricard slots add a track next to the full calendar; any other slot replaces a stock track. Bahrain Reverse runs in the Sochi slot.
---

# Custom tracks

A custom track takes one of the game's track slots. Turn its addon on in the **Library** and press **Play**: the track's level, race data, database row, name and minimap go into the build. The **Tracks** page of the in-game **SWOFTY** menu lists every custom track with its minimap, its country, its slot, its laps and length when the addon gives them, and its addon:

![The SWOFTY menu's Tracks page: Bahrain Reverse, Bahrain, new track, Sochi slot](/screenshots/f1-manager-2024/swofty-menu-tracks.png)

A track in a stock track's slot says `replaces Imola`.

<!-- TODO(docs): from the uicore lane's core.js applyTrackRecords and lib/menu.js (9a24bd655). Screenshot from the preview lane's run 143637 on feat 3df8d2cc3 (proof/preview/3df8d2cc3/03, cropped to the menu); since 5588574d9 the version on the right is smaller and dimmer: retake from the preview's final run. -->

## Slots

The game's database has 26 tracks. 24 have a level in the game files. **Sochi** and **Paul Ricard** are in the database with no level: a track in one of those slots races next to the full stock calendar. A track in any other slot replaces that stock track while its addon is on.

```text
free       sochi  paul_ricard
stock      albert_park  bahrain  shanghai  baku  barcelona  monaco  montreal  red_bull_ring  silverstone  jeddah
           hungaroring  spa_francorchamps  monza  marina_bay  suzuka  hermanos_rodriguez  circuit_of_the_americas
           interlagos  yas_marina  miami  zandvoort  imola  vegas  qatar
```

<!-- TODO(docs): slot ids from the track lane's schema (std/schemas/track.json, 7b01fddf7). The Tracks page shows the slot as the registry gives it; check its wording once the build writes records.track. -->

Two track addons on one slot are a [conflict](/f1-manager-2024/std/conflicts): one track takes the slot: the one you pick in the launcher, else the one its author gave the higher priority, else the one lower in the Library. The build summary names both.

<!-- TODO(docs): the slot conflict is the build lane's (build/records.rs: track -> slot); describe where the Library shows it and how the player picks once the launch lane's conflict UI is proven, and add a screenshot. -->

A track mod you put in `Content/Paks/` yourself, such as a Sepang that replaces Bahrain, also takes its slot. The launcher leaves it alone and names it in the log at **Play**. A track addon on the same slot clashes with it.

## Bahrain Reverse

**Bahrain Reverse** is Bahrain driven the other way, in the Sochi slot. A new career races it in Bahrain's week; stock Bahrain stays in the game, out of the default calendar. It uses the stock Bahrain scenery, with the racing line, pit entry and exit, grid, sectors and DRS zones turned around.

![The Circuits page in a new career: Bahrain Reverse Grand Prix, 57 laps, 5.412 km](/screenshots/f1-manager-2024/track-bahrain-reverse-circuit.png)

![A race at Bahrain Reverse, lap 1 of 57](/screenshots/f1-manager-2024/track-bahrain-reverse-race.png)

<!-- TODO(docs): screenshots from proof/track/07 and 14 (new career, 2026-12-13 00:01). Run 20261212-115811-track. In it the calendar panel still said "Russian Grand Prix 2024" (stock Sochi strings: track 647ef6404 now writes the names into the game's Volta.locres) and the bottom bar "Russia in 11 days" (cached before Swofty Std hooked it; uicore b44bfb4c5 now holds each view's app until the records apply). Retake a calendar shot once both are proven. Check whether the addon is offered in Discover. -->

## Racing a custom track

A track addon can put its track in the calendar new careers start with, in the week of a stock race, which then drops out of that calendar. The calendar never gets an extra race. A track in a free slot without a week is in the database and not in a new career's calendar. A track in a stock track's slot races in that track's week. A track in a free slot is also in the track picker of **Create a Season**. A career you already have keeps its own calendar: put the track on it with the [DB Editor](/f1-manager-2024/guide/db-editor)'s **Calendar**, in a race that hasn't run, before the season's first race.

<!-- TODO(docs): the calendar field is from the track lane's schema and build (7b01fddf7, 165ce988f) and the lead's rule (the applier never adds a race; replaces turns the stock race's template off). Create a Season picker from uicore core.js applyTrackRecords (6dd5c3ece). proof/track/06-09: a new career races Bahrain Reverse as round 1, in Bahrain's week (29 Feb 2024). Confirm that the DB Editor's track list has it. -->

With the addon off, the slot is empty again. A career with the track on its calendar then has a race with no level: turn the addon back on before you play that career.

<!-- TODO(docs): confirm what the game does with a calendar race in an empty slot. -->

To make a track addon, see the [`track` registry](/f1-manager-2024/registries/track).
