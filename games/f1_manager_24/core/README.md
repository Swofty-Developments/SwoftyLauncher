# Swofty Core for F1 Manager 2024

The in-game core: Gameface JavaScript the launcher builds into the generated pak at every Play, mounted at
`/Game/UIGameface/swofty/` (the game folder's `F1Manager24/Content/UIGameface/swofty/`). Every Gameface view
(`Frontend.html`, `RaceWeekend.html`, `TeamManagement.html`, ...) is its own page that first loads
`js/config/RequireConfig.js`; the pak replaces that file with `hook/RequireConfig.js`, which maps `swofty` to
`../swofty` and lists `swofty/core` in RequireJS's `deps`, so the core loads in every view. The core reads
`swofty/registry.json`, installs the SWOFTY menu and loads each enabled `ui` addon's entry module in load order,
giving it a scoped API.

Status: **0.1.0, in progress.** The API below is what addons build on; names marked *provisional* may still change
once they are proven in game.

## Files

Everything in this folder except `*.md` and `hook/` is packed, at the same relative path, under
`UIGameface/swofty/`. `hook/RequireConfig.js` is packed at `UIGameface/js/config/RequireConfig.js`: it is our own
file, written entirely (the stock one is only `var require = { baseUrl: 'js/', paths: {} };`), so the build never
needs to read or patch a stock file to load the core.

| Path | What it is |
|---|---|
| `core.json` | The core's version (`{ "core": "0.1.0" }`), which the build writes into the registry; keep it equal to `VERSION` in `core.js` |
| `hook/RequireConfig.js` | The RequireJS config every view loads first: `baseUrl`, `paths.swofty`, `deps: ['swofty/core']` |
| `core.js` | The entry module (`swofty/core`): boot, registry, addon loading, the per-addon API |
| `api.js` | The core's own API object for addon modules that are not the entry module |
| `lib/log.js` | The log: Gameface console, the menu's Log page and the launcher's sink |
| `lib/game.js` | Stock game modules through the game's RequireJS, never throwing |
| `lib/guard.js` | Render guards for every component an addon renders |
| `lib/data.js` | DataStore helpers |
| `lib/session.js` | Race weekend state and the events derived from it |
| `lib/events.js` | The event bus |
| `lib/style.js` | Stylesheets and hide rules |
| `lib/screens.js` | Which screen is showing |
| `lib/slots.js` | Named slots above the game's UI |
| `lib/menu.js` | The SWOFTY menu panel and its pages |
| `lib/entry.js` | The SWOFTY entry on the game's main menu |
| `lib/input.js` | Controller input for the menu through the game's input module |
| `css/core.css` | Styles for the slots and the menu |
| `img/swofty.svg` | The SWOFTY button's icon |

## The registry

The launcher's build writes `swofty/registry.json` into the generated pak. The core reads it with an XHR next to
`core.js` (falling back to an AMD module `swofty/registry.js` if one exists).

```json
{
  "schema": 1,
  "launcher": "1.11.4",
  "core": "0.1.0",
  "game_build": "17356935",
  "addons": [
    {
      "id": "example.hello-weekend",
      "name": "Hello Weekend",
      "version": "0.1.0",
      "author": "Your Name",
      "kind": ["ui"],
      "order": 0,
      "entry": "swofty/addons/example.hello-weekend/main.js",
      "options": { "corner": "top-right", "show_lap": true }
    },
    { "id": "swofty.sepang", "name": "Sepang", "version": "1.0.0", "author": "Swofty", "kind": ["track"], "order": 1, "entry": null, "options": {} }
  ],
  "tracks": [
    { "addon": "swofty.sepang", "name": "Sepang International Circuit", "country": "Malaysia", "slot": "Bahrain" }
  ],
  "log": { "url": "http://127.0.0.1:47811/log" }
}
```

* `addons` is every enabled addon in load order, `ui` or not, so the SWOFTY menu can list them all. `entry` is the
  addon's entry module as a path under `UIGameface/`, which is the same as its path under the addon's `ui/` folder.
  It must be under `swofty/`. `null` (or missing) means the addon has no JavaScript.
* `core` is the version of the core the launcher packed, `order` the addon's place in the load order (the array is
  already in that order).
