---
title: load(std)
description: An addon that draws interface or reacts to the race has an entry module exporting load(std) and the components its records name. Swofty Std calls load once in each of the game's views and isolates an addon that fails.
---

# load(std)

An addon that draws its own interface or reacts to the race has an **entry module**: an AMD module under `ui/swofty/addons/<id>/` that exports `load(std)` and the components its records name. `swofty.json`'s `entry` points at it. Swofty Std calls `load` once in each of the game's views, after the game's interface is ready and before it first draws.

```text
yourname.lap-alerts/
├── swofty.json
├── registry/
│   └── alerts.json
└── ui/swofty/addons/yourname.lap-alerts/
    ├── main.js
    └── main.css
```

```json [swofty.json]
{
  "id": "yourname.lap-alerts",
  "name": "Lap Alerts",
  "version": "1.0.0",
  "author": "Your Name",
  "description": "A banner for each flag and a page with the session's alerts.",
  "compat": { "game": "f1_manager_24", "std": "^1" },
  "entry": "swofty/addons/yourname.lap-alerts/main.js"
}
```

```json [registry/alerts.json]
{
  "records": [
    { "registry": "menu.page", "key": "alerts", "data": { "title": "Lap alerts", "component": "AlertsPage" } },
    { "registry": "option", "key": "seconds", "data": { "type": "slider", "label": "Banner time", "min": 2, "max": 10, "step": 1, "default": 4 } }
  ]
}
```

```js [ui/swofty/addons/yourname.lap-alerts/main.js]
define([], function () {
    var std;
    var alerts = [];

    function Banner(props) {
        return std.h("div", { className: "la-banner la-" + props.name }, props.text);
    }

    function show(name, text) {
        alerts.push({ lap: std.race.session.lap, text: text });
        var banner = std.ui.mount("race.top", Banner, { name: name, text: text });
        std.after(std.options.seconds * 1000, function () { banner.remove(); });
    }

    return {
        load: function (s) {
            std = s;
            std.css("main.css");
            std.events.on("flag", function (e) { show(e.name, e.name.replace(/([a-z])([A-Z])/g, "$1 $2").toUpperCase()); });
            std.events.on("fastest-lap", function (e) { show("FastestLap", "FASTEST LAP " + e.driver.code); });
            std.log.info("lap alerts ready");
        },

        AlertsPage: function () {
            var h = std.h;
            return h("div", { className: "la-page" }, alerts.map(function (a, i) {
                return h("div", { key: i }, "Lap " + a.lap + "  " + a.text);
            }));
        },
    };
});
```

<!-- TODO(docs): written from STD.md before the std runtime exists (uicore: games/f1_manager_24/std/). Check the module shape (define([], ...) returning load and components), std.after, the area name race.top, the fastest-lap event's fields and the banner, and prove the example in game. -->

## The std object

```js
std.addon        // { id, name, version, author }
std.options      // the option values: the player's, else each option's default
std.log          // info, warn, error, debug
std.h            // the game's Preact h, with render guards
std.preact       // the game's Preact
std.css(path)    // adds a stylesheet from the addon's folder
std.url(path)    // the absolute URL of a file in the addon's folder
std.race         // the live race: see std.race
std.events       // what happens in the game: see std.events
std.ui           // interface that replaces nothing: see std.ui
std.menu         // the SWOFTY menu: see std.menu
std.game         // the escape hatch, unsupported: see below
```

- [`std.race`](./race): the session, the cars, the drivers and the teams.
- [`std.events`](./events): flags, laps, pit stops, screens.
- [`std.ui`](./ui): components in named areas.
- [`std.menu`](./menu): open and close the SWOFTY menu.

## When an addon fails

`load` throwing, a component throwing, or a promise `load` returns rejecting fails the addon. Swofty Std takes out everything it mounted, its replaced elements come back, and the error shows on its entry in the SWOFTY menu and in the launcher log. The game's views and every other addon go on.

A component made with `std.h` that throws while drawing logs the error and draws nothing. The game's Preact has no error boundaries: a component made with the game's own `h` that throws freezes the whole view until the game restarts. Make every element with `std.h`.

## The log

```js
std.log.info("banner shown", name);
std.log.warn("no leader yet");
std.log.error("draw failed", error);   // an Error logs its stack
std.log.debug({ lap: 12 });            // objects log as JSON
```

Each line carries the addon's id and goes to the SWOFTY menu's **Log** page and the Gameface console.

## std.game

`std.game` loads the game's own modules and sends and receives its engine events. It is unsupported: what it reaches can change with any game update, and nothing in it is checked or isolated. Anything an addon needs from it twice becomes a standard library feature instead: ask for it.

<!-- TODO(docs): std.game's members (today's api.game.require/peek/modules and api.engine.on/send) once the uicore lane settles them. -->
