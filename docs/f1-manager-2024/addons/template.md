---
title: The template
description: templates/f1-manager-24-addon, a working F1 Manager 2024 UI addon to start from. A box in the race weekend view with the session, the lap and the race leader, and one option. Copy it, rename it, install it.
---

# The template

`templates/f1-manager-24-addon` in the repository is a working F1 Manager 2024 UI addon. Copy it, rename it, then install it:

```sh
cp -r templates/f1-manager-24-addon ~/race-clock && cd ~/race-clock
mv ui/swofty/addons/example.weekend-box ui/swofty/addons/yourname.race-clock
# swofty.json: "id": "yourname.race-clock", "name": "Race Clock",
#              "entry": "swofty/addons/yourname.race-clock/main.js"
swofty --game f1_manager_24 addons install .
```

The id, the folder under `ui/swofty/addons/` and `entry` all carry the addon's id. The template is MIT-licensed; your addon can use any licence.

```text
templates/f1-manager-24-addon/
├── swofty.json                                   id, name, version, compat.game f1_manager_24 with the core range, kind ui, the entry, one option
├── ui/swofty/addons/example.weekend-box/
│   ├── main.js                                   the entry module
│   └── main.css                                  its styles
├── README.md                                     install steps and rules
└── LICENSE                                       MIT
```

<!-- TODO(docs): switch the blocks below to <<< includes of templates/f1-manager-24-addon/ once the uicore lane is merged into feat/f1-manager-24. -->

## swofty.json

```json [swofty.json]
{
  "id": "example.weekend-box",
  "name": "Weekend Box",
  "version": "0.1.0",
  "author": "Your Name",
  "description": "A starting point for an F1 Manager 2024 addon: a box in the race weekend view with the session and the lap.",
  "license": "MIT",
  "kind": ["ui"],
  "compat": { "game": "f1_manager_24", "core": ">=0.1.0" },
  "entry": "swofty/addons/example.weekend-box/main.js",
  "options": [
    {
      "id": "show_leader",
      "type": "toggle",
      "label": "Show the leader",
      "description": "Show the race leader's name under the lap.",
      "default": true
    }
  ]
}
```

Change `id`, `name`, `author`, `description` and `entry`. See [swofty.json](./manifest).

## The entry module

```js [ui/swofty/addons/example.weekend-box/main.js]
define(["require", "exports"], function (require, exports) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    function leaderName(api) {
        const leader = api.session.cars.find((car) => car.position === 1);
        if (!leader)
            return null;
        return api.data.get(["DriverData", String(leader.driverId)], "driverLastName", null);
    }

    exports.load = function (api) {
        const h = api.h;
        const showLeader = api.option("show_leader", true);

        api.css("main.css");

        const render = () => {
            const s = api.session;
            const lap = s.lap === null ? "-" : s.totalLaps ? s.lap + " / " + s.totalLaps : String(s.lap);
            const leader = showLeader ? leaderName(api) : null;
            return h("div", { className: "weekend-box" },
                h("div", { className: "weekend-box-session" }, s.stageName || "Race weekend"),
                h("div", { className: "weekend-box-lap" }, "Lap " + lap),
                leader ? h("div", { className: "weekend-box-leader" }, "Leader " + leader) : null);
        };

        api.slots.mount("weekend.top-right", () => api.ui.ticker(500, render));
        api.on("session:start", (e) => api.log.info(e.name + " started"));
    };
});
```

- **`load`** runs once in every view of the game. See [load(api)](/f1-manager-2024/api/).
- **`api.session.cars`** has every car's position and driver. **`api.data.get`** reads the leader's last name from the game's `DriverData`. See [Data and session](/f1-manager-2024/api/data).
- **`api.slots.mount`** puts the box in the top-right corner of the race weekend view, drawn again every 500 ms. See [Slots and styles](/f1-manager-2024/api/slots).
- **`api.on("session:start")`** logs each session as it starts. See [Events](/f1-manager-2024/api/events).

```css [ui/swofty/addons/example.weekend-box/main.css]
.weekend-box {
    display: flex;
    flex-direction: column;
    padding: 1.2vh 1.6vh;
    margin-top: 8vh;
    background-color: rgba(14, 16, 24, 0.86);
    border-left: 0.4vh solid var(--f1Red, #e10600);
    font-family: F1Font, sans-serif;
    color: var(--whiteColor, #ffffff);
}

.weekend-box-session {
    font-size: 1.4vh;
    text-transform: uppercase;
    color: rgba(255, 255, 255, 0.6);
}

.weekend-box-lap {
    font-size: 2.2vh;
}

.weekend-box-leader {
    font-size: 1.6vh;
    color: rgba(255, 255, 255, 0.8);
}
```

Gameface lays out with flexbox only. Sizes in `vh` follow the game's resolution. `F1Font`, `DisplayFont` and `ParagraphFont` are the game's fonts, and `--whiteColor` and `--f1Red` its colours.

## Rules

- Do everything in `load(api)` or in what it registers. An error there fails only this addon: Swofty Core removes its slots, styles, hide rules, menu pages, listeners and timers, and the **SWOFTY** menu lists it as failed.
- Never ship a stock game file. Hide the stock element with `api.hide(selector)` and mount your own.
- Keep every file under `ui/swofty/addons/<id>/`. A file elsewhere under `ui/` replaces the game's own and clashes with any other addon that replaces it.
- Make every element with `api.h`.
