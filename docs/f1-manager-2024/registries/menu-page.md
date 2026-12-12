---
title: menu.page
description: A menu.page record adds a page to the SWOFTY menu in game, drawn by a component the addon exports.
---

# menu.page

A `menu.page` record adds a page to the **SWOFTY** menu in game. A component the addon's entry module exports draws it.

```json [registry/menu.json]
{
  "records": [
    { "registry": "menu.page", "key": "notes", "data": { "title": "Race notes", "component": "NotesPage" } }
  ]
}
```

```js [ui/swofty/addons/yourname.race-notes/main.js]
define([], function () {
    var std;
    var notes = [];

    return {
        load: function (s) {
            std = s;
            std.events.on("flag", function (e) {
                notes.push("Lap " + std.race.session.lap + ": " + e.name);
            });
        },

        NotesPage: function () {
            var h = std.h;
            if (!notes.length)
                return h("div", { className: "notes-empty" }, "Nothing yet. Notes come in during a session.");
            return h("div", { className: "notes" }, notes.map(function (n, i) {
                return h("div", { key: i, className: "notes-row" }, n);
            }));
        },
    };
});
```

- **`title`**: the page's name in the menu's list.
- **`component`**: the name of a component the entry module exports.

The menu lists the core's pages, **Addons** and **Tracks**, then each addon's pages in load order, then **About** and **Log**. [`std.menu.open("notes")`](/f1-manager-2024/runtime/menu) opens this page. A [`menu.entry`](./menu-entry) record puts a button for it in the game's main menu.

A page that throws while drawing shows `This page failed to render. See the log.` in its place.

<!-- TODO(docs): from STD.md and today's menu (lib/menu.js: Addons, Tracks, addon pages, About, Log; the failed-page text). Check the page id std.menu.open takes (the key, or <addon id>/<key>) and whether the core's own pages keep their names. -->
