---
title: Track addons
description: A track addon puts a custom track in one of F1 Manager 2024's track slots - the free Sochi and Paul Ricard slots or a stock track's - with a track.json, the track's database row, its minimaps and its level.
---

# Track addons

A track addon is kind `track`. It puts a custom track in one of the game's track slots, with a `track.json` and the folders of the other kinds: `database/` for its row in `Races_Tracks`, `ui/` for its minimaps, and `paks/` for its level. See [Custom tracks](/f1-manager-2024/guide/tracks) for the slots.

<!-- TODO(docs): the track lane is building the track kind (packages/core/src/games/f1_manager_24/tracks/) and Bahrain Reverse; the build reads only slot, name and country from track.json so far. Check every field and folder on this page against it when it lands. -->

```text
yourname.estoril/
├── swofty.json
├── track.json
├── database/
│   └── 01-track.sql
├── ui/img/minimap/
│   ├── minimapRussiaBackground.svg
│   ├── minimapRussiaLarge.svg
│   ├── minimapRussiaLargeDark.svg
│   ├── minimapRussiaMedium.svg
│   ├── minimapRussiaMinimap.svg
│   ├── minimapRussiaSectors.svg
│   ├── minimapRussiaSmall.svg
│   ├── minimapRussiaSmallDark.svg
│   ├── minimapRussiaSmallLight.svg
│   └── minimapRussiaSpeed.svg
└── paks/
    ├── Estoril_P.pak
    ├── Estoril_P.utoc
    └── Estoril_P.ucas
```

```json [swofty.json]
{
  "id": "yourname.estoril",
  "name": "Estoril",
  "version": "1.0.0",
  "author": "Your Name",
  "description": "Circuito do Estoril in the Sochi slot.",
  "kind": ["track"],
  "compat": { "game": "f1_manager_24" }
}
```

```json [track.json]
{
  "slot": "Sochi",
  "name": "Circuito do Estoril",
  "country": "Portugal"
}
```

- **`slot`**: the slot the track takes, as the game names its circuit: `Sochi`, `PaulRicard`, or a stock track such as `Bahrain`.
- **`name`**: the track's name on the **SWOFTY** menu's **Tracks** page. The addon's `name` without it.
- **`country`**: shown next to the name. Optional.

```sql [database/01-track.sql]
UPDATE Races_Tracks
SET Laps = 70, TrackLength = 4.182, PitLaneTimeLoss = 21, SafetyCarChance = 0.6, SprintLaps = 23
WHERE TrackID = 16;

INSERT OR REPLACE INTO Races_Templates
    (TrackID, RainMin, RainMax, TemperatureMin, TemperatureMax, WeekOfYear, TemperatureSkew, WeekendType, StartingWeekDay, Disabled)
VALUES (16, 0.05, 0.3, 16, 24, 38, 0, 0, 4, 0);
```

## The slot's files

A slot is its `Races_Tracks.TrackID` everywhere in the game: the database row, the race simulation's entry, the level and the interface's art. A track addon ships its own files for the slot:

```text
Circuits/<Slot>/Lvl_<Slot>.umap                    the level and its sublevels                          paks/
RaceSim/RaceTrackDataAsset                         the race simulation's line, pits, grid, sectors, DRS  merged by the build
Database/Volta                                     the Races_Tracks row: laps, length, pit loss         database/
UIGameface/img/minimap/minimap<Country><Type>.svg  the 10 minimaps                                      ui/
UITextures/Tracks/<Country>                        the circuit banner                                   paks/
Loading/Tracks/<Folder>/<Name>                     the circuit screens' background                      paks/
```

- `<Country>` is the slot's country in the interface: `Russia` for Sochi, `France` for Paul Ricard, `Bahrain` for Bahrain, `Italy1` for Monza. The minimap types are `Background`, `Large`, `LargeDark`, `Medium`, `Minimap`, `Sectors`, `Small`, `SmallDark`, `SmallLight` and `Speed`.
- `RaceTrackDataAsset` and `Volta` hold every slot at once. The build merges each track's entry and row into the player's own copy. Never ship a whole copy of either.
- The track IDs: Sochi is `16` and Paul Ricard `8`. Sochi has no banner or background art in the game, and its loading screen is the game's generic one.
- The game's own names for a slot, such as `[TRACK_NAME_16]`, are text in the game's localisation.

<!-- TODO(docs): the track lane decides how a track sets its in-game name, banner, background and loading screen (the re lane suggests wrapping TrackUtil and Localisation.translate in the core, with art under swofty/tracks/<id>/, notes/TRACKDATA.md); document the track.json fields for those and for the race-sim data once they exist. -->

## Conflicts

Two track addons on one slot don't go together: the Library names both, and **Play** builds neither until one is off. A track addon on a stock slot replaces that track for every career while it's on.

<!-- TODO(docs): slot conflicts are not in the build yet. -->

## A layout on stock scenery

A track can reuse a stock track's scenery with a new racing line, as **Bahrain Reverse** does: Bahrain's scenery, driven the other way, in the Sochi slot. The build makes its level and race data from the player's own copy of the stock track at **Play**, and ships none of the game's files.

<!-- TODO(docs): describe how a layout addon names its base track and its line once the track lane's Phase A lands. -->
