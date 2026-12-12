---
title: std.events
description: std.events tells an addon what happens in F1 Manager 2024 - screens, weekends, sessions, stages, laps, flags, pit stops, fastest laps, overtakes, retirements and team radio - with a handler that never breaks the game.
---

# std.events

`std.events.on(name, handler)` calls `handler(event)` each time something happens in the game. It gives a handle with `remove()`.

```js [ui/swofty/addons/yourname.race-log/main.js]
define(["require", "exports"], function (require, exports) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    exports.load = function (std) {
        const code = (driverId) => {
            const d = std.race.driver(driverId);
            return d ? d.code : "#" + driverId;
        };
        std.events.on("session:start", (e) => std.log.info("session", e.name, e.kind));
        std.events.on("flag", (e) => std.log.info("flag", e.previous, "->", e.name));
        std.events.on("pit:out", (e) => std.log.info(code(e.driverId), "out on", e.tyre, "after stop", e.stops));
        std.events.on("overtake", (e) => std.log.info(code(e.driverId), "passes", code(e.passedDriverId), "for P" + e.position));
        std.events.on("fastest-lap", (e) => std.log.info("fastest lap", code(e.driverId), e.time));
        std.events.on("retirement", (e) => std.log.warn(code(e.driverId), "retires on lap", e.lap));
        std.events.once("weekend:end", () => std.log.info("weekend over"));
    };
});
```

<!-- TODO(docs): from the uicore lane's core/std/race.js and core/core.js, uncommitted (read 2026-12-12 ~23:10). Check them when committed. -->

## Events

```text
ready           { loaded, failed }                                     every addon's load has run
screen          { id, previous, view }                                 the screen changes: weekend, mainmenu, hub, other
weekend:start   { stage, name, trackId }                               a race weekend starts
weekend:end     { stage, name }                                        it ends
session:start   { stage, name, kind }                                  a practice, qualifying, sprint or race session starts
session:end     { stage, name, kind }                                  it ends
stage           { stage, name, kind, previous, previousName }          the weekend moves to another stage
lap             { carId, driverId, lap, position, time }               a car completes a lap
flag            { type, name, sector, previous }                       a flag notice, such as yellow or safety-car
pit:in          { carId, driverId, lap }                               a car comes into the pits
pit:out         { carId, driverId, lap, tyre, stops }                  it goes back out
fastest-lap     { driverId, carId, time, lap }                         a new fastest lap of the session
overtake        { carId, driverId, position, passedCarId, passedDriverId }   a car passes another
retirement      { carId, driverId, lap }                               a car retires
team-radio      { staffId, type, dilemma, duration, voiced, paused }   a team radio message
frame           { time, dt }                                           every animation frame, while something listens
poll            { time }                                               every 250 ms
```

- `lap` comes for every car. The leader's lap is `std.race.session.lap`.
- A handler that throws is logged, and the next handler still runs.
- `frame`'s `dt` is the time since the last frame, in seconds. `frame` and `poll` run often: keep them short.
- Swofty Std takes an addon's handlers out when it fails.
