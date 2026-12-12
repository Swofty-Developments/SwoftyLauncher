---
title: Internals
description: How Swofty Std gets into F1 Manager 2024 - the pak Play builds, the RequireConfig.js hook that makes every Gameface view load its loader, swofty/core, the resolved registry and the log. Addon makers don't need this page.
---

# Internals

Addon makers don't need this page: records and `load(std)` are the whole interface. This is how Swofty Std gets into the game.

<!-- TODO(docs): from the uicore lane's core (51356a712, 1730cfa83). The registry example is schema 1, what the build writes today; switch it to schema 2 (records, conflicts, std) when the build lane commits it (notes/build.md). -->

F1 Manager 2024's interface is [Coherent Gameface](https://coherent-labs.com/products/coherent-gameface/): HTML, CSS and JavaScript in the game's `UIGameface/` folder. **Play** builds a pak with Swofty Std, the addons' interface files and a registry, and puts it in the game's [`Saved/Paks` folder](/f1-manager-2024/guide/playing#the-files-stay). The pak's own `RequireConfig.js` makes every view of the game load Swofty Std's loader, Swofty Core, as `swofty/core`.

```text
Play ── builds ──▶ $DATA/games/f1_manager_24/build/zzzz_swofty_P.pak
    │                 ├─ UIGameface/js/config/RequireConfig.js     the core's own, over the game's
    │                 ├─ UIGameface/swofty/core.js, std.js, std/, lib/, css/, img/
    │                 ├─ UIGameface/swofty/registry.json
    │                 └─ UIGameface/swofty/addons/<id>/…           each UI addon's own files
    └─ places it in Saved/Paks

game ─▶ every view: Frontend.html, TeamManagement.html, RaceWeekend.html, …
           ├─ js/common/lib/cohtml.js
           ├─ js/config/RequireConfig.js        deps: ['swofty/core']
           └─ js/common/lib/require.js          data-main: project/apps/<App>.js
                 ├─ swofty/core
                 │     ├─ reads swofty/registry.json
                 │     ├─ applies the string, image and font records
                 │     ├─ loads the addons' entry modules and applies the ui.element records
                 │     ├─ loads the game's Preact, DataStore, Engine, Input, Localisation
                 │     ├─ adds the SWOFTY menu and the menu.page and menu.entry records
                 │     ├─ calls each addon's load(std), in load order
                 │     └─ adds the SWOFTY button to the main menu
                 └─ the game's own app
```

## The hook

Every view loads `js/config/RequireConfig.js` before RequireJS. The game's own is two settings:

```js [game's js/config/RequireConfig.js]
var require = {
    baseUrl: 'js/',
    paths: {}
};
//# sourceMappingURL=RequireConfig.js.map
```

The pak replaces it with the core's own, `hook/RequireConfig.js`:

```js [hook/RequireConfig.js]
var require = { baseUrl: 'js/', paths: { swofty: '../swofty' }, deps: ['swofty/core'] };
```

- **`paths`** maps every module id under `swofty/` to `UIGameface/swofty/`: `swofty/core` is `UIGameface/swofty/core.js`, and `swofty/addons/<id>/main` is `UIGameface/swofty/addons/<id>/main.js`.
- **`deps`** makes RequireJS load `swofty/core` with the view's own app, in every view.

Nothing of the game's is read, patched or shipped. The build checks the size of the game's file in its pak and warns when it isn't the 98 bytes it replaces:

```text
warning: the game's js/config/RequireConfig.js is 312 bytes, not the 98 of the one-line config the core's replaces; the game may have changed it
```

`swofty/core` is no dependency of the game's app. A missing or broken core, or an addon that throws, leaves the game's own interface as it is.

## The views

Each view is its own page with its own JavaScript. The loader starts in each one, and calls each addon's [`load(std)`](/f1-manager-2024/runtime/) in each one.

```text
Frontend.html          the main menu: new career, load, options. The SWOFTY button is here.
TeamManagement.html    the team hub between sessions: calendar, car, staff, finances
RaceWeekend.html       practice, qualifying, sprint and race
LiveView.html          the live driver camera panel
MinimapContent.html    the minimap
Credits.html           the credits
Legal.html             the legal screen
```

## The files

The launcher ships Swofty Std and its loader in `cores/f1_manager_24/` in its [install folder](/guide/installation#the-install-folder), next to `bin/`. In a source checkout it is `games/f1_manager_24/core/`.

```text
cores/f1_manager_24/
├── hook/RequireConfig.js      goes in as UIGameface/js/config/RequireConfig.js
├── core.js                    swofty/core: boot, the registry, the records, the addons, the std object
├── core.json                  the versions, { "core": "0.2.0", "std": "1.0.0" }
├── std.js                     swofty/std: VERSION, ready, and forAddon(id), one addon's std object
├── std/                       elements, fonts, images, race, strings: the runtime registries and std.race
├── lib/                       log, game, data, events, style, screens, slots, menu, entry, input, guard
├── css/core.css               the areas and the SWOFTY menu
└── img/swofty.svg             the SWOFTY button's icon
```

Everything but `hook/` and `*.md` goes in the pak under `UIGameface/swofty/`. `SWOFTY_F1M_CORE_DIR` points the launcher at another copy of the folder. Without a core, the build warns `the Swofty Core for F1 Manager 2024 is not installed with this launcher; addons' scripts won't start`, and the build-time records and pak addons still apply.

## The registry

The build writes `UIGameface/swofty/registry.json`: the addons that are on, in load order, with their entry modules and option values, and the custom tracks.

```json [swofty/registry.json]
{
  "schema": 1,
  "launcher": "1.11.4",
  "core": "0.2.0",
  "game_build": "17356935",
  "addons": [
    {
      "id": "swofty.hello-weekend",
      "name": "Hello Weekend",
      "version": "0.2.0",
      "author": "Swofty",
      "kind": ["ui"],
      "order": 0,
      "entry": "swofty/addons/swofty.hello-weekend/main.js",
      "options": { "corner": "top-right", "show_flag": true }
    },
    {
      "id": "swofty.f1m-bahrain-reverse",
      "name": "Bahrain Reverse",
      "version": "0.1.0",
      "author": "Swofty",
      "kind": ["track"],
      "order": 1,
      "entry": null,
      "options": {}
    }
  ],
  "tracks": [
    { "addon": "swofty.f1m-bahrain-reverse", "name": "Bahrain Reverse", "country": "Bahrain", "slot": "Sochi" }
  ]
}
```

- **`addons`** lists every addon that is on, of every kind. The **SWOFTY** menu lists them all.
- **`entry`** is `null` for an addon with no JavaScript.
- **`options`** are the player's values from the launcher, else each option's `default`. An option changed in game is kept in `localStorage` under `swofty.f1m.options`, as `{ "<addon>": { "<key>": { "value": …, "base": … } } }`. It counts while the launcher's value still equals `base`.
- **`tracks`** comes from each track addon's `track.json`. See the [`track` registry](/f1-manager-2024/registries/track).

A registry built for another version of the core logs `the registry was built for core 0.1.0 but core 0.2.0 is running`. The record schemas, `games/f1_manager_24/std/schemas/`, stay with the launcher: the build reads them, the pak doesn't carry them.

## Files over the game's own

A UI addon's file outside `swofty/` replaces the game's file at that path, such as `ui/img/minimap/minimapBahrain.svg`. Two addons that replace one file clash, and the later one in the load order wins:

```text
warning: img/minimap/minimapBahrain.svg is replaced by yourname.track-art and other.minimaps; other.minimaps wins as it loads later
```

A file an addon puts under `swofty/` outside its own `swofty/addons/<id>/` is left out, with a warning.

Replace images with [`image`](/f1-manager-2024/registries/image) records and stock elements with [`ui.element`](/f1-manager-2024/registries/ui-element) records instead.

## The log

Every line goes to the **Log** page of the **SWOFTY** menu, which shows the last 200, and to the Gameface console as `[swofty] INFO swofty.hello-weekend: loaded in RaceWeekend, box in weekend.top-right`. `window.swofty` holds `{ version, std, status, stdFor, setOption, open, close, log }` for the Gameface inspector.

<!-- TODO(docs): the registry's log.url (core POSTs its lines to the launcher) is not written by the build yet; document where the launcher keeps the core's log once it is, and whether the UE log in Saved/Logs has the console lines. -->
