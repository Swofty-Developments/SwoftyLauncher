---
title: menu.entry
description: A menu.entry record puts a button in F1 Manager 2024's main menu that opens a SWOFTY menu page or a screen.
---

# menu.entry

A `menu.entry` record puts a button in the game's main menu, next to the **SWOFTY** button. It opens a SWOFTY menu page or a screen.

```json [registry/menu.json]
{
  "records": [
    { "registry": "menu.page", "key": "notes", "data": { "title": "Race notes", "component": "NotesPage" } },
    { "registry": "menu.entry", "key": "notes-button", "data": { "label": "RACE NOTES", "opens": "notes" } }
  ]
}
```

- **`label`**: the button's text, in the game's capitals.
- **`opens`**: the [`menu.page`](./menu-page) to open, by its key, or a screen.

<!-- TODO(docs): from STD.md ("label", "opens": a SWOFTY menu page or a screen). How opens names a screen, how a label is translated, where the button sits and their order come from the uicore lane; check them. -->
