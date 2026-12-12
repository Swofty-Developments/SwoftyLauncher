---
title: Your first addon
description: Hello Weekend, the example F1 Manager 2024 addon. A box in the race weekend view with the session, the lap and the flag, two options and a page in the SWOFTY menu. Every file first, then what each part does.
---

# Your first addon

Hello Weekend puts a box in the race weekend view with the session, the lap and the flag, and adds a **Hello** page to the **SWOFTY** menu. It is `games/f1_manager_24/examples/hello-weekend` in the repository.

An F1 Manager 2024 UI addon is plain JavaScript and CSS. Nothing builds it.

<!-- TODO(docs): switch the three blocks below to <<< includes of games/f1_manager_24/examples/hello-weekend/ once the uicore lane is merged into feat/f1-manager-24. -->

## The files

```text
hello-weekend/
├── swofty.json
└── ui/swofty/addons/swofty.hello-weekend/
    ├── main.js
    └── main.css
```

```json [swofty.json]
{
  "id": "swofty.hello-weekend",
  "name": "Hello Weekend",
  "version": "0.1.0",
  "author": "Swofty",
  "description": "A small box in the race weekend view with the session, the lap and the flag, and a page in the SWOFTY menu. The example the core's tests load.",
  "license": "MIT",
  "kind": ["ui"],
  "compat": { "game": "f1_manager_24", "core": ">=0.1.0" },
  "entry": "swofty/addons/swofty.hello-weekend/main.js",
  "options": [
    {
      "id": "corner",
      "type": "choice",
      "label": "Corner",
      "description": "Where the box sits in the race weekend view.",
      "values": [
        { "value": "top-right", "label": "Top right" },
        { "value": "top-left", "label": "Top left" },
        { "value": "bottom-left", "label": "Bottom left" },
        { "value": "bottom-right", "label": "Bottom right" }
      ],
      "default": "top-right"
    },
    {
      "id": "show_flag",
      "type": "toggle",
      "label": "Show the flag",
      "description": "Show the current flag under the lap.",
      "default": true
    }
  ]
}
```

```js [ui/swofty/addons/swofty.hello-weekend/main.js]
define(["require", "exports"], function (require, exports) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const CORNERS = ["top-right", "top-left", "bottom-left", "bottom-right"];

    function sessionLabel(session) {
        switch (session.kind) {
            case "practice": return "Practice";
            case "qualifying": return "Qualifying";
            case "sprint-qualifying": return "Sprint Qualifying";
            case "sprint": return "Sprint";
            case "race": return "Race";
            default: return session.stageName || "Race weekend";
        }
    }

    function lapLabel(session) {
        if (session.lap === null)
            return "-";
        return session.totalLaps ? session.lap + " / " + session.totalLaps : String(session.lap);
    }

    exports.load = function (api) {
        const h = api.h;
        const corner = CORNERS.indexOf(api.option("corner")) >= 0 ? api.option("corner") : "top-right";
        const showFlag = api.option("show_flag", true) !== false;
        let laps = 0;
        let lastFlag = "None";

        api.css("main.css");

        const box = () => {
            const s = api.session;
            return h("div", { className: "hello-weekend" },
                h("div", { className: "hello-weekend-title" }, "HELLO WEEKEND"),
                h("div", { className: "hello-weekend-row" },
                    h("span", { className: "hello-weekend-label" }, sessionLabel(s)),
                    h("span", { className: "hello-weekend-value" }, "Lap " + lapLabel(s))),
                showFlag ? h("div", { className: "hello-weekend-flag hello-weekend-flag-" + s.flagName }, s.flagName) : null);
        };
        api.slots.mount("weekend." + corner, () => api.ui.ticker(250, box));

        api.on("lap", () => { laps++; });
        api.on("flag", (e) => {
            lastFlag = e.name;
            api.log.info("flag " + e.previousName + " -> " + e.name);
        });
        api.on("session:start", (e) => api.log.info("session " + e.name + " (" + e.kind + ") started"));

        api.menu.addPage({
            id: "hello",
            title: "Hello",
            render: () => h("div", { className: "hello-weekend-page" },
                h("div", { className: "hello-weekend-page-title" }, "Hello from " + api.addon.name + " " + api.addon.version),
                h("div", null, "Box corner: " + corner + ", flag " + (showFlag ? "shown" : "hidden") + "."),
                h("div", null, laps + " laps completed by all cars since the view loaded; last flag " + lastFlag + ".")),
        });

        api.log.info("loaded in " + api.screen.view + ", box in weekend." + corner);
    };
});
```