* `options` are the addon's option values: the player's choices, else each option's `default`.
* `tracks` lists each custom track and the stock slot it replaces (`Bahrain`, `Monaco`, ... as the game names the
  circuit folder).
* `log` is optional: where the core POSTs its log lines (plain text, one line each) when the launcher listens.

## The addon manifest

A `ui` addon's `swofty.json`:

```json
{
  "id": "example.hello-weekend",
  "name": "Hello Weekend",
  "version": "0.1.0",
  "author": "Your Name",
  "description": "A box in the race weekend view with the session, the lap and the flag.",
  "license": "MIT",
  "kind": ["ui"],
  "compat": { "game": "f1_manager_24", "core": ">=0.1.0" },
  "entry": "swofty/addons/example.hello-weekend/main.js",
  "options": [
    { "id": "corner", "type": "choice", "label": "Corner", "values": ["top-right", "bottom-left"], "default": "top-right" }
  ]
}
```

Files under the addon's `ui/` folder are packed under `UIGameface/`; an addon keeps its own files in
`ui/swofty/addons/<id>/`. `entry` defaults to `swofty/addons/<id>/main.js` when that file exists. `options` use the
same types as F1 25 addons (`toggle`, `choice`, `slider`, `text`).

## The entry module

An addon's entry module is an AMD module that exports `load(api)`. The core calls it once per Gameface view the
module loads in (the main menu, the race weekend and the team management views are separate pages, each with its
own JavaScript). If `load` throws, or returns a promise that rejects, the addon is marked failed in the SWOFTY menu
and everything it registered through `api` is removed.

```js
define(["require", "exports"], function (require, exports) {
    "use strict";
    exports.load = function (api) {
        const h = api.h;
        api.css("main.css");
        api.slots.mount("weekend.top-right", () => api.ui.ticker(250, () =>
            h("div", { className: "hello-box" }, "Lap " + (api.session.lap ?? "-") + " / " + (api.session.totalLaps ?? "-"))));
        api.on("flag", (e) => api.log.info("flag " + e.name));
    };
});
```

Other modules of the addon are required relatively (`"./tower"`). They reach the core's API through `"../../api"`
(`api.api`), or better, get the scoped `api` passed in from `load`.

The core loads addons after the game's `Engine.whenReady`, before the view's first render, so an addon can patch a
stock module in memory before it renders (see how `lib/entry.js` wraps the main menu). Slots appear once the view has
rendered.

Gameface is not a browser: layout is flexbox (no `display: block`/`grid`). The game's own fonts are `F1Font`,
`DisplayFont` and `ParagraphFont` (register more with `api.fonts`), and its colours are CSS variables
(`--whiteColor`, `--f1Red`, `--accent`, `--team1` ... `--team10`, ...).

**Never throw while rendering.** The game's Preact is a fork of Preact 8 with no error boundaries, and a render that
throws leaves its render queue stuck, which freezes every screen of the view until the game restarts. Components
created with `api.h` (or `api.preact.h`) are wrapped so an error in their `render` or lifecycle methods is logged
and renders nothing; a component created with the game's own `preact.h` is not. Use `api.h` everywhere.

## API

Every function is safe to call at any time in `load` or later. Every handle has `remove()`; the core removes them all
when the addon fails.

### Identity and options

| Member | What it is |
|---|---|
| `api.version` | The core's version, `"0.1.0"` |
| `api.addon` | `{ id, name, version, author, base }`; `base` is the URL of `swofty/addons/<id>/` |
| `api.options` | The addon's option values (frozen) |
| `api.option(key, fallback)` | One option value, or `fallback` when unset |
| `api.registry()` | A copy of the whole registry |
| `api.log.info/warn/error/debug(...)` | Log lines tagged with the addon id |

### Preact and styles

