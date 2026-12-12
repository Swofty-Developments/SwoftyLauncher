---
title: The template
description: templates/f1-manager-24-addon, a working F1 Manager 2024 addon on Swofty Std to start from. Its own lap counter in place of the game's, with the race leader, and one option. Copy it, rename it, install it.
---

# The template

<!-- TODO(docs): copied from the uicore lane's std template (templates/f1-manager-24-addon), uncommitted on 2026-12-12 ~23:00. When it is committed and merged, switch the blocks below back to <<< includes and check the tree and the prose. -->

`templates/f1-manager-24-addon` in the repository is a working F1 Manager 2024 addon. It replaces the race view's lap counter with its own, with the race leader under the lap. Copy it, rename it, then install it:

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
├── swofty.json                                   id, name, version, compat.game f1_manager_24 and compat.std, the entry
├── registry/records.json                         a ui.element record and an option record
├── ui/swofty/addons/example.weekend-box/
│   ├── main.js                                   the entry module
│   └── main.css                                  its styles
├── README.md                                     install steps and rules
└── LICENSE                                       MIT
```

## swofty.json

```json [swofty.json]
{
  "id": "example.weekend-box",
  "name": "Weekend Box",
  "version": "0.1.0",
  "author": "Your Name",
  "description": "A starting point for an F1 Manager 2024 addon on Swofty Std: its own lap counter, with the race leader, in place of the game's.",
  "license": "MIT",
  "kind": [
    "ui"
  ],
  "compat": {
    "game": "f1_manager_24",
    "std": "^1"
  },
  "entry": "swofty/addons/example.weekend-box/main.js"
}
```

Change `id`, `name`, `author`, `description` and `entry`. See [swofty.json](./manifest).

## The records

```json [registry/records.json]
{
  "records": [
    {
      "registry": "ui.element",
      "key": "race.lap_counter",
      "data": {
        "mode": "replace",
        "component": "LapCounter"
      }
    },
    {
      "registry": "option",
      "key": "show_leader",
      "data": {
        "type": "toggle",
        "label": "Show the leader",
        "description": "Show the race leader's name under the lap.",
        "default": true
      }
    }
  ]
}
```

The [`ui.element`](/f1-manager-2024/registries/ui-element) record replaces `race.lap_counter` with the module's `LapCounter`. The [`option`](/f1-manager-2024/registries/option) record is the template's one option. Add records here, or in more files under `registry/`. See [Records and registries](/f1-manager-2024/std/).

## The entry module

```js [ui/swofty/addons/example.weekend-box/main.js]
define(["require", "exports"], function (require, exports) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    function clock(seconds) {
        if (typeof seconds !== "number")
            return "-";
        const m = Math.floor(seconds / 60);
        const s = Math.floor(seconds - m * 60);
        return m + ":" + (s < 10 ? "0" : "") + s;
    }

    function LapCounter(props) {
        const std = props.std;
        const h = std.h;
        const s = std.race.session;
        const racing = s.kind === "race" || s.kind === "sprint";
        const main = racing
            ? "LAP " + (s.lap === null ? "-" : s.lap) + (s.totalLaps ? " / " + s.totalLaps : "")
            : clock(s.timeRemaining);
        const leader = std.option("show_leader", true) ? std.race.leader() : null;
        return h("div", { className: "weekend-box" },
            h("div", { className: "weekend-box-session" }, s.stageName || "Race weekend"),
            h("div", { className: "weekend-box-lap" }, main),
            leader && leader.driver ? h("div", { className: "weekend-box-leader", style: { borderLeftColor: leader.team ? leader.team.colour : undefined } }, "P1 " + leader.driver.lastName) : null);
    }

    exports.LapCounter = LapCounter;

    exports.load = function (std) {
        std.css("main.css");
        std.events.on("session:start", (e) => std.log.info(e.name + " started"));
    };
});
```

- **`LapCounter`** draws in the stock lap counter's place, four times a second. It gets `props.std`. See [ui.element](/f1-manager-2024/registries/ui-element).
- **`std.race.session`** is the live session: its kind, lap and time left. **`std.race.leader()`** is the car in first place, with its driver and team. See [std.race](/f1-manager-2024/runtime/race).
- **`std.option("show_leader", true)`** reads the option: the player's value, or the default.
- **`load`** runs once in every view of the game: it adds the styles and logs each session as it starts. See [load(std)](/f1-manager-2024/runtime/) and [std.events](/f1-manager-2024/runtime/events).

```css [ui/swofty/addons/example.weekend-box/main.css]
.weekend-box {
    display: flex;
    flex-direction: column;
    padding: 1.2vh 1.6vh;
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
    padding-left: 0.8vh;
    border-left: 0.4vh solid transparent;
    color: rgba(255, 255, 255, 0.8);
}
```

Gameface lays out with flexbox only. Sizes in `vh` follow the game's resolution. `F1Font`, `DisplayFont` and `ParagraphFont` are the game's fonts, and `--whiteColor` and `--f1Red` its colours. Add your own fonts with [`font`](/f1-manager-2024/registries/font) records.

## Rules

- Do everything in `load(std)`, in what it registers and in the components your records name. An error there fails only this addon: Swofty Std takes out what it mounted and shows the error on its entry in the SWOFTY menu.
- Never ship a stock game file. Hide or replace a stock element with a [`ui.element`](/f1-manager-2024/registries/ui-element) record, and an image with an [`image`](/f1-manager-2024/registries/image) record.
- Keep every file under `ui/swofty/addons/<id>/`. A file elsewhere under `ui/` replaces the game's own and clashes with any other addon that replaces it.
- Make every element with `std.h`, never the game's own `h`. A component made with `std.h` that throws logs the error and draws nothing. See [When an addon fails](/f1-manager-2024/runtime/#when-an-addon-fails).