```css [ui/swofty/addons/swofty.hello-weekend/main.css]
.hello-weekend {
    display: flex;
    flex-direction: column;
    min-width: 26vh;
    padding: 1.2vh 1.6vh;
    margin-top: 8vh;
    background-color: rgba(14, 16, 24, 0.86);
    border-left: 0.4vh solid var(--f1Red, #e10600);
    font-family: F1Font, sans-serif;
    color: var(--whiteColor, #ffffff);
}

.hello-weekend-title {
    font-family: DisplayFont, F1Font, sans-serif;
    font-size: 1.4vh;
    letter-spacing: 0.2vh;
    color: rgba(255, 255, 255, 0.6);
    margin-bottom: 0.6vh;
}

.hello-weekend-row {
    display: flex;
    flex-direction: row;
    justify-content: space-between;
    font-size: 1.9vh;
}

.hello-weekend-value {
    margin-left: 2vh;
}

.hello-weekend-flag {
    margin-top: 0.6vh;
    font-size: 1.5vh;
    color: rgba(255, 255, 255, 0.8);
}

.hello-weekend-flag-YellowFlag,
.hello-weekend-flag-SafetyCarStart,
.hello-weekend-flag-SafetyCarEndingSoon,
.hello-weekend-flag-VirtualSafetyCarStart,
.hello-weekend-flag-VirtualSafetyCarEndingSoon {
    color: #ffd400;
}

.hello-weekend-flag-RedFlag {
    color: #ff3b30;
}

.hello-weekend-page {
    display: flex;
    flex-direction: column;
    font-size: 1.9vh;
    color: rgba(255, 255, 255, 0.85);
}

.hello-weekend-page-title {
    font-size: 2.4vh;
    color: var(--whiteColor, #ffffff);
    margin-bottom: 1.2vh;
}
```

## Install and play

```sh
swofty --game f1_manager_24 addons install games/f1_manager_24/examples/hello-weekend
swofty --game f1_manager_24 play
```

**Play** in the launcher, with F1 Manager 2024 picked, does the same. Start a race weekend: the box sits in the top-right corner of the session view.

```text
HELLO WEEKEND
Race                 Lap 12 / 57
YellowFlag
```

**SWOFTY** on the main menu opens the **SWOFTY** menu. **Hello** has:

```text
Hello from Hello Weekend 0.1.0
Box corner: top-right, flag shown.
0 laps completed by all cars since the view loaded; last flag None.
```

**Log** has the addon's lines, tagged with its id:

```text [Log]
21:45:03.120 INFO core: Swofty Core 0.1.0 starting in RaceWeekend (js/../swofty/)
21:45:03.410 INFO core: 1 addon(s) in the registry, 0 custom track(s)
21:45:03.452 INFO swofty.hello-weekend: loaded in RaceWeekend, box in weekend.top-right
21:45:03.452 INFO core: loaded swofty.hello-weekend 0.1.0 in 38 ms
21:45:04.880 INFO core: ready: 1 loaded, 0 failed
21:46:10.002 INFO swofty.hello-weekend: session Race (race) started
21:52:41.317 INFO swofty.hello-weekend: flag None -> YellowFlag
```

<!-- TODO(docs): replace the Log block and the box text with the real ones from the uicore lane's in-game proof. -->

## What each part does

- **`swofty.json`** names the addon, its kind `ui` and its entry module. `compat.game` is `"f1_manager_24"`. See [swofty.json](./manifest).
- **`ui/`** is laid over the game's `UIGameface/` folder. The addon's own files are in `ui/swofty/addons/<id>/`. See [How the core loads](/f1-manager-2024/core).
- **`main.js`** is an AMD module that exports `load(api)`. Swofty Core calls it once in every view of the game: the main menu, the team hub and the race weekend are separate pages. See [load(api)](/f1-manager-2024/api/).
- **`api.option`** reads the options the player set in the Library, or their defaults.
- **`api.css`** adds `main.css` from the addon's folder. See [Slots and styles](/f1-manager-2024/api/slots).
- **`api.slots.mount`** puts the box in a corner of the race weekend view, and **`api.ui.ticker`** draws it again every 250 ms. See [Slots and styles](/f1-manager-2024/api/slots).
- **`api.session`** is the live session: its kind, the lap, the flag. See [Data and session](/f1-manager-2024/api/data).
- **`api.on`** listens to `lap`, `flag` and `session:start`. See [Events](/f1-manager-2024/api/events).
- **`api.menu.addPage`** adds **Hello** to the **SWOFTY** menu. See [The SWOFTY menu](/f1-manager-2024/api/menu).
- **`api.log`** writes to the **Log** page, tagged `swofty.hello-weekend`.

## Sharing it

Zip the addon folder, with `swofty.json` at the root of the zip. **Install addon…** in the Library takes the zip.
