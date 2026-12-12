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

## swofty.json

<<< @/../templates/f1-manager-24-addon/swofty.json{json} [swofty.json]

Change `id`, `name`, `author`, `description` and `entry`. See [swofty.json](./manifest).

## The entry module

<<< @/../templates/f1-manager-24-addon/ui/swofty/addons/example.weekend-box/main.js{js} [ui/swofty/addons/example.weekend-box/main.js]

- **`load`** runs once in every view of the game. See [load(api)](/f1-manager-2024/api/).
- **`api.session.cars`** has every car's position and driver. **`api.data.get`** reads the leader's last name from the game's `DriverData`. See [Data and session](/f1-manager-2024/api/data).
- **`api.slots.mount`** puts the box in the top-right corner of the race weekend view, drawn again every 500 ms. See [Slots and styles](/f1-manager-2024/api/slots).
- **`api.on("session:start")`** logs each session as it starts. See [Events](/f1-manager-2024/api/events).

<<< @/../templates/f1-manager-24-addon/ui/swofty/addons/example.weekend-box/main.css{css} [ui/swofty/addons/example.weekend-box/main.css]

Gameface lays out with flexbox only. Sizes in `vh` follow the game's resolution. `F1Font`, `DisplayFont` and `ParagraphFont` are the game's fonts, and `--whiteColor` and `--f1Red` its colours. Add your own fonts with [`api.fonts.register`](/f1-manager-2024/api/slots#fonts).

## Rules

- Do everything in `load(api)` or in what it registers. An error there fails only this addon: Swofty Core removes its slots, styles, hide rules, menu pages, listeners and timers, and the **SWOFTY** menu lists it as failed.
- Never ship a stock game file. Hide the stock element with `api.hide(selector)` and mount your own.
- Keep every file under `ui/swofty/addons/<id>/`. A file elsewhere under `ui/` replaces the game's own and clashes with any other addon that replaces it.
- Make every element with `api.h`, never the game's own `preact.h`. A component made with `api.h` that throws logs the error and renders nothing. See [Never throw while rendering](/f1-manager-2024/api/#never-throw-while-rendering).
