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
```

```js [ui/swofty/addons/yourname.race-notes/main.js]
define([], function () {
    var std;

    return {
        load: function (s) {
            std = s;
            std.events.on("weekend:end", function () { std.menu.open("notes"); });
        },

        NotesPage: function () {
            return std.h("div", null, "Weekend over.");
        },
    };
});
```

## The menu

- **Addons**: every addon that is on: its name, author, id and version. A failed addon shows `failed:` and its error. With no addon on: `No addons are on. Turn them on in Swofty Launcher's F1 Manager 2024 library.`
- **Tracks**: every custom track, its country, the slot it takes and its addon. See [Custom tracks](/f1-manager-2024/guide/tracks).
- each addon's pages, in load order.
- **About**: Swofty Std's version, the launcher that built the session, the view and the screen.
- **Log**: the last 200 lines of Swofty Std's log.

The menu works with the mouse, the keyboard and a controller:

```text
LB / RB, Q / E, ← / →      previous and next page
↑ / ↓, Page Up / Down      scroll
B, Esc, Backspace          close
```

When the main menu's row of buttons can't be found, the **SWOFTY** button sits in the main menu's bottom-right corner instead.

<!-- TODO(docs): from today's menu (lib/menu.js) and STD.md (std.menu.open(page), std.menu.close()); check the page id open() takes, the page names under std, and the controls against the uicore lane. Add the in-game screenshot from /mnt/work/F1/f1m/proof/uicore/. -->
