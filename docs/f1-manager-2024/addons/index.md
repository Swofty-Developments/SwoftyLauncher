---
title: Your first addon
description: Hello Weekend, the example F1 Manager 2024 addon. A box in the race weekend view with the session, the lap and the flag, two options and a page in the SWOFTY menu. Every file first, then what each part does.
---

# Your first addon

Hello Weekend puts a box in the race weekend view with the session, the lap and the flag, and adds a **Hello** page to the **SWOFTY** menu. It is `games/f1_manager_24/examples/hello-weekend` in the repository.

An F1 Manager 2024 UI addon is plain JavaScript and CSS. Nothing builds it.

## The files

```text
hello-weekend/
├── swofty.json
└── ui/swofty/addons/swofty.hello-weekend/
    ├── main.js
    └── main.css
```

<<< @/../games/f1_manager_24/examples/hello-weekend/swofty.json{json} [swofty.json]

<<< @/../games/f1_manager_24/examples/hello-weekend/ui/swofty/addons/swofty.hello-weekend/main.js{js} [ui/swofty/addons/swofty.hello-weekend/main.js]

<<< @/../games/f1_manager_24/examples/hello-weekend/ui/swofty/addons/swofty.hello-weekend/main.css{css} [ui/swofty/addons/swofty.hello-weekend/main.css]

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
