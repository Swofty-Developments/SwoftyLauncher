---
title: Your first addon
description: Hello Weekend, the example F1 Manager 2024 addon on Swofty Std. Records for its options and its SWOFTY menu page, and an entry module that draws a box in the race view with the session, the lap and the flag. Every file first, then what each part does.
---

# Your first addon

Hello Weekend puts a box in the race view with the session, the lap and the flag, draws its own fastest lap banner in place of the game's, and adds a **Hello** page to the **SWOFTY** menu with a button for it on the main menu. Its page, its button and its banner are records; its entry module draws them.

An F1 Manager 2024 addon is JSON, JavaScript and CSS. Nothing builds it.

<!-- TODO(docs): copied from the uicore lane's std example (games/f1_manager_24/examples/hello-weekend), uncommitted on 2026-12-12 ~23:00. When it is committed and merged, switch the blocks below back to <<< includes and check the prose. -->

## The files

```text
hello-weekend/
├── swofty.json
├── registry/
│   └── hello.json
└── ui/swofty/addons/swofty.hello-weekend/
    ├── main.js
    └── main.css
```

```json [swofty.json]
{
  "id": "swofty.hello-weekend",
  "name": "Hello Weekend",
  "version": "0.2.0",
  "author": "Swofty",
  "description": "The Swofty Std example: a box in the race weekend view with the session, the lap and the flag, its own fastest lap banner in place of the game's, and a page in the SWOFTY menu with a button for it on the main menu.",
  "license": "MIT",
  "kind": [
    "ui"
  ],
  "compat": {
    "game": "f1_manager_24",
    "std": "^1"
  },
  "entry": "swofty/addons/swofty.hello-weekend/main.js",
  "options": [
    {
      "id": "corner",
      "type": "choice",
      "label": "Corner",
      "description": "Where the box sits in the race weekend view.",
      "values": [
        {
          "value": "top-right",
          "label": "Top right"
        },
        {
          "value": "top-left",
          "label": "Top left"
        },
        {
          "value": "bottom-left",
          "label": "Bottom left"
        },
        {
          "value": "bottom-right",
          "label": "Bottom right"
        }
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

```json [registry/hello.json]
{
  "records": [
    {
      "registry": "menu.page",
      "key": "hello",
      "data": {
        "title": "Hello",
        "component": "HelloPage"
      }
    },
    {
      "registry": "menu.entry",
      "key": "hello",
      "data": {
        "label": "Hello",
        "opens": "hello"
      }
    },
    {
      "registry": "ui.element",
      "key": "race.fastest_lap",
      "data": {
        "mode": "replace",
        "component": "FastestLapBanner"
      }
    }
  ]
}
```

```js [ui/swofty/addons/swofty.hello-weekend/main.js]
define(["require", "exports"], function (require, exports) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const CORNERS = ["top-right", "top-left", "bottom-left", "bottom-right"];
    const SESSIONS = {
        "practice": "Practice",
        "qualifying": "Qualifying",
        "sprint-qualifying": "Sprint Qualifying",
        "sprint": "Sprint",
        "race": "Race",
    };
    const stats = { laps: 0, lastFlag: "none" };

    function lapTime(seconds) {
        if (typeof seconds !== "number")
            return "-";
        const m = Math.floor(seconds / 60);
        const s = seconds - m * 60;
        return m + ":" + (s < 10 ? "0" : "") + s.toFixed(3);
    }

    function lapLabel(session) {
        if (session.lap === null)
            return "-";
        return session.totalLaps ? session.lap + " / " + session.totalLaps : String(session.lap);
    }

    function WeekendBox(props) {
        const std = props.std;
        const h = std.h;
        const s = std.race.session;
        return h("div", { className: "hello-weekend" },
            h("div", { className: "hello-weekend-title" }, "HELLO WEEKEND"),
            h("div", { className: "hello-weekend-row" },
                h("span", null, SESSIONS[s.kind] || s.stageName || "Race weekend"),
                h("span", { className: "hello-weekend-value" }, "Lap " + lapLabel(s))),
            props.showFlag ? h("div", { className: "hello-weekend-flag hello-weekend-flag-" + s.flag.name }, s.flag.name) : null);
    }

    function FastestLapBanner(props) {
        const std = props.std;
        const h = std.h;
        const fastest = std.race.session.fastestLap;
        if (!fastest)
            return null;
        const driver = std.race.driver(fastest.driverId);
        const team = driver ? std.race.team(driver.teamId) : null;
        return h("div", { className: "hello-fastest", style: { borderLeftColor: team ? team.colour : undefined } },
            h("div", { className: "hello-fastest-title" }, "FASTEST LAP"),
            h("div", { className: "hello-fastest-row" },
                h("span", { className: "hello-fastest-driver" }, driver ? (driver.lastName || driver.code || "") : ""),
                h("span", { className: "hello-fastest-time" }, lapTime(fastest.time))));
    }

    function HelloPage(props) {
        const std = props.std;
        const h = std.h;
        const leader = std.race.leader();
        return h("div", { className: "hello-weekend-page" },
            h("div", { className: "hello-weekend-page-title" }, "Hello from " + std.addon.name + " " + std.addon.version),
            h("div", null, "Box corner: " + std.option("corner", "top-right") + ", flag " + (std.option("show_flag", true) ? "shown" : "hidden") + "."),
            h("div", null, stats.laps + " laps completed by all cars since the view loaded; last flag " + stats.lastFlag + "."),
            leader && leader.driver ? h("div", null, "Leading: " + leader.driver.fullName) : null);
    }

    exports.WeekendBox = WeekendBox;
    exports.FastestLapBanner = FastestLapBanner;
    exports.HelloPage = HelloPage;

    exports.load = function (std) {
        const corner = CORNERS.indexOf(std.option("corner")) >= 0 ? std.option("corner") : "top-right";
        std.css("main.css");
        std.ui.mount("weekend." + corner, WeekendBox, { showFlag: std.option("show_flag", true) !== false });
        std.events.on("lap", () => { stats.laps++; });
        std.events.on("flag", (e) => {
            stats.lastFlag = e.name;
            std.log.info("flag " + e.previous + " -> " + e.name);
        });
        std.events.on("session:start", (e) => std.log.info("session " + e.name + " (" + e.kind + ") started"));
        std.log.info("loaded in " + std.screen.view + ", box in weekend." + corner);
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

.hello-weekend-flag-yellow,
.hello-weekend-flag-safety-car,
.hello-weekend-flag-safety-car-ending,
.hello-weekend-flag-vsc,
.hello-weekend-flag-vsc-ending {
    color: #ffd400;
}

.hello-weekend-flag-red {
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

.hello-fastest {
    display: flex;
    flex-direction: column;
    padding: 1vh 1.6vh;
    background-color: rgba(14, 16, 24, 0.92);
    border-left: 0.6vh solid #a020f0;
    font-family: F1Font, sans-serif;
    color: var(--whiteColor, #ffffff);
}

.hello-fastest-title {
    font-family: DisplayFont, F1Font, sans-serif;
    font-size: 1.3vh;
    letter-spacing: 0.2vh;
    color: #c77dff;
}

.hello-fastest-row {
    display: flex;
    flex-direction: row;
    justify-content: space-between;
    font-size: 2vh;
}

.hello-fastest-time {
    margin-left: 2vh;
}
```

## Install and play

```sh
swofty --game f1_manager_24 addons install games/f1_manager_24/examples/hello-weekend
swofty --game f1_manager_24 play
```

**Play** in the launcher, with F1 Manager 2024 picked, does the same. Start a race weekend: the box sits in the top-right corner of the race view.

```text
HELLO WEEKEND
Race                 Lap 12 / 57
yellow
```

A new fastest lap shows the addon's banner, with the driver and the time, where the game's was.

**HELLO** on the main menu, next to **SWOFTY**, opens the **SWOFTY** menu on the **Hello** page:

```text
Hello from Hello Weekend 0.2.0
Box corner: top-right, flag shown.
0 laps completed by all cars since the view loaded; last flag none.
```

**Log** has the addon's lines, tagged with its id:

```text [Log]
21:45:03.120 INFO core: Swofty Std 1.0.0 (core 0.2.0) starting in RaceWeekend (js/../swofty/)
21:45:03.410 INFO core: 1 addon(s) in the registry, 0 custom track(s)
21:45:03.452 INFO swofty.hello-weekend: loaded in RaceWeekend, box in weekend.top-right
21:45:03.452 INFO core: loaded swofty.hello-weekend 0.2.0 in 38 ms
21:45:04.880 INFO core: ready: 1 loaded, 0 failed
21:46:10.002 INFO swofty.hello-weekend: session Race (race) started
21:52:41.317 INFO swofty.hello-weekend: flag none -> yellow
```

<!-- TODO(docs): replace the Log block and the box text with the real ones from the uicore lane's in-game proof. -->

## What each part does

- **`swofty.json`** names the addon and its entry module, asks for Swofty Std 1 in `compat.std`, and lists two options the player sets in the Library. See [swofty.json](./manifest) and [`option`](/f1-manager-2024/registries/option).
- **`registry/hello.json`** holds three records: a [`menu.page`](/f1-manager-2024/registries/menu-page) for the **Hello** page, a [`menu.entry`](/f1-manager-2024/registries/menu-entry) for its button, and a [`ui.element`](/f1-manager-2024/registries/ui-element) that replaces the game's fastest lap banner, `race.fastest_lap`. See [Records and registries](/f1-manager-2024/std/).
- **`main.js`** is an AMD module that exports `load` and the components the records name, `HelloPage` and `FastestLapBanner`. Swofty Std calls `load` once in every view of the game: the main menu, the team hub and the race weekend are separate pages. See [load(std)](/f1-manager-2024/runtime/).
- Every component gets `props.std`. Components the records name and mounted ones draw again four times a second.
- **`std.option`** reads an option: the player's value, or the default.
- **`std.css`** adds `main.css` from the addon's folder, and **`std.ui.mount`** puts the box in a corner of the race weekend view. See [std.ui](/f1-manager-2024/runtime/ui).
- **`std.race`** is the live race: the session's kind, lap, flag and fastest lap, and the drivers and teams. See [std.race](/f1-manager-2024/runtime/race).
- **`std.events.on`** listens to `lap`, `flag` and `session:start`. See [std.events](/f1-manager-2024/runtime/events).
- **`std.log`** writes to the **Log** page, tagged `swofty.hello-weekend`.

## Sharing it

Zip the addon folder, with `swofty.json` at the root of the zip. **Install addon…** in the Library takes the zip.
