---
title: load(api)
description: An F1 Manager 2024 UI addon's entry module exports load(api). Swofty Core calls it in every view of the game with an api scoped to the addon - its identity, its options, its log - and removes everything the addon registered when it fails.
---

# load(api)

A UI addon's entry module is an AMD module that exports `load(api)`. Swofty Core requires it and calls `load` once in every view of the game, with an `api` scoped to the addon.

```js [ui/swofty/addons/yourname.lap-counter/main.js]
define(["require", "exports", "./format"], function (require, exports, format) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    exports.load = function (api) {
        const h = api.h;
        const every = api.option("refresh_ms", 500);

        api.log.info(api.addon.name + " " + api.addon.version + " on core " + api.version + " in " + api.screen.view);

        if (api.screen.view !== "RaceWeekend")
            return;

        api.css("main.css");
        api.slots.mount("weekend.bottom-left", () => api.ui.ticker(every, () =>
            h("div", { className: "lap-counter" }, format.laps(api.session.lap, api.session.totalLaps))));

        api.on("session:end", (e) => api.log.info(e.name + " ended on lap " + api.session.lap));

        return api.game.require("project/data/GameTypes").then((types) => {
            if (!types)
                api.log.warn("GameTypes is missing; the stage names stay numbers");
        });
    };
});
```

```js [ui/swofty/addons/yourname.lap-counter/format.js]
define(["require", "exports"], function (require, exports) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    exports.laps = function (lap, total) {
        if (lap === null)
            return "-";
        return total ? lap + " / " + total : String(lap);
    };
});
```

- The module's other files are required relatively, such as `"./format"`.
- `load` can return a promise. Swofty Core waits for it before it starts the next addon. Loading the module itself times out after 15 seconds.
- `load` runs after the game's `Engine.whenReady` and before the view's first render. Slots show once the view has rendered.
- A module that is not the entry module reaches the core's own api through `"../../api"`. The scoped `api` from `load` is the one to pass around.

## When an addon fails

`load` throwing, or its promise rejecting, fails the addon. Swofty Core removes every slot, style, hide rule, menu page, listener and timer it registered, logs the error and lists the addon as failed on the **SWOFTY** menu's **Addons** page. The next addon still starts.

```text [Log]
21:45:03.460 ERROR core: yourname.lap-counter failed to load TypeError: Cannot read properties of undefined (reading 'lap')
```

Other failures:

```text
yourname.lap-counter: entry ../x.js is not a path under swofty/
swofty/addons/yourname.lap-counter/main.js exports no load(api) function
timed out loading ./addons/yourname.lap-counter/main
```

## Never throw while rendering

The game's Preact is a fork of Preact 8 with no error boundaries. A component that throws while it renders stops every screen of its view until the game restarts. Components made with `api.h` are guarded: an error in their `render` or lifecycle methods is logged, and the component renders nothing. A component made with the game's own `preact.h` is not guarded. Make every element with `api.h`.

## Identity and options

```js
api.version                      // "0.1.0": Swofty Core's version
api.addon                        // { id, name, version, author, base }: base is the URL of swofty/addons/<id>/
api.options                      // { refresh_ms: 500, show_gaps: true }: the option values, frozen
api.option("refresh_ms", 500)    // one option value, or the fallback when it is unset
api.registry()                   // a copy of swofty/registry.json
api.screen.view                  // "Frontend", "TeamManagement", "RaceWeekend", …
```

Option values come from the Library, else each option's `default` in [swofty.json](/f1-manager-2024/addons/manifest#fields). A changed value applies from the next start of the game.

## Log

```js
api.log.info("box mounted in", corner);
api.log.warn("no leader yet");
api.log.error("draw failed", error);       // an Error logs its stack
api.log.debug({ lap, total });             // objects log as JSON
```

Each line is tagged with the addon's id and goes to the **Log** page of the **SWOFTY** menu and the Gameface console. See [How the core loads](/f1-manager-2024/core#the-log).

## Handles

Every function that registers something gives a handle with `remove()`:

```js
const box = api.slots.mount("weekend.top-right", Box);
const lap = api.on("lap", onLap);
const hide = api.hide(".SimSpeedDisplay_root", { screen: "weekend" });

box.remove();
lap.remove();
hide.remove();
```

Swofty Core removes every handle of an addon that fails.
