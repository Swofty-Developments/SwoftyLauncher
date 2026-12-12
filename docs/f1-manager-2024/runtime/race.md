---
title: std.race
description: std.race is the live race in typed fields - the session, every car with its position, tyres, gaps and lap times, the drivers, the teams, and the player's two cars' telemetry. Swofty Std reads the game's data for it.
---

# std.race

`std.race` is the live race weekend in plain fields: the session, the cars, the drivers and the teams. Swofty Std reads them from the game. An addon never reads the game's data paths.

```js [ui/swofty/addons/yourname.gap-board/main.js]
define([], function () {
    var std;

    function Board() {
        var h = std.h;
        var s = std.race.session;
        if (!s.kind)
            return null;
        var top = std.race.cars.slice().sort(function (a, b) { return a.position - b.position; }).slice(0, 5);
        return h("div", { className: "gap-board" },
            h("div", { className: "gap-board-head" }, s.stage + (s.totalLaps ? "  L" + s.lap + "/" + s.totalLaps : "")),
            top.map(function (car) {
                return h("div", { key: car.driver.id, className: "gap-board-row" },
                    h("span", null, car.position + " " + car.driver.code),
                    h("span", null, car.tyre + " " + car.tyreAge + "L"),
                    h("span", null, car.position === 1 ? "" : "+" + car.gap.toFixed(1)));
            }),
            s.safetyCar ? h("div", { className: "gap-board-sc" }, "SAFETY CAR") : null);
    }

    return {
        load: function (s) {
            std = s;
            std.css("main.css");
            std.ui.mount("race.left", Board);
        },
    };
});
```

<!-- TODO(docs): every field on this page is from STD.md; the names inside cars, drivers and teams (driver.id, driver.code, tyre values, gap in seconds, sector times), their types and when they update are the uicore lane's (from notes/DATASTORE.md). Check them all, and prove the example in game. -->

## The session

```js
std.race.session.stage          // "P1", "Q2", "Race", "SprintDayIntro", …
std.race.session.kind           // "practice", "qualifying", "sprint-qualifying", "sprint", "race" or null
std.race.session.lap            // the leader's lap
std.race.session.totalLaps      // the race distance, in laps
std.race.session.timeRemaining  // seconds left in a timed session
std.race.session.flag           // "YellowFlag", "SafetyCarStart", … or "None"
std.race.session.safetyCar      // the safety car is out
std.race.session.vsc            // the virtual safety car is on
std.race.session.paused         // the race is paused
```

`kind` is `null` outside a session: the weekend's intro screens, the hub and the menus.

Stages: `WeekendIntro`, `P1`, `P2`, `SaturdayIntro`, `P3`, `Q1`, `Q2`, `Q3`, `SundayIntro`, `Race`, `PostRace`, `Sprint`, `SprintDayIntro`, `SprintShootoutsIntro`, `SQ1`, `SQ2`, `SQ3`.

Flags: `None`, `SessionStart`, `SessionEnd`, `ChequeredFlag`, `RedFlag`, `RedFlagEnded`, `SafetyCarStart`, `SafetyCarEndingSoon`, `SafetyCarEnded`, `VirtualSafetyCarStart`, `VirtualSafetyCarEndingSoon`, `VirtualSafetyCarEnded`, `YellowFlag`, `YellowFlagEnded`. A flag is a notice: `YellowFlag` is followed by `YellowFlagEnded`, `SafetyCarStart` by `SafetyCarEnded`. `safetyCar` and `vsc` say what is out now.

## The cars

```js
std.race.cars                   // one entry per car
{
    position,                   // 1 is the leader
    driver,                     // the driver, as in std.race.drivers
    team,                       // the team, as in std.race.teams
    tyre,                       // "Soft", "Medium", "Hard", "Inter" or "Wet"
    tyreAge,                    // laps on this set
    stops,                      // pit stops made
    gap,                        // seconds behind the leader
    interval,                   // seconds behind the car ahead
    lastLap, bestLap,           // lap times, in seconds
    sectors,                    // this lap's sector times
    inPit,                      // in the pit lane or the garage
}
```

## Drivers and teams

```js
std.race.drivers                // every driver in the session, with their name and code
std.race.teams                  // every team in the session, with its name, colours and logo
```

A team's logo is an [image key](/f1-manager-2024/catalogues/images): an addon that replaces it with an [`image`](/f1-manager-2024/registries/image) record changes it here too.

## The player's cars

```js
std.race.player                 // the player's two cars
// each: speed, gear, rpm, drs
```

The game has telemetry for the player's two cars only.

<!-- TODO(docs): std.race.player's shape and names (STD.md: speed, gear, RPM, DRS) come from the uicore lane. -->
