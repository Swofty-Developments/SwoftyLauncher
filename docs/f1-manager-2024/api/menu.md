---
title: The SWOFTY menu
description: The SWOFTY menu opens from the SWOFTY button on F1 Manager 2024's main menu. It lists the addons, the custom tracks, the core and its log, and an addon adds its own pages with api.menu.addPage.
---

# The SWOFTY menu

The **SWOFTY** button on the game's main menu, next to **Options** and **Credits**, opens the **SWOFTY** menu. Its pages are **Addons**, **Tracks**, then a page for each addon that adds one, then **About** and **Log**.

```js [ui/swofty/addons/yourname.race-notes/main.js]
define(["require", "exports"], function (require, exports) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    exports.load = function (api) {
        const h = api.h;
        const notes = [];

        api.on("flag", (e) => notes.push("Lap " + api.session.lap + ": " + e.name));

        class Notes extends api.preact.Component {
            render(props) {
                return h("div", { className: "race-notes" },
                    notes.length ? notes.slice(-20).map((n, i) => h("div", { key: i }, n)) : h("div", null, "No flags yet."),
                    h("div", { className: "race-notes-close swofty-interactive", onClick: props.close }, "Close"));
            }
        }

        const page = api.menu.addPage({ id: "notes", title: "Race notes", component: Notes });

        api.on("session:end", () => api.menu.open(page.id));
    };
});
```

## Pages

```js
const page = api.menu.addPage({ id: "notes", title: "Race notes", component: Notes });
api.menu.addPage({ id: "about", title: "About", render: (props) => h("div", null, "Race Notes 1.0.0") });

page.id               // "yourname.race-notes:notes"
page.open()
page.remove()
api.menu.open()               // on the page it showed last
api.menu.open(page.id)
api.menu.close()
api.menu.isOpen
```

- A page has a `component`, a Preact component, or a `render(props)` function that gives a vnode. Both get `{ close }`.
- The page's id is the addon's id, a colon and the page's `id`. Adding a page with an id the addon already used replaces it.
- A page that throws while it renders shows `This page failed to render. See the log.`, and the error goes to the **Log** page.

## Driving it

The menu works with the mouse, the keyboard and a controller:

```text
LB / RB, Q / E, ← / →      previous and next page
↑ / ↓, Page Up / Down      scroll
B, Esc, Backspace          close
```

## The core's pages

- **Addons**: every addon that is on: its name, author, id and version. A failed addon shows `failed:` and its error. With no addon on: `No addons are on. Turn them on in Swofty Launcher's F1 Manager 2024 library.`
- **Tracks**: every custom track, its country, the slot it takes and its addon. See [Custom tracks](/f1-manager-2024/guide/tracks).
- **About**: Swofty Core's version, the launcher that built the session, the view and the screen.
- **Log**: the last 200 lines of the core's log.

When the main menu's row of buttons can't be found, the **SWOFTY** button sits in the main menu's bottom-right corner instead.

<!-- TODO(docs): add the in-game screenshot of the SWOFTY menu from /mnt/work/F1/f1m/proof/uicore/. -->
