---
title: Introduction
description: What Swofty Launcher does for F1 Manager 2024. Play builds your addons into the game's ~mods folder and starts the game with Swofty Core, which adds the SWOFTY menu. The DB Editor edits career saves, and track addons add custom tracks.
---

# Swofty Launcher

Swofty Launcher runs [F1 Manager 2024](https://store.steampowered.com/app/2591280/) with addons. **Play** builds the addons that are on into one pak set, puts it in the game's `F1Manager24/Content/Paks/~mods/` folder and starts the game. The files stay there between sessions, and the game has your addons however it starts, from the launcher or from Steam's library. **Restore game files** takes them back out.

In the game, **Swofty Core** starts every UI addon and adds a **SWOFTY** button to the main menu. It opens the **SWOFTY** menu: the addons that are on, the custom tracks and the core's log.

```js
define(["require", "exports"], function (require, exports) {
    "use strict";
    exports.load = function (api) {
        const h = api.h;
        api.slots.mount("weekend.top-right", () => api.ui.ticker(250, () =>
            h("div", { className: "lap-box" }, "Lap " + api.session.lap + " / " + api.session.totalLaps)));
    };
});
```

## Kinds of addon

- **UI addons** (`ui`): JavaScript and CSS for the game's interface, on Swofty Core's API. See [Your first addon](/f1-manager-2024/addons/).
- **Database addons** (`database`): SQL and JSON changes to the game's database, `Volta`. See [Database addons](/f1-manager-2024/addons/database).
- **Track addons** (`track`): a custom track in one of the game's track slots. See [Custom tracks](/f1-manager-2024/guide/tracks).
- **Pak addons** (`pak`): prebuilt Unreal pak files the launcher places as they are. See [Pak addons](/f1-manager-2024/addons/paks).

## What works today

<!-- TODO(docs): replace with what is proven in game once the lanes' proof lands in /mnt/work/F1/f1m/proof/ -->

- **The Steam build**, on Windows and under Proton on Linux. The launcher finds it, Play builds and applies your addons and starts the game through Steam.
- **The Epic Games Store build** on Windows. Play starts its exe.
- **The Library**: install addons from a zip or a folder, turn them on and off, uninstall them.
- **Restore game files**, in **Settings**, and `swofty --game f1_manager_24 restore`.
- **Swofty Core** 0.1.0: the **SWOFTY** menu and [the core API](/f1-manager-2024/api/).
- **The DB Editor** for career saves.

F1 25's and Overcooked 2's addons and data stay as they are. F1 Manager 2024 keeps its own under `$DATA/games/f1_manager_24/`.

## Get started

1. [Install the launcher](/guide/installation).
2. [Pick F1 Manager 2024](/f1-manager-2024/guide/playing) in the bottom-left of the launcher, add addons in the Library and press **Play**.
3. To make an addon, start with [Your first addon](/f1-manager-2024/addons/).
