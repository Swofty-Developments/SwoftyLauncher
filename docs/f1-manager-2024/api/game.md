---
title: Game modules
description: Load F1 Manager 2024's own interface modules through the game's RequireJS without ever throwing, listen to and send engine events, and wrap a stock component in memory.
---

# Game modules

The game's interface is TypeScript compiled to AMD modules under `UIGameface/js/`, such as `common/core/Localisation` and `project/data/GameTypes`. `api.game` loads them through the game's own RequireJS. A module that is missing or fails gives `null`, never an error.

```js [ui/swofty/addons/yourname.stage-banner/main.js]
define(["require", "exports"], function (require, exports) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    exports.load = function (api) {
        const h = api.h;
        if (api.screen.view !== "RaceWeekend")
            return;

        return api.game.require("project/data/GameTypes").then((types) => {
            if (!types) {
                api.log.warn("GameTypes is missing; no banner");
                return;
            }
            const name = (stage) => types.EWeekendStage[stage] || String(stage);
            api.slots.mount("weekend.top", () => api.ui.ticker(500, () =>
                h("div", { className: "stage-banner" }, name(api.session.stage))));
        });
    };
});
```

## Loading a module

```js
api.game.require("project/data/GameTypes")      // a promise of the module, or of null after 8 seconds
api.game.peek("common/core/Localisation")       // the module when it is loaded already, else null
api.game.modules()                              // the modules Swofty Core loaded at boot
```

`api.game.modules()` gives `{ preact, DataStore, DataStoreHelper, Engine, Input, InputTypes, Focus, GameTypes, Localisation }`: `common/lib/preact`, `common/core/DataStore`, `common/util/DataStoreHelper`, `common/core/Engine`, `common/core/Input`, `common/core/InputTypes`, `common/core/Focus`, `project/data/GameTypes` and `common/core/Localisation`. One that failed to load is `null`.

- `api.preact` is the game's Preact, a fork of Preact 8. `api.h` is its `h`, with [render guards](./#never-throw-while-rendering).
- Never `require` a game module as a dependency in your module's `define`: a missing one stops your module from loading. Use `api.game.require`.

## Engine events

```js
api.engine.on("UpdateFlag", (context) => api.log.info("flag update " + JSON.stringify(context)));
api.engine.send("SessionOverviewClosed");
```

- `on(name, callback)` listens through `common/core/Engine`, and gives a handle. A listener that throws is logged.
- `send(name, ...args)` sends an event to the game, as the game's own interface does. The game acts on it: send only events you have seen the game's own modules send, with the same arguments.

## Changing a stock module in memory

Swofty Core starts the addons before the view's first render. An addon can wrap a stock component's `render` in memory before it first draws, the way Swofty Core adds the **SWOFTY** button to the main menu (`lib/entry.js` in the core). The game's files stay as they are.

```js
return api.game.require("project/modules/raceWeekend/RaceInfoBar").then((m) => {
    const RaceInfoBar = m && m.RaceInfoBar;
    if (!RaceInfoBar || RaceInfoBar.prototype.render.__racePack)
        return;
    const original = RaceInfoBar.prototype.render;
    const wrapped = function () {
        const tree = original.apply(this, arguments);
        try {
            tree.children.push(api.h("div", { className: "race-pack-tag" }, "RACE PACK"));
        }
        catch (e) {
            api.log.error("cannot tag the info bar", e);
        }
        return tree;
    };
    wrapped.__racePack = true;
    RaceInfoBar.prototype.render = wrapped;
});
```

A wrapped `render` must never throw: it runs inside the game's own render, with no guard. Two addons that wrap the same `render` both run, the later one outside.

<!-- TODO(docs): check the RaceInfoBar export name and vnode shape against the stock module, or swap the example for one the uicore lane proves in game. -->
