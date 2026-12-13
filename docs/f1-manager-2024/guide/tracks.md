---
title: Custom tracks
description: Custom tracks in F1 Manager 2024 take a track slot. The free Sochi and Paul Ricard slots add a track next to the full calendar; any other slot replaces a stock track. Bahrain Reverse runs in the Sochi slot.
---

# Custom tracks

A custom track takes one of the game's track slots. Turn its addon on in the **Library** and press **Play**: the track's level, race data, database row, name and minimap go into the build. The **Tracks** page of the in-game [**SWOFTY** menu](/f1-manager-2024/guide/playing#the-swofty-menu) lists every custom track with its addon, its minimap, its country, its slot, and its laps and length when the addon gives them:

```text
Bahrain  ·  new track, Sochi slot  ·  57 laps  ·  5.412 km
```

A track in a stock track's slot says `replaces Imola`.

<!-- TODO(docs): from the uicore lane's core.js applyTrackRecords (place) and lib/menu.js TracksPage (70fd78049). The old popup's shot (proof/preview/3df8d2cc3/03) is gone with the popup: a shot of the Tracks tab waits for uicore's full-frame shots of the page (not proof/uicore/run7/*.png). -->

## Slots

The game's database has 26 tracks. 24 have a level in the game files. **Sochi** and **Paul Ricard** are in the database with no level: a track in one of those slots races next to the full stock calendar. A track in any other slot replaces that stock track while its addon is on. A track can also take an id of its own, past the game's 26: it races next to the full calendar too. See [Slots](/f1-manager-2024/registries/track#slots).

```text
free       sochi  paul_ricard
stock      albert_park  bahrain  shanghai  baku  barcelona  monaco  montreal  red_bull_ring  silverstone  jeddah
           hungaroring  spa_francorchamps  monza  marina_bay  suzuka  hermanos_rodriguez  circuit_of_the_americas
           interlagos  yas_marina  miami  zandvoort  imola  vegas  qatar
```

<!-- TODO(docs): slot ids from the track lane's schema (std/schemas/track.json, 7b01fddf7). The Tracks page shows the slot as the registry gives it; check its wording once the build writes records.track. -->

Two track addons on one slot are a [conflict](/f1-manager-2024/std/conflicts), and only one of the tracks is in the game: the one you pick in the launcher, else the one its author gave the higher priority, else the one lower in the Library. After **Play**, the **Library** shows a warning on both addons. The one left out says:

```text
Not in the game: Bahrain Reverse takes the Sochi track slot too. Turn one of them off      Use this one
```

The one in the game says:

```text
Jerez Line Test takes the Sochi track slot too and is not in the game. Turn one of them off
```

**Use this one** gives the slot to that addon at the next **Play**. Turn one of the two off to race both in turn.

<!-- TODO(docs): the slot conflict is the build lane's (build/records.rs: track -> slot); the Library lines are the track lane's game_addons.rs side_conflict_lines (both addons warn for a track slot). Add a screenshot once a box run shows it. -->

A track mod you put in `Content/Paks/` yourself, such as a Sepang that replaces Bahrain, also takes its slot. The launcher leaves it alone and names it in the log at **Play**. A track addon on the same slot clashes with it.

## Bahrain Reverse

**Bahrain Reverse** is Bahrain driven the other way, in the Sochi slot. It is a track of its own: stock Bahrain keeps its place in the calendar, and a new career doesn't race Bahrain Reverse until you put it in with the DB Editor's **Calendar**. It uses the stock Bahrain scenery, with the racing line, pit entry and exit, grid, sectors and DRS zones turned around. **Saudi Arabia Reverse** is Jeddah driven the other way, the same way, in the Paul Ricard slot.

![The Circuits page in a new career: Bahrain Reverse Grand Prix, 57 laps, 5.412 km](/screenshots/f1-manager-2024/track-bahrain-reverse-circuit.png)

![A race at Bahrain Reverse, lap 1 of 57](/screenshots/f1-manager-2024/track-bahrain-reverse-race.png)

<!-- TODO(docs): screenshots from proof/track/07 and 14 (new career, 2026-12-13 00:01). Run 20261212-115811-track. In it the calendar panel still said "Russian Grand Prix 2024" (stock Sochi strings: track 647ef6404 now writes the names into the game's Volta.locres) and the bottom bar "Russia in 11 days" (cached before Swofty Std hooked it; uicore b44bfb4c5 now holds each view's app until the records apply). Retake a calendar shot once both are proven. Check whether the addon is offered in Discover. -->

## Racing a custom track

A custom track in a free slot is in the game but not in a career's calendar. To race it, open the career in the [DB Editor](/f1-manager-2024/guide/db-editor), go to **Calendar** and use [**Swap tracks**](/f1-manager-2024/guide/db-editor#swap-tracks) to put the track on a race that hasn't run. The race keeps its date and weekend type, and takes the track's weather. The calendar never gets an extra race. A track in a free slot is also in the track picker of **Create a Season**. A track in a stock track's slot races in that track's week.

Keep the track addon on while a career races its track. A free slot has no track of its own in the game, so a career that still has a race there, this season or next, would crash at that weekend without the addon. If you turn the addon off, the launcher warns you. When you press **Play** with such a career in your saves, it names the career and the round and asks you to turn the addon back on or play anyway. For a round that hasn't started, it can also put a stock track back on it, such as **Put Bahrain back in round 1**: that changes only that round of the save, which is backed up first. Your other careers play as usual.

A track addon in a stock track's own slot replaces that track in every career, including the ones you already have. The **Library** shows it as **Not ready**.

A track addon from another author can put its track in the calendar new careers start with, in a stock race's week (`calendar` in its [`track` record](/f1-manager-2024/registries/track)). That stock race then drops out of new careers' calendars.

<!-- TODO(docs): swofty's decision (2026-12-13): our track addons take their own slot with no `calendar` (Bahrain Reverse 0.1.4, Saudi Reverse 0.1.1), and players swap tracks in with the DB Editor. The swap is the career lane's DB Editor > Calendar "Swap tracks" (save_editor/swap.rs, on since b18c03ed9, proven in run 20261213-033211-career; its controls and shots are in db-editor.md); the save rows it writes are the track lane's tracks::prepare_save. The calendar field is from the track lane's schema and build (7b01fddf7, 165ce988f). Create a Season picker from uicore core.js applyTrackRecords (6dd5c3ece). The put-back is the career lane's 1a708989f and aa4ac89e7 (swap::back picks the stock track whose usual week is nearest, career_risk.rs), not proven in a run yet. The Play question is tracks::careers plus the launcher's shell/career_risk.rs and the Not ready line is game_addons.rs not_ready_text; neither is run on the box yet. -->

With the addon off, the slot is empty again. A career with the track on its calendar then has a race with no level: turn the addon back on before you play that career.

<!-- TODO(docs): confirm what the game does with a calendar race in an empty slot. -->

To make a track addon, see the [`track` registry](/f1-manager-2024/registries/track).
