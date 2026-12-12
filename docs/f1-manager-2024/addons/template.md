---
title: The template
description: templates/f1-manager-24-addon, a working F1 Manager 2024 UI addon to start from. A box in the race weekend view with the session, the lap and the race leader, and one option. Copy it, rename it, install it.
---

# The template

<!-- TODO(docs): written on Swofty Std from STD.md. The repository's template is still on the swofty/core api (load(api), options in swofty.json); when the uicore lane moves it to std (records first), switch the blocks below back to <<< includes and check the tree and every name. -->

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
├── swofty.json                                   id, name, version, compat.game f1_manager_24 and compat.std, the entry
├── registry/options.json                         one option record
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
  "description": "A starting point for an F1 Manager 2024 addon: a box in the race view with the session and the lap.",
  "license": "MIT",
  "compat": { "game": "f1_manager_24", "std": "^1" },
  "entry": "swofty/addons/example.weekend-box/main.js"
}
```

Change `id`, `name`, `author`, `description` and `entry`. See [swofty.json](./manifest).

## The records

```json [registry/options.json]
{
  "records": [
    {
      "registry": "option",
      "key": "show_leader",
      "data": { "type": "toggle", "label": "Show the leader", "description": "Show the race leader's name under the lap.", "default": true }
    }
  ]
}
```

Add records here, or in more files under `registry/`. See [Records and registries](/f1-manager-2024/std/).

## The entry module

```js [ui/swofty/addons/example.weekend-box/main.js]
define([], function () {
    var std;

    function leaderName() {
        var leader = std.race.cars.find(function (car) { return car.position === 1; });
        return leader ? leader.driver.name : null;
    }

    function Box() {
        var h = std.h;
        var s = std.race.session;
        var lap = s.lap === null ? "-" : s.totalLaps ? s.lap + " / " + s.totalLaps : String(s.lap);
        var leader = std.options.show_leader ? leaderName() : null;
        return h("div", { className: "weekend-box" },
            h("div", { className: "weekend-box-session" }, s.stage || "Race weekend"),
            h("div", { className: "weekend-box-lap" }, "Lap " + lap),
            leader ? h("div", { className: "weekend-box-leader" }, "Leader " + leader) : null);
    }

    return {
        load: function (s) {
            std = s;
            std.css("main.css");
            var box = std.ui.mount("race.top-right", Box);
            std.events.on("poll", function () { box.update({}); });
            std.events.on("session:start", function (e) { std.log.info(e.kind + " started"); });
        },
    };
});
```

- **`load`** runs once in every view of the game. See [load(std)](/f1-manager-2024/runtime/).
- **`std.race.cars`** has every car's position, driver and team. See [std.race](/f1-manager-2024/runtime/race).
- **`std.ui.mount`** puts the box in the top-right corner of the race view, and the `poll` handler draws it again. See [std.ui](/f1-manager-2024/runtime/ui).
- **`std.events.on("session:start")`** logs each session as it starts. See [std.events](/f1-manager-2024/runtime/events).

<<< @/../templates/f1-manager-24-addon/ui/swofty/addons/example.weekend-box/main.css{css} [ui/swofty/addons/example.weekend-box/main.css]

Gameface lays out with flexbox only. Sizes in `vh` follow the game's resolution. `F1Font`, `DisplayFont` and `ParagraphFont` are the game's fonts, and `--whiteColor` and `--f1Red` its colours. Add your own fonts with [`font`](/f1-manager-2024/registries/font) records.

## Rules

- Do everything in `load(std)`, in what it registers and in the components your records name. An error there fails only this addon: Swofty Std takes out what it mounted and shows the error on its entry in the SWOFTY menu.
- Never ship a stock game file. Hide or replace a stock element with a [`ui.element`](/f1-manager-2024/registries/ui-element) record, and an image with an [`image`](/f1-manager-2024/registries/image) record.
- Keep every file under `ui/swofty/addons/<id>/`. A file elsewhere under `ui/` replaces the game's own and clashes with any other addon that replaces it.
- Make every element with `std.h`, never the game's own `h`. A component made with `std.h` that throws logs the error and draws nothing. See [When an addon fails](/f1-manager-2024/runtime/#when-an-addon-fails).
