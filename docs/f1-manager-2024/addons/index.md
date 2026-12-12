---
title: Your first addon
description: Hello Weekend, the example F1 Manager 2024 addon on Swofty Std. Records for its options and its SWOFTY menu page, and an entry module that draws a box in the race view with the session, the lap and the flag. Every file first, then what each part does.
---

# Your first addon

Hello Weekend puts a box in the race view with the session, the lap and the flag, and adds a **Hello** page to the **SWOFTY** menu. Its options and its page are records; its entry module draws the box.

An F1 Manager 2024 addon is JSON, JavaScript and CSS. Nothing builds it.

<!-- TODO(docs): written on Swofty Std from STD.md. The repository's example (games/f1_manager_24/examples/hello-weekend) is still on the swofty/core api (load(api)); when the uicore lane moves it to std, switch the blocks below back to <<< includes of it and check every name. -->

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
  "version": "0.1.0",
  "author": "Swofty",
  "description": "A small box in the race view with the session, the lap and the flag, and a page in the SWOFTY menu.",
  "license": "MIT",
  "compat": { "game": "f1_manager_24", "std": "^1" },
  "entry": "swofty/addons/swofty.hello-weekend/main.js"
}
```

```json [registry/hello.json]
{
  "records": [
    {
      "registry": "option",
      "key": "corner",
      "data": {
        "type": "choice",
        "label": "Corner",
        "description": "Where the box sits in the race view.",
        "values": [
          { "value": "top-right", "label": "Top right" },
          { "value": "top-left", "label": "Top left" },
          { "value": "bottom-left", "label": "Bottom left" },
          { "value": "bottom-right", "label": "Bottom right" }
        ],
        "default": "top-right"
      }
    },
    {
      "registry": "option",
      "key": "show_flag",
      "data": { "type": "toggle", "label": "Show the flag", "description": "Show the current flag under the lap.", "default": true }
    },
    { "registry": "menu.page", "key": "hello", "data": { "title": "Hello", "component": "HelloPage" } }
  ]
}
```

```js [ui/swofty/addons/swofty.hello-weekend/main.js]
define([], function () {
    var std;
    var laps = 0;
    var lastFlag = "None";

    function sessionLabel(s) {
        switch (s.kind) {
            case "practice": return "Practice";
            case "qualifying": return "Qualifying";
            case "sprint-qualifying": return "Sprint Qualifying";
            case "sprint": return "Sprint";
            case "race": return "Race";
            default: return s.stage || "Race weekend";
        }
    }

    function lapLabel(s) {
        if (s.lap === null)
            return "-";
        return s.totalLaps ? s.lap + " / " + s.totalLaps : String(s.lap);
    }

    function Box() {
        var h = std.h;
        var s = std.race.session;
        return h("div", { className: "hello-weekend" },
            h("div", { className: "hello-weekend-title" }, "HELLO WEEKEND"),
            h("div", { className: "hello-weekend-row" },
                h("span", { className: "hello-weekend-label" }, sessionLabel(s)),
                h("span", { className: "hello-weekend-value" }, "Lap " + lapLabel(s))),
            std.options.show_flag ? h("div", { className: "hello-weekend-flag hello-weekend-flag-" + s.flag }, s.flag) : null);
    }

    return {
        load: function (s) {
            std = s;
            std.css("main.css");
            var box = std.ui.mount("race." + std.options.corner, Box);
            std.events.on("poll", function () { box.update({}); });
            std.events.on("lap", function () { laps++; });
            std.events.on("flag", function (e) {
                lastFlag = e.name;
                std.log.info("flag " + e.name);
            });
            std.events.on("session:start", function (e) { std.log.info("session " + e.kind + " started"); });
            std.log.info("box in race." + std.options.corner);
        },

        HelloPage: function () {
            var h = std.h;
            return h("div", { className: "hello-weekend-page" },
                h("div", { className: "hello-weekend-page-title" }, "Hello from " + std.addon.name + " " + std.addon.version),
                h("div", null, "Box corner: " + std.options.corner + ", flag " + (std.options.show_flag ? "shown" : "hidden") + "."),
                h("div", null, laps + " laps completed by all cars since the view loaded; last flag " + lastFlag + "."));
        },
    };
});
```

<<< @/../games/f1_manager_24/examples/hello-weekend/ui/swofty/addons/swofty.hello-weekend/main.css{css} [ui/swofty/addons/swofty.hello-weekend/main.css]

## Install and play

```sh
swofty --game f1_manager_24 addons install games/f1_manager_24/examples/hello-weekend
swofty --game f1_manager_24 play
```

**Play** in the launcher, with F1 Manager 2024 picked, does the same. Start a race weekend: the box sits in the top-right corner of the race view.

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
21:45:03.452 INFO swofty.hello-weekend: box in race.top-right
21:45:03.452 INFO core: loaded swofty.hello-weekend 0.1.0 in 38 ms
21:45:04.880 INFO core: ready: 1 loaded, 0 failed
21:46:10.002 INFO swofty.hello-weekend: session race started
21:52:41.317 INFO swofty.hello-weekend: flag YellowFlag
```

<!-- TODO(docs): replace the Log block and the box text with the real ones from the uicore lane's in-game proof. -->

## What each part does

- **`swofty.json`** names the addon and its entry module, and asks for Swofty Std 1 in `compat.std`. See [swofty.json](./manifest).
- **`registry/hello.json`** holds three records: two [`option`](/f1-manager-2024/registries/option) records the player sets in the Library, and a [`menu.page`](/f1-manager-2024/registries/menu-page) record for the **Hello** page. See [Records and registries](/f1-manager-2024/std/).
- **`main.js`** is an AMD module that returns `load` and the `HelloPage` component the page record names. Swofty Std calls `load` once in every view of the game: the main menu, the team hub and the race weekend are separate pages. See [load(std)](/f1-manager-2024/runtime/).
- **`std.options`** has the option values: the player's, or the defaults.
- **`std.css`** adds `main.css` from the addon's folder, and **`std.ui.mount`** puts the box in a corner of the race view. See [std.ui](/f1-manager-2024/runtime/ui).
- **`std.race.session`** is the live session: its kind, the lap, the flag. See [std.race](/f1-manager-2024/runtime/race).
- **`std.events.on`** listens to `poll`, `lap`, `flag` and `session:start`. See [std.events](/f1-manager-2024/runtime/events).
- **`std.log`** writes to the **Log** page, tagged `swofty.hello-weekend`.

## Sharing it

Zip the addon folder, with `swofty.json` at the root of the zip. **Install addon…** in the Library takes the zip.