| Member | What it is |
|---|---|
| `api.preact` | The game's Preact (`common/lib/preact`) |
| `api.h` | `api.preact.h` |
| `api.url(path)` | The absolute URL of a file in the addon's folder, for `<img src>`, inline `backgroundImage` and the like |
| `api.css(path)` | Adds a stylesheet from the addon's folder (`url()`s in it resolve next to it) |
| `api.fonts.register(family, path, { weight, style })` | Adds a font from the addon's folder as `@font-face` (the same mechanism the game's `common/core/Font` uses), for `font-family: <family>` in the addon's CSS. `weight` and `style` default to `normal`; register each weight of a family separately. Pick family names no one else uses (prefix them with the addon's name); registering `F1Font`, `DisplayFont` or `ParagraphFont` replaces the game's font in that view |
| `api.cssText(css)` | Adds a stylesheet from a string; its `url()`s resolve against the view's page, so build them with `api.url()` |
| `api.hide(selector, { screen, mode })` | Hides stock elements with an injected rule. `screen`: a screen id or a list (default: every screen). `mode`: `"display"` (default, `display: none`), `"visibility"` or `"opacity"` |
| `api.ui.Ticker` | A component that re-renders `props.render()` every `props.every` ms while mounted |
| `api.ui.ticker(every, render)` | `h(api.ui.Ticker, { every, render })` |

Never replace a stock JS or CSS file to change the game's UI: hide the stock element and mount your own.

### Slots

`api.slots.mount(slot, Component, props, { keep })` mounts a Preact component (class or function) into a named slot
in a layer above the game's UI and returns `{ update(props), remove(), element }`. Each mount has its own Preact root,
so an addon's render error never breaks another's. A mount is unmounted while its slot's screen is not showing,
unless `keep: true` (then it is only hidden).

| Slot | Shows on |
|---|---|
| `screen`, `screen.<area>` | every screen |
| `weekend`, `weekend.<area>` | the race weekend session view (`RaceView`) |
| `menu`, `menu.<area>` | the main menu |
| `hub`, `hub.<area>` | the team management hub (*provisional*) |

`<area>` is `top-left`, `top`, `top-right`, `left`, `center`, `right`, `bottom-left`, `bottom` or `bottom-right`;
the bare name is the whole screen. Areas stack their mounts in a column from their corner, 2vh in from the edge.
The layer ignores the mouse: give interactive elements `pointer-events: auto` (or the class `swofty-interactive`).

### Data

The DataStore is the game's live data: `RaceSim`, `RaceSim.RaceStandings.<carIndex>`, `DriverData.<driverId>`,
`Staff.<staffId>`, `Weekend`, `Options`, ... Paths are arrays (`["RaceSim", "RaceStandings", "3"]`) or dotted strings
(`"RaceSim.RaceStandings.3"`).

