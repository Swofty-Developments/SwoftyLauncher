# Swofty Std for F1 Manager 2024

Swofty Std is the standard library F1 Manager 2024 addons are written against. An addon declares **records**
(data) in **registries**, and the launcher and the game apply them; an addon that draws UI or reacts to the race also
has an entry module that gets a `std` object. Addons never write CSS selectors against the game's UI and never read
the game's DataStore paths: the std lib names the stock elements, images and data for them.

Version **1.0.0**. Manifests ask for it with `"compat": { "game": "f1_manager_24", "std": "^1" }`. Later 1.x
versions only add registries, fields, element ids and API members.

## An addon

```
swofty.json                              the manifest
registry/*.json                          record files (any names)
ui/swofty/addons/<id>/main.js            the entry module (only for an addon with UI or race logic)
ui/swofty/addons/<id>/...                its CSS, images, fonts
paks/                                    extra paks (optional)
```

A record file:

```json
{
  "records": [
    { "registry": "string", "key": "TRACK_NAME_16", "data": { "en": "Sepang", "de": "Sepang" } },
    { "registry": "image", "key": "track.16.minimap.medium", "data": { "file": "img/sepang.svg" } },
    { "registry": "ui.element", "key": "race.lap_counter", "data": { "mode": "replace", "component": "LapCounter" } },
    { "registry": "menu.page", "key": "hello", "data": { "title": "Hello", "component": "HelloPage" } },
    { "registry": "menu.entry", "key": "hello", "data": { "label": "Hello", "opens": "hello" } }
  ]
}
```

* A record's id is `<addon id>/<key>`. Files in `data` are relative to the addon's `ui/swofty/addons/<id>/` folder.
* `component` names an export of the entry module.
* Registries with one target per key (one `ui.element` replacer per element, one `track` per slot) resolve a clash
  by the player's pick in the launcher, else the higher `priority` (record field, default 0), else the later addon
  in load order. Every clash is shown in the launcher. Any number of addons can hide the same element.
* A record for a registry the launcher doesn't know is a warning, not an error.
* Each registry's `data` has a JSON schema in [`schemas/`](schemas). The build leaves an invalid record out with a
  warning naming the file and the field.

## Runtime registries

These are applied in the game by the runtime half of the std lib (the launcher's build registries `track`, `db`
and loading art are documented with the build).

| Registry | Key | `data` | What it does |
|---|---|---|---|
| `string` | a localisation key (`TRACK_NAME_16`, `SWOFTY_MENU`, ...) | `{ "en": "...", "<language>": "..." }`, `en` required | Replaces the game's text for that key in every view. The player's language is used, else `en` |
| `image` | an image key (below) | `{ "file": "img/x.png" }` (PNG, SVG, JPG or WebP) | Replaces a game image |
| `font` | a font family | `{ "file", "weight", "style" }` or `{ "files": [ ... ] }` | Registers the family for the addon's CSS |
| `ui.element` | a stock element id (below) | `{ "mode": "replace", "component", "props", "live" }` or `{ "mode": "hide" }` | Draws the addon's component in place of a stock element, or hides it |
| `menu.page` | a page key | `{ "title", "component", "order" }` | A page in the SWOFTY menu |
| `menu.entry` | an entry key | `{ "label", "opens", "icon" }` | A button on the game's main menu, after the SWOFTY button; `opens` is a page key of the addon, a full `<addon id>/<page key>`, or `"swofty"` |
| `option` | an option key | `{ "type", "label", "description", "default", "values", "min", "max", "step", "hidden" }` | An addon option the player sets in the launcher; `std.option(key)` reads it. `options` in `swofty.json` stay valid and mean the same |

A label that is a whole localisation token (`"[MY_KEY]"`) is translated; any other label is shown as written.

### Stock elements

