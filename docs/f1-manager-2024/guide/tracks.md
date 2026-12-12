---
title: Custom tracks
description: Custom tracks in F1 Manager 2024 take a track slot. The free Sochi and Paul Ricard slots add a track next to the full calendar; any other slot replaces a stock track. Bahrain Reverse runs in the Sochi slot.
---

# Custom tracks

A custom track takes one of the game's track slots. Turn its addon on in the **Library** and press **Play**: the track's level, race data, database row, name and minimap go into the build. The **Tracks** page of the in-game **SWOFTY** menu lists every custom track and its slot.

```text
Tracks

Bahrain Reverse                                              v0.1.0
Bahrain  ·  replaces Sochi  ·  swofty.f1m-bahrain-reverse
```

<!-- TODO(docs): lib/menu.js words every slot "replaces <slot>", free slots too; follow it if uicore changes it. Add the in-game screenshots from /mnt/work/F1/f1m/proof/track/. -->

## Slots

The game's database has 26 tracks. 24 have a level in the game files. **Sochi** and **Paul Ricard** are in the database with no level: a track in one of those slots races next to the full stock calendar. A track in any other slot replaces that stock track while its addon is on.

```text
free       Sochi  PaulRicard
stock      AlbertPark  Bahrain  Baku  Barcelona  CircuitOfTheAmericas  GillesVilleneuve  HermanosRodriguez
           Hungaroring  Imola  Interlagos  Jeddah  MarinaBay  Miami  Monaco  Monza  Qatar  RedBullRing
           Shanghai  Silverstone  SpaFrancorchamps  Suzuka  Vegas  YasMarina  Zandvoort
```

<!-- TODO(docs): the slot names follow the build ("as the game names its circuit folder"); Races_Tracks.Name says Montreal where the folder is GillesVilleneuve. Follow the track lane's track.json. -->

Two track addons on one slot are a [conflict](/f1-manager-2024/std/conflicts): one track takes the slot: the one you pick in the launcher, else the one its author gave the higher priority, else the one lower in the Library. The build summary names both.

<!-- TODO(docs): the slot conflict is the build lane's (build/records.rs: track -> slot); describe where the Library shows it and how the player picks once the launch lane's conflict UI is proven, and add a screenshot. -->

A track mod you put in `Content/Paks/` yourself, such as a Sepang that replaces Bahrain, also takes its slot. The launcher leaves it alone and names it in the log at **Play**. A track addon on the same slot clashes with it.

## Bahrain Reverse

**Bahrain Reverse** is Bahrain driven the other way, in the Sochi slot. Stock Bahrain stays on the calendar. It uses the stock Bahrain scenery, with the racing line, pit entry and exit, grid, sectors and DRS zones turned around.

<!-- TODO(docs): the track lane's Phase A (swofty.f1m-bahrain-reverse, local only) is in progress; check the name, the slot and what it changes when it lands, and whether it is offered in Discover. -->

## Racing a custom track

A new career copies the game's database, custom tracks included, when you create it. A career you already have keeps its own calendar: put the track on it with the [DB Editor](/f1-manager-2024/guide/db-editor)'s **Calendar**, in a race that hasn't run.

<!-- TODO(docs): confirm on the box how a custom track reaches a new career's calendar (Races_Templates row) and the DB Editor's track list. -->

With the addon off, the slot is empty again. A career with the track on its calendar then has a race with no level: turn the addon back on before you play that career.

<!-- TODO(docs): confirm what the game does with a calendar race in an empty slot. -->

To make a track addon, see the [`track` registry](/f1-manager-2024/registries/track).