| Member | What it is |
|---|---|
| `api.data.get(path, prop, fallback)` | One value, or `fallback` when missing; never throws |
| `api.data.getMany(path, props)` | `{ prop: value }` for a list of props |
| `api.data.children(path, { prop, limit, sort })` | The child keys of a list context (strings: list children are keyed by id, for example `RaceSim.RaceStandings.<carID>`). The first call starts a DataStore children listener for that context, which fills in within a frame or two; until then it probes keys `0..limit-1` (default 32) for `prop` |
| `api.data.watchChildren(path, callback, { sort })` | Calls `callback(keys)` with the child keys whenever children are added or removed (the game's children listener) |
| `api.data.watch(path, prop, callback, { immediate, poll })` | Calls `callback(value)` when the value changes (and once now unless `immediate: false`). Uses the game's DataStore listeners, or polling every 250 ms |
| `api.data.available()` | Whether the DataStore loaded |
| `api.data.raw()` | The game's DataStore module, for anything else |

### Session

`api.session` is live race weekend state, updated every 250 ms:

| Member | What it is |
|---|---|
| `stage`, `stageName` | `Weekend.currentStage` and its `EWeekendStage` name (`WeekendIntro`, `P1`, `P2`, `SaturdayIntro`, `P3`, `Q1`-`Q3`, `SundayIntro`, `Race`, `PostRace`, `Sprint`, `SprintDayIntro`, `SQ1`-`SQ3`, ...) |
| `kind` | `"practice"`, `"qualifying"`, `"sprint-qualifying"`, `"sprint"`, `"race"` or `null` |
| `inWeekend`, `inSession` | In a race weekend at all; in a practice, qualifying, sprint or race session |
| `isRace`, `isQualifying`, `isPractice` | Shortcuts on `kind` |
| `flag`, `flagName`, `flagSector` | `RaceSim.FlagState`: `type` (number), its name, `sector`; updated on the game's `UpdateFlag` event and by polling. Flags are notifications: `YellowFlag` is followed by `YellowFlagEnded`, `SafetyCarStart` by `SafetyCarEnded` |
| `lap`, `totalLaps` | `RaceSim.currentLap`, `RaceSim.overallLaps` |
| `timeRemaining`, `paused` | `RaceSim.timeRemaining`, `RaceSim.isSimPaused` |
| `safetyCar`, `virtualSafetyCar` | `RaceSim.safetyCarActive`, `RaceSim.virtualSafetyCarActive` |
| `cars` | One entry per car: `{ id, carId, driverId, position, lap, inPits, inGarage, lastLapTime, bestLapTime, finished }` |

Flag names: `None`, `SessionEnd`, `ChequeredFlag`, `SessionStart`, `RedFlag`, `SafetyCarStart`,
`SafetyCarEndingSoon`, `SafetyCarEnded`, `VirtualSafetyCarStart`, `VirtualSafetyCarEndingSoon`,
`VirtualSafetyCarEnded`, `YellowFlag`, `YellowFlagEnded`, `RedFlagEnded`.

### Events

`api.on(name, callback)` returns a handle. A listener that throws is logged under the addon and never stops others.

| Event | Payload | When |
|---|---|---|
| `ready` | `{ loaded, failed }` | Every addon in the registry has been loaded |
| `screen` | `{ id, previous, view }` | The screen changes (`weekend`, `mainmenu`, `hub`, `other`) |
| `poll` | `{ time }` | Every 250 ms |
| `frame` | `{ time, dt }` | Every animation frame (only runs while someone listens) |
| `stage` | `{ stage, name, kind, previous }` | `Weekend.currentStage` changes |
| `weekend:start`, `weekend:end` | `{ stage, name }` | A race weekend starts or ends |
| `session:start`, `session:end` | `{ stage, name, kind }` | A practice, qualifying, sprint or race session starts or ends |
| `lap` | `{ carId, driverId, lap, position, lastLapTime }` | A car completes a lap |
| `flag` | `{ type, name, sector, previous, previousName }` | `RaceSim.FlagState.type` changes |
| `pit:in`, `pit:out` | `{ carId, driverId, lap }` | A car enters or leaves the pit lane |

### Menu

The SWOFTY menu is reached from the **SWOFTY** button the core adds to the main menu's row of small buttons, next to
Options and Credits (the game's own `MenuButton`, so focus, controller and mouse work as on the stock buttons; if
that row is not found, a SWOFTY button sits in the main menu's bottom-right corner instead). B (Cancel) or Esc
closes it, LB/RB or left/right switch pages, up/down scroll. While it is open the game's screens get no input. It shows the active addons (name, version, author,
failed ones with their error), the custom tracks and the stock slot each replaces, the core version and the core's log.

| Member | What it is |
|---|---|
| `api.menu.addPage({ id, title, component })` | Adds a page (tab) to the SWOFTY menu; `component` gets `{ close }`. `render(props)` returning a vnode works too |
| `api.menu.open(pageId)`, `api.menu.close()`, `api.menu.isOpen` | Open (optionally on a page) and close it |

Page ids are prefixed with the addon id (`<id>:<page id>`).

### Game and engine

| Member | What it is |
|---|---|
| `api.game.require(id)` | A promise of a stock module (`"project/data/GameTypes"`), `null` if it is missing or fails |
| `api.game.peek(id)` | A stock module that is already loaded, or `null` |
| `api.game.modules()` | The stock modules the core loaded: `preact`, `DataStore`, `DataStoreHelper`, `Engine`, `Input`, `InputTypes`, `Focus`, `GameTypes`, `Localisation` |
| `api.engine.on(name, callback)` | Listens to an engine event through `common/core/Engine` |
| `api.engine.send(name, ...args)` | Sends an engine event |
| `api.every(ms, callback)`, `api.after(ms, callback)` | Timers removed with the addon |

## Log

Every line goes to the Gameface console as `[swofty] LEVEL tag: message`, to the SWOFTY menu's **Log** page (the last
500 lines), and, when the registry has `log.url`, to that URL as POSTed plain text. `window.swofty` holds
`{ version, status, api, open, close, log }` for debugging.
