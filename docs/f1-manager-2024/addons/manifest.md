---
title: swofty.json
description: The manifest of an F1 Manager 2024 addon. Its id, name and version, compat.game "f1_manager_24", its kinds (ui, pak, database, track), the entry module Swofty Core starts and its options.
---

# swofty.json

An F1 Manager 2024 addon is a folder or a zip with `swofty.json` at its root and a folder for each of its kinds.

```text
yourname.race-pack/
├── swofty.json
├── icon.png
├── ui/                       kind ui: laid over the game's UIGameface/
│   └── swofty/addons/yourname.race-pack/
│       ├── main.js
│       ├── main.css
│       └── img/logo.svg
├── database/                 kind database: SQL and JSON changes to the game's database
│   └── 01-names.sql
└── paks/                     kind pak: prebuilt Unreal pak files
    ├── RacePack_P.pak
    ├── RacePack_P.utoc
    └── RacePack_P.ucas
```

```jsonc [swofty.json]
{
  "id": "yourname.race-pack",                        // letters, digits, '.', '-' and '_'
  "name": "Race Pack",
  "version": "1.2.0",
  "author": "Your Name",
  "description": "A lap box in the race weekend view, new team names and a livery pack.",
  "license": "MIT",
  "kind": ["ui", "database", "pak"],
  "compat": { "game": "f1_manager_24", "core": ">=0.1.0" },
  "entry": "swofty/addons/yourname.race-pack/main.js",
  "options": [
    { "id": "corner", "type": "choice", "label": "Corner", "values": ["top-right", "bottom-left"], "default": "top-right" },
    { "id": "show_gaps", "type": "toggle", "label": "Show gaps", "default": true }
  ],
  "icon": "icon.png",
  "requires": [{ "id": "yourname.fonts", "version": ">=1.0.0" }]
}
```

The comments are for this page; `swofty.json` is plain JSON.

## Fields

- **`id`**: the addon's id. It is its folder name under `$DATA/games/f1_manager_24/addons/`, its folder under `ui/swofty/addons/` and its tag in the log.
- **`name`**, **`version`**, **`author`**, **`description`**: shown in the Library, the Addon Browser and the **SWOFTY** menu. `version` is semver.
- **`compat.game`**: `"f1_manager_24"`. The launcher refuses an addon without it, and an addon for another game: `compat.game f1_25 is not f1_manager_24`.
- **`compat.core`**: the semver range of Swofty Core the addon needs.
- **`kind`**: one kind or a list: `ui`, `pak`, `database`, `track`. Each kind needs its folder. Installing an addon without one stops with `Race Pack lists database but the addon doesn't have it`. Another kind name stops with `skin is not a kind of F1 Manager 2024 addon: use ui, pak, database, track`.
- **`entry`**: the module Swofty Core starts, as a path under `UIGameface/`, which is the same as its path under `ui/`. It must be under `swofty/`. Without it, Swofty Core starts `swofty/addons/<id>/main.js` when the addon has that file. An addon with no entry has no JavaScript.
- **`options`**: the settings the player changes in the Library: `toggle`, `choice` and `slider`, as in F1 25. See [Option types](/reference/addons/settings#option-types). Swofty Core gives the values to the addon as `api.options`.
- **`icon`**: a png in the addon folder. Optional.
- **`requires`**: other addons that must be installed, as `[{ "id", "version" }]`, the same as [F1 25's `requires`](/reference/addons/manifest#requires-conflicts-load-after). Optional.

<!-- TODO(docs): compat.core is read by nobody yet (launch Manifest and build Manifest only read compat.game); check once the core range is enforced. -->
<!-- TODO(docs): check where the Library shows an F1 Manager 2024 addon's options, and whether `text` (in the core README) is a type the launcher offers. -->

The player's option values are in `$DATA/games/f1_manager_24/addon-data/<id>/options.json`. The build writes the values, or each option's `default`, into the session's registry.

## Kinds

- **`ui`**: every file under `ui/` goes into the game's `UIGameface/` folder at the same path. The addon's own files are in `ui/swofty/addons/<id>/`. A file anywhere else outside `swofty/` replaces the game's own file. See [How the core loads](/f1-manager-2024/core#files-over-the-game-s-own).
- **`database`**: `database/*.sql` and `database/*.json` run on the game's database, `Volta`, at every build. See [Database addons](./database).
- **`pak`**: the pak sets in `paks/` go in the game folder as they are. See [Pak addons](./paks).
- **`track`**: a custom track in one of the game's track slots, with a `track.json` and any of the other kinds' folders. See [Track addons](./tracks).

## Load order

The Library's order is the load order. Swofty Core starts the UI addons in it, the database changes run in it, and a file two addons put over the game's own comes from the later one:

```text
js/project/modules/raceWeekend/RaceView.js is replaced by yourname.race-pack and other.tower; other.tower wins as it loads later
```
