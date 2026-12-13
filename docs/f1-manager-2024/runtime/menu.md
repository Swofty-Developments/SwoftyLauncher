---
title: std.menu
description: std.menu opens and closes the SWOFTY menu in game, on one of its pages. The pages themselves are menu.page records.
---

# std.menu

The **SWOFTY** menu is Swofty Std's own menu in game. The **SWOFTY** button in the game's main menu opens it, next to **Options** and **Credits**. Its pages are [`menu.page`](/f1-manager-2024/registries/menu-page) records.

```js
std.menu.open("notes");     // opens the menu on the addon's notes page
std.menu.open();            // opens it on the page it showed last
std.menu.close();
std.menu.isOpen             // true while the menu shows
```

`std.menu.open` takes a page key of the addon's own, or another addon's page as `<addon id>/<key>`.

```js [ui/swofty/addons/yourname.race-notes/main.js]
define(["require", "exports"], function (require, exports) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    function NotesPage(props) {
        return props.std.h("div", null, "Weekend over.");
    }

    exports.NotesPage = NotesPage;

    exports.load = function (std) {
        std.events.on("weekend:end", () => std.menu.open("notes"));
    };
});
```

## The menu

- **Addons**: every addon that is on: its name, author and version, and its options, which the player changes there. See [Changing an option](/f1-manager-2024/registries/option#changing-an-option). A failed addon shows `failed:` and its error. With no addon on: `No addons are on. Turn them on in Swofty Launcher's F1 Manager 2024 library.`
- **Tracks**: every custom track: its minimap, country, slot (`new track, Sochi slot` or `replaces Imola`), laps, length and addon. See [Custom tracks](/f1-manager-2024/guide/tracks). With none: `No custom tracks are on. Turn a track addon on in Swofty Launcher's F1 Manager 2024 library.`
- each addon's pages, in load order.
- **About**: the versions of Swofty Std, Swofty Core and the launcher that built the session.
- **Log**: the last 200 lines of Swofty Std's log.

The menu works with the mouse, the keyboard and a controller:

```text
LB / RB, Q / E             previous and next page
← / →                      previous and next page
↑ / ↓, Page Up / Down      scroll
B, Esc, Backspace          close
```

On the **Addons** page, the keys work its options:

```text
↑ / ↓, Page Up / Down      select an option, then scroll past the first and the last
← / →                      step the selected option back and forward
A, Enter, Space            step the selected option forward
```

The selected row has a red bar on its left. The header shows `LB / RB  Pages`, `D-pad / A  Options` and `B / Esc  Back`.

When the main menu's row of buttons can't be found, the **SWOFTY** button sits in the main menu's bottom-right corner instead.

![The SWOFTY menu's About page in the main menu](/screenshots/f1-manager-2024/swofty-menu-about.png)

<!-- TODO(docs): from the uicore lane's core/lib/menu.js, lib/entry.js and core/core.js (1730cfa83), the option keys from menu.js, lib/input.js and css/core.css (b12ebd48c, not proven in game); screenshot proof/uicore/std-05. About is the uicore lane's run5 after 5588574d9 (proof/uicore/run5-05, cropped to the menu, which leaves out its debug line). -->
