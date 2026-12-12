---
title: track
description: A track record puts a custom track in one of F1 Manager 2024's slots - the free Sochi and Paul Ricard slots or a stock track's - built from a stock level with its own layout, name, laps, minimaps and art. The standard library builds the level, the race data, the database rows, the strings and the images.
---

# track

A `track` record puts a custom track in a slot. The standard library builds everything the game needs from it: the level, the race simulation's data, the database row, the strings, the minimaps and the art.

```json [registry/track.json]
{
  "records": [
    {
      "registry": "track",
      "key": "bahrain-reverse",
      "data": {
        "slot": "sochi",
        "base": "bahrain",
        "layout": "reverse",
        "name": "Bahrain Reverse",
        "country": "Bahrain",
        "laps": 57,
        "length_km": 5.412,
        "minimap": {
          "small-light": "track/minimap-small-light.svg",
          "small-dark": "track/minimap-small-dark.svg",
          "medium": "track/minimap-medium.svg",
          "large": "track/minimap-large.svg",
          "large-dark": "track/minimap-large-dark.svg",
          "minimap": "track/minimap.svg",
          "sectors": "track/minimap-sectors.svg",
          "speed": "track/minimap-speed.svg",
          "background": "track/minimap-background.svg"
        },
        "art": {
          "thumbnail": "track/thumbnail.png",
          "header": "track/header.png",
          "loading": "track/loading.png"
        },
        "db": { "PitLaneTimeLoss": 22, "SafetyCarChance": 0.71, "SprintLaps": 19 }
      }
    }
  ]
}
```

- **`slot`**: where the track goes. `sochi` and `paul_ricard` are free: the game has their rows but no level. A stock track's id, such as `bahrain`, replaces that track.
- **`base`**: the stock track whose level the track is built from, such as `bahrain`. The standard library copies the player's own copy of it at **Play**. No game file ships in the addon.
- **`layout`**: the racing line. `"reverse"` drives the base the other way. A path names a race-sim file in the addon.
- **`name`**, **`country`**: the track's name and country in the game and on the SWOFTY menu's **Tracks** page.
- **`laps`**, **`length_km`**: the race distance and the lap length.
- **`minimap`**: an SVG for each of the game's minimap variants, the same as the [image keys](/f1-manager-2024/catalogues/images) `track.<track>.minimap.<variant>`.
- **`art`**: PNGs for the track's thumbnail, its header and its loading screen.
- **`db`**: more `Races_Tracks` fields of the slot's row, by column name.

<!-- TODO(docs): every field is from STD.md's registry table; the slot and base ids (sochi, paul_ricard, bahrain), the art keys (STD.md: thumbnail, header, loading; the image catalogue has banner and background), the race-sim file format for layout and the paths (relative to the addon folder here) come from the track lane's schema (games/f1_manager_24/std/schemas/track.json). Check all of them. -->

## Slots

| Slot | TrackID | In the game |
|---|---|---|
| `sochi` | 16 | free: a row, no level, no art |
| `paul_ricard` | 8 | free: a row and its art, no level |
| a stock track | 1-26 | replaced while the addon is on |

One track goes in each slot. Two `track` records on one slot are a [conflict](/f1-manager-2024/std/conflicts): one applies, and the launcher shows the other on its addon.

A track in a free slot reaches a new career's calendar through its database row. See [Scopes](/f1-manager-2024/std/scopes).

<!-- TODO(docs): confirm on the box how a free-slot track gets onto a new career's calendar (Races_Templates row, Create a Season) and how the player races it in an existing career. -->

## Changing a track

Another addon changes a track with a [layer](/f1-manager-2024/std/layers):

```json
{ "registry": "track", "layer": "swofty.f1m-bahrain-reverse/bahrain-reverse", "data": { "laps": 50 } }
```
