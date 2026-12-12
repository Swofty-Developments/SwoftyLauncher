# F1 Manager 2024 addon

A starting point for an F1 Manager 2024 UI addon for Swofty Launcher. Copy this directory, rename it, and change `id` in `swofty.json`, the folder under `ui/swofty/addons/` and `entry` to the new id.

## Contents

| Path | What it is |
|---|---|
| `swofty.json` | The manifest: id, version, `compat.game` `f1_manager_24` with the core version it needs, `kind` `ui`, the entry module and one option |
| `ui/swofty/addons/example.weekend-box/main.js` | The entry module: `load(api)` mounts a box with the session, the lap and the leader in the race weekend view |
| `ui/swofty/addons/example.weekend-box/main.css` | Its styles |

Everything under `ui/` is packed into the game's UI at the same path under `UIGameface/`, so the addon's files land in `UIGameface/swofty/addons/<id>/`, next to Swofty Core.

## Install

There is nothing to build: the addon is plain JavaScript and CSS. Install the folder, or a zip of it, from the launcher's F1 Manager 2024 library, or with the CLI:

```sh
swofty --game f1_manager_24 addons install .
swofty --game f1_manager_24 addons enable example.weekend-box
```

At the next Play the launcher builds the addon into its generated pak. The addon is listed in the game's SWOFTY menu, off the main menu, and its log lines go to the menu's Log page under its id.

## Rules

* Do everything in `load(api)` or in handlers it registers. An exception there, or a rejected promise it returns, fails only this addon: Swofty Core removes its slots, styles, hide rules, menu pages, listeners and timers, and lists it as failed in the SWOFTY menu.
* Never ship a stock game file. To change the game's UI, hide the stock element with `api.hide(selector)` and mount your own component in a slot.
* Keep every file under `ui/swofty/addons/<id>/`. Paths elsewhere under `ui/` override stock files and clash with other addons.
* Build every element with `api.h`, never the game's own `preact.h`. The game's Preact has no error boundaries: a component that throws while rendering freezes the whole screen until the game restarts. Components made with `api.h` are guarded, so an error is logged and the component renders nothing.
* Gameface lays out with flexbox only. The game's fonts are `F1Font`, `DisplayFont` and `ParagraphFont`; add your own with `api.fonts.register(family, path, { weight, style })`.

The core's API is documented in `games/f1_manager_24/core/README.md` in the Swofty Launcher repository.

## Licence

This template is under the MIT licence, see [LICENSE](LICENSE), so addons built from it can use any licence.
