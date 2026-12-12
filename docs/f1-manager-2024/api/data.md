---
title: Data and session
description: Read F1 Manager 2024's live data through the game's DataStore with helpers that never throw, watch values for changes, and read the race weekend's state from api.session - the stage, the session kind, the flag, the lap and every car.
---

# Data and session

The game's interface reads its live data from the **DataStore**: the race, the drivers, the staff, the weekend. `api.data` reads it with helpers that never throw. `api.session` is the race weekend's state, read from it every 250 ms.

```js [ui/swofty/addons/yourname.mini-tower/main.js]
define(["require", "exports"], function (require, exports) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    exports.load = function (api) {
        const h = api.h;
        if (api.screen.view !== "RaceWeekend")
            return;

        api.css("main.css");

        function rows() {
            return api.session.cars
                .filter((car) => car.position !== null)
                .sort((a, b) => a.position - b.position)
                .slice(0, 10)
                .map((car) => {
                    const name = api.data.get(["DriverData", String(car.driverId)], "driverLastName", "?");
                    return h("div", { key: car.carId, className: "mini-tower-row" + (car.inPits ? " in-pits" : "") },
                        h("span", { className: "mini-tower-pos" }, car.position),
                        h("span", { className: "mini-tower-name" }, name),
                        h("span", { className: "mini-tower-lap" }, "L" + car.lap));
                });
        }

        api.slots.mount("weekend.left", () => api.ui.ticker(500, () =>
            api.session.isRace ? h("div", { className: "mini-tower" }, rows()) : null));

        api.data.watch("RaceSim", "currentLap", (lap) => api.log.info("lap " + lap), { immediate: false });
    };
});
```

## Reading the DataStore

```js
api.data.get(["RaceSim"], "currentLap", null)                          // one value, or the fallback
api.data.get("RaceSim.RaceStandings.3", "racePosition", null)          // a dotted path works too
api.data.getMany(["RaceSim", "RaceStandings", "3"], ["carID", "driverID", "racePosition", "lapCount"])
                                                                       // { carID: 3, driverID: 12, racePosition: 5, lapCount: 21 }
api.data.children("RaceSim.RaceStandings")                             // ["0", "1", …, "19"]: the list's child keys
api.data.watchChildren("RaceSim.RaceStandings", (keys) => api.log.info(keys.length + " cars"))
api.data.available()                                                   // whether the game's DataStore loaded
api.data.raw()                                                         // the game's own DataStore module
```

- A path is a list, `["RaceSim", "RaceStandings", "3"]`, or a dotted string, `"RaceSim.RaceStandings.3"`.
- `children(path, { prop, limit, sort })` gives a list's child keys, as strings: a list is keyed by id, such as `RaceSim.RaceStandings.<carID>`. The first call starts the game's children listener for the list, which fills in within a frame or two. Until then it tries the keys `0` to `limit - 1`, 32 unless given, that have `prop`.
- `watchChildren(path, callback, { sort })` calls `callback(keys)` when children are added or removed.
- The contexts the game's interface reads include `RaceSim`, `RaceSim.RaceStandings.<car>`, `RaceSim.FlagState`, `DriverData.<driver>`, `Staff.<staff>`, `Weekend` and `Options`.

## Watching a value

```js
const watch = api.data.watch("Weekend", "currentStage", (stage) => api.log.info("stage " + stage));
api.data.watch(["RaceSim"], "isSimPaused", onPause, { immediate: false, poll: true });
watch.remove();
```

`watch(path, prop, callback, { immediate, poll })` calls `callback(value)` when the value changes, and once at the start unless `immediate: false`. It uses the game's own DataStore listeners, or reads the value every 250 ms.

## The session

```js
api.session.stage            // Weekend.currentStage, a number
api.session.stageName        // its name: "P1", "Q2", "Race", "SprintDayIntro", …
api.session.kind             // "practice", "qualifying", "sprint-qualifying", "sprint", "race" or null
api.session.inWeekend        // in a race weekend at all
api.session.inSession        // in a practice, qualifying, sprint or race session
api.session.isRace           // kind is "race" or "sprint"
api.session.isQualifying     // kind is "qualifying" or "sprint-qualifying"
api.session.isPractice
api.session.lap              // RaceSim.currentLap, or null
api.session.totalLaps        // RaceSim.overallLaps
api.session.timeRemaining    // RaceSim.timeRemaining
api.session.paused           // RaceSim.isSimPaused
api.session.safetyCar        // RaceSim.safetyCarActive
api.session.virtualSafetyCar // RaceSim.virtualSafetyCarActive
api.session.flag             // RaceSim.FlagState type, a number
api.session.flagName         // its name, such as "YellowFlag"
api.session.flagSector       // the flag's sector
api.session.cars             // one entry per car
```

```js
{ id, carId, driverId, position, lap, inPits, inGarage, lastLapTime, bestLapTime, finished }
```

Stage names: `WeekendIntro`, `P1`, `P2`, `SaturdayIntro`, `P3`, `Q1`, `Q2`, `Q3`, `SundayIntro`, `Race`, `PostRace`, `Sprint`, `SprintDayIntro`, `SQ1`, `SQ2`, `SQ3` and more, as the game's `EWeekendStage` names them.

Flag names: `None`, `SessionEnd`, `ChequeredFlag`, `SessionStart`, `RedFlag`, `SafetyCarStart`, `SafetyCarEndingSoon`, `SafetyCarEnded`, `VirtualSafetyCarStart`, `VirtualSafetyCarEndingSoon`, `VirtualSafetyCarEnded`, `YellowFlag`, `YellowFlagEnded`, `RedFlagEnded`. A flag is a notice: `YellowFlag` is followed by `YellowFlagEnded`, `SafetyCarStart` by `SafetyCarEnded`. `api.session.safetyCar` says whether the safety car is out now.

The changes in the session are also [events](./events): `stage`, `session:start`, `lap`, `flag`, `pit:in` and more.