| Id | Screen | What it is |
|---|---|---|
| `race.timing_tower` | race weekend | The live standings tower, with the lap counter at its top |
| `race.lap_counter` | race weekend | LAP n / N above the timing tower in the race and the sprint, with the flag strip under it |
| `race.session_timer` | race weekend | The time left above the timing tower in practice and qualifying (the same stock element as `race.lap_counter`, which it is in the race) |
| `race.flag_banner` | race weekend | The safety car, virtual safety car and red flag pop-ups; `std.race.session.flag` says which flag it is |
| `race.drs_banner` | race weekend | The DRS enabled / disabled pop-up |
| `race.track_banner` | race weekend | The track conditions pop-up |
| `race.fastest_lap` | race weekend | The fastest lap pop-up |
| `race.penalty_banner` | race weekend | The penalty pop-up |
| `race.chequered_banner` | race weekend | The chequered flag pop-up |
| `race.start_banner` | race weekend | The lights-out pop-up |
| `race.pit_card` | race weekend | The pit stop time card in the left column |
| `race.team_radio` | race weekend | The team radio message box (also on the strategy screens); dilemma choices stay with the game's own panel |
| `race.results` | race weekend | The results table after practice, qualifying, sprint and race, and in the session overview |
| `race.starting_grid` | race weekend | The starting grid table in the session overview |
| `race.intro_banner` | race weekend | The round and circuit banner in the weekend cinematics |
| `race.weather` | race weekend | Time of day, air temperature and weather in the race view panel |
| `race.track_conditions` | race weekend | Track temperature, water, rubber and grip in the race view panel |
| `race.minimap` | race weekend | The live track map in the race view panel |
| `race.sim_speed` | race weekend | The pause / speed indicator shown when the sim speed changes |
| `menu.news` | main menu | The news / DLC carousel on the right of the main menu |

A replacing component gets these props:

| Prop | What it is |
|---|---|
| `std` | The addon's `std` object |
| `data` | The record's `props` (`{}` when there are none) |
| `element` | The element id |
| `stock` | The props the game passed to its own element (unsupported: they change between game versions) |

With `live` (the default) the component redraws four times a second, so it can read `std.race` in `render`. A
component that throws is logged and the game's own element is drawn instead.

### Image keys

`<id>` is the game's track id (16 is the Sochi slot, 8 the Paul Ricard slot) or team id.

| Key | What it is |
|---|---|
| `track.<id>.minimap.<variant>` | The track map; `<variant>` is `small-light`, `small-dark`, `medium`, `large`, `large-dark`, `minimap`, `sectors`, `speed` or `background` |
| `track.<id>.banner` | The track banner texture |
| `track.<id>.background` | The large track background texture |
| `track.<id>.flag` | The country flag |
| `track.<id>.scenario`, `track.<id>.scenario-deluxe` | The scenario mode artwork |
| `team.<id>.logo-small`, `team.<id>.logo`, `team.<id>.logo-large` | The team logo at its three sizes |

### Fonts

The game's own families are `F1Font`, `DisplayFont` and `ParagraphFont`. Name your own after the addon
(`HelloWeekendMono`) so they never clash; a record for one of the game's families replaces the game's font.

## The entry module

An addon with UI or race logic has `ui/swofty/addons/<id>/main.js` (or the module `entry` in `swofty.json` names),
an AMD module. Its exports are the components the records name, and an optional `load(std)` the std lib calls once
in every Gameface view the module loads in (the main menu, the race weekend and team management are separate pages,
each with its own JavaScript).

```js
define(["require", "exports"], function (require, exports) {
    "use strict";
    exports.LapCounter = function (props) {
        const std = props.std;
        const s = std.race.session;
        return std.h("div", { className: "my-lap" }, "LAP " + s.lap + " / " + s.totalLaps);
    };
    exports.load = function (std) {
        std.css("main.css");
        std.events.on("flag", (e) => std.log.info("flag " + e.name));
    };
});
```

Returning an object from the module (`define([], () => ({ load, LapCounter }))`) works too.

