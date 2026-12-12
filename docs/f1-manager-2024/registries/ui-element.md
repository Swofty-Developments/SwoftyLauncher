---
title: ui.element
description: A ui.element record hides a named stock element of F1 Manager 2024's interface, or replaces it with a component from the addon. Swofty Std knows where each element is and how to hide it.
---

# ui.element

A `ui.element` record hides a stock element of the game's interface, or replaces it with a component of the addon. Its key is the element's id from the [catalogue](/f1-manager-2024/catalogues/elements), such as `race.timing_tower`. Swofty Std knows on which screen each element is, how to find it, how to hide it and where to draw its replacement.

Broadcast Tower replaces the timing tower with its own and hides the team radio:

```text
yourname.broadcast-tower/
├── swofty.json
├── registry/
│   └── elements.json
└── ui/swofty/addons/yourname.broadcast-tower/
    ├── main.js
    └── main.css
```

```json [swofty.json]
{
  "id": "yourname.broadcast-tower",
  "name": "Broadcast Tower",
  "version": "1.0.0",
  "author": "Your Name",
  "description": "A TV-style timing tower in the race view.",
  "compat": { "game": "f1_manager_24", "std": "^1" },
  "entry": "swofty/addons/yourname.broadcast-tower/main.js"
}
```

```json [registry/elements.json]
{
  "records": [
    { "registry": "ui.element", "key": "race.timing_tower", "data": { "mode": "replace", "component": "TimingTower" } },
    { "registry": "ui.element", "key": "race.team_radio", "data": { "mode": "hide" } }
  ]
}
```

```js [ui/swofty/addons/yourname.broadcast-tower/main.js]
define([], function () {
    var std;

    function gapText(car) {
        if (car.position === 1)
            return "Leader";
        return car.interval === null ? "" : "+" + car.interval.toFixed(1);
    }

    return {
        load: function (s) {
            std = s;
            std.css("main.css");
        },

        TimingTower: function (props) {
            var h = std.h;
            var cars = std.race.cars.slice().sort(function (a, b) { return a.position - b.position; });
            return h("div", { className: "bt-tower" },
                h("div", { className: "bt-lap" }, "LAP " + std.race.session.lap + "/" + std.race.session.totalLaps),
                cars.map(function (car) {
                    return h("div", { key: car.driver.id, className: "bt-row" + (car.inPit ? " bt-pit" : "") },
                        h("span", { className: "bt-pos" }, car.position),
                        h("span", { className: "bt-team", style: { backgroundColor: car.team.colour } }),
                        h("span", { className: "bt-code" }, car.driver.code),
                        h("span", { className: "bt-gap" }, car.inPit ? "PIT" : gapText(car)));
                }));
        },
    };
});
```

```css [ui/swofty/addons/yourname.broadcast-tower/main.css]
.bt-tower { display: flex; flex-direction: column; width: 22vh; background-color: rgba(10, 10, 20, 0.85); font-family: F1Font; color: var(--whiteColor); }
.bt-lap { padding: 0.6vh 1vh; font-size: 1.4vh; }
.bt-row { display: flex; flex-direction: row; align-items: center; height: 2.6vh; padding: 0 1vh; font-size: 1.5vh; }
.bt-pit { opacity: 0.6; }
.bt-pos { width: 2.4vh; }
.bt-team { width: 0.4vh; height: 1.8vh; margin-right: 0.8vh; }
.bt-code { flex: 1; }
.bt-gap { font-size: 1.3vh; }
```

<!-- TODO(docs): the record fields are from STD.md. The component's props (props.std, props.data), how often a replacement draws again, the std.race car fields used here (driver.id, driver.code, team.colour, interval) and where the replacement sits are the uicore lane's to settle; check them, and prove the example in game. -->

## Fields

- **`mode`**: `"hide"` or `"replace"`.
- **`component`**: with `replace`, the name of a component the addon's entry module exports. Swofty Std draws it where the stock element was, with `props.std` and `props.data`.
- **`priority`**: on the record, for [conflicts](/f1-manager-2024/std/conflicts).

One addon replaces an element: two replacements of one element are a [conflict](/f1-manager-2024/std/conflicts). Any number of addons hide it. A component that throws is taken out, the stock element comes back, and the SWOFTY menu shows the error on the addon.

For interface that replaces nothing, such as a new panel, use [`std.ui.mount`](/f1-manager-2024/runtime/ui).