**Isolation.** If `load` throws or its promise rejects, or an export a record names is missing, the addon fails:
its mounts, element replacements, hides, menu pages and entries, styles, listeners and timers are removed, the game
draws its own elements again, and the SWOFTY menu and the launcher show the error. Its strings, images and fonts
stay. A component that throws while drawing renders nothing (or, for a replaced element, the game's own) and the
error is logged; it never freezes the view or touches other addons.

**Gameface** is not a browser. Layout is flexbox only (no `display: block` or `grid`). The game's colours are CSS
variables (`--whiteColor`, `--f1Red`, `--accent`, `--team1` ... `--team10`). Build every element with `std.h`: the
game's Preact has no error boundaries, and only components made with `std.h` are guarded.

## The std object

Every handle a call returns has `remove()`; the std lib removes them all if the addon fails.

### Identity, options and log

| Member | What it is |
|---|---|
| `std.version` | `"1.0.0"` |
| `std.addon` | `{ id, name, version, author, base }`; `base` is the URL of the addon's folder |
| `std.options` | The option values: the player's, else each option's `default` (frozen) |
| `std.option(key, fallback)` | One option value, or `fallback` when unset |
| `std.log.info/warn/error/debug(...)` | Log lines tagged with the addon id, shown on the SWOFTY menu's Log page and in the launcher's session log |

### Drawing

| Member | What it is |
|---|---|
| `std.h`, `std.preact` | The game's Preact, guarded for this addon |
| `std.css(path)` | Adds a stylesheet from the addon's folder (its `url()`s resolve next to it) |
| `std.url(path)` | The absolute URL of a file in the addon's folder |
| `std.ui.mount(area, Component, props, { live, every, keep })` | Draws a component in a named area above the game's UI, for things that are not a stock element. The component gets `props.std` and `props`. `live` (default true) redraws it four times a second, `every: ms` at that rate instead, `live: false` never. A mount is taken down while its area's screen is not showing, unless `keep: true` |
| `std.ui.areas` | The area names |

Areas: `<screen>` or `<screen>.<corner>`, where `<screen>` is `screen` (every screen), `weekend` (the race weekend
session view), `menu` (the main menu) or `hub` (team management), and `<corner>` is `top-left`, `top`, `top-right`,
`left`, `center`, `right`, `bottom-left`, `bottom` or `bottom-right`. Mounts in an area stack in a column from its
corner. The layer lets the mouse through: give interactive elements `pointer-events: auto`.

### Race state: `std.race`

Live and read-only, updated four times a second. Missing values are `null`. Times are seconds.

| Member | What it is |
|---|---|
| `std.race.session` | The weekend and the session (below) |
| `std.race.cars` | One car per entry, sorted by position (below) |
| `std.race.car(carId)`, `std.race.carOfDriver(driverId)`, `std.race.leader()` | One car, or `null` |
| `std.race.drivers`, `std.race.teams` | The drivers and teams of the cars on track |
| `std.race.driver(id)` | `{ id, firstName, lastName, fullName, code, number, teamId, staffId }` |
| `std.race.team(id)` | `{ id, name, colour, className, formula, driverIds, logo, logoSmall, logoLarge }`; `colour` is the CSS value `var(--team<id>)`, `className` the game's `team<id>` class, the logos follow the image registry |
| `std.race.player` | The player's two cars: `{ index, position, lap, speed, gear, rpm, drs, ersMode, ersCharge, ersDeploy, battery, fuel, fuelLaps, distanceToPit, finalLap }` |

`session`:

| Field | What it is |
|---|---|
| `stage`, `stageName` | The weekend stage and its name (`WeekendIntro`, `P1`-`P3`, `SaturdayIntro`, `Q1`-`Q3`, `SundayIntro`, `Race`, `PostRace`, `Sprint`, `SprintDayIntro`, `SQ1`-`SQ3`, ...) |
| `kind` | `"practice"`, `"qualifying"`, `"sprint-qualifying"`, `"sprint"`, `"race"` or `null` |
| `inWeekend`, `inSession` | In a race weekend at all; in one of those sessions |
| `state` | `"inactive"`, `"active"`, `"waiting-for-lights"`, `"chequered"`, `"finishing"`, `"finished"` |
| `weekendType` | `"normal"`, `"sprint"` or `"rqf"` |
| `lap`, `totalLaps`, `timeRemaining`, `paused` | The leader's lap, the race distance, the time left, whether the sim is paused |
| `flag` | `{ type, name, sector }`; `name` is `none`, `yellow`, `yellow-ended`, `safety-car`, `safety-car-ending`, `safety-car-ended`, `vsc`, `vsc-ending`, `vsc-ended`, `red`, `red-ended`, `chequered`, `session-start` or `session-end` |
| `safetyCar`, `vsc` | Whether the safety car or the virtual safety car is out |
| `fastestLap` | `{ driverId, carId, time, lap }` |
| `focusedCar` | The car the camera follows |
| `trackId`, `trackName`, `raceName`, `country` | The circuit |
| `trackTemp`, `airTemp`, `wetness` | The conditions |
| `playerTeamId` | The player's team |

A car:

| Field | What it is |
|---|---|
| `carId`, `driverId`, `teamId`, `driver`, `team` | Who it is (`driver` and `team` as above) |
| `position`, `startPosition` | Now and at the start |
| `lap`, `lapsBehind`, `gap`, `interval` | Laps done, laps down on the leader, seconds to the leader and to the car ahead |
| `lastLap`, `bestLap`, `sectors`, `sectorStates` | Lap and sector times; a sector state is `open`, `done`, `session-best`, `personal-best`, `pit-out`, `pit-in`, `race-start` or `stopped` |
| `tyre`, `tyreWear`, `tyreAge` | `hard`, `medium`, `soft`, `inter` or `wet`; wear in percent; laps on this set (`null` until the std lib has seen the set fitted) |
| `stops`, `inPit`, `inGarage`, `penalty` | Pit stops made, in the pit lane, in the garage, penalty seconds |
| `finished`, `status` | `status` is `running`, `finished`, `lapped` or `dnf` |
| `isPlayer` | One of the player's cars |

### Events: `std.events`

`std.events.on(name, callback)` and `std.events.once(name, callback)` return handles. A callback that throws is
logged and never stops the others.

| Event | Payload | When |
|---|---|---|
| `ready` | `{ loaded, failed }` | Every addon has loaded in this view |
| `screen` | `{ id, previous, view }` | The screen changes: `weekend`, `mainmenu`, `hub` or `other` |
| `poll` | `{ time }` | Four times a second |
| `frame` | `{ time, dt }` | Every animation frame (only while someone listens) |
| `stage` | `{ stage, name, kind, previous, previousName }` | The weekend stage changes |
| `weekend:start`, `weekend:end` | `{ stage, name, trackId }` | A race weekend starts or ends |
| `session:start`, `session:end` | `{ stage, name, kind }` | A practice, qualifying, sprint or race session starts or ends |
| `lap` | `{ carId, driverId, lap, position, time }` | A car completes a lap |
| `flag` | `{ type, name, sector, previous }` | The flag changes |
| `pit:in` | `{ carId, driverId, lap }` | A car enters the pit lane |
| `pit:out` | `{ carId, driverId, lap, tyre, stops }` | A car leaves it |
| `fastest-lap` | `{ driverId, carId, time, lap }` | A new fastest lap |
| `overtake` | `{ carId, driverId, position, passedCarId, passedDriverId }` | A car gains a place on track in the race or the sprint |
| `retirement` | `{ carId, driverId, lap }` | A car retires |
| `team-radio` | `{ staffId, type, dilemma, duration, voiced, paused }` | The game shows a team radio message |

### Screen and menu

| Member | What it is |
|---|---|
| `std.screen.current`, `std.screen.view`, `std.screen.is(id)` | The screen (`weekend`, `mainmenu`, `hub`, `other`) and the Gameface view (`Frontend`, `RaceWeekend`, `TeamManagement`) |
| `std.menu.open(page)`, `std.menu.close()`, `std.menu.isOpen` | Opens the SWOFTY menu on one of the addon's pages (its key), another addon's (`<addon id>/<key>`) or the first page |
| `std.every(ms, callback)`, `std.after(ms, callback)` | Timers removed with the addon |

The SWOFTY menu opens from the SWOFTY button on the main menu, next to Options and Credits. B or Esc closes it,
LB/RB or left/right switch pages, up/down scroll; the mouse works too. It lists the addons (failed ones with their
error), the custom tracks, the addons' pages, the std version and the log.

### The escape hatch: `std.game`

Unsupported: what it reaches changes with game updates, and anything an addon needs from it twice should become a
std lib feature instead.

| Member | What it is |
|---|---|
| `std.game.require(id)`, `std.game.peek(id)`, `std.game.modules()` | Stock modules by RequireJS id (a promise, the loaded module or `null`, the ones the std lib loaded) |
| `std.game.engine.on(name, callback)`, `std.game.engine.send(name, ...args)` | Engine events |
| `std.game.data.get/getMany/children/watch/watchChildren` | The DataStore by path |
| `std.game.hide(selector, { screen, mode })`, `std.game.cssText(css)` | A raw hide rule or stylesheet |
| `std.game.elements()`, `std.game.registry()` | Which stock elements are replaced or hidden and by whom; a copy of the resolved registry |

## Files

The runtime is `games/f1_manager_24/core/std/` and `core/core.js` (packed with the core into the generated pak at
`UIGameface/swofty/`; the RequireJS module `swofty/std` gives an addon module `forAddon(id)`). This folder holds
this document and the schemas; nothing in it is packed.
