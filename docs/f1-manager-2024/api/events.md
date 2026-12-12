---
title: Events
description: Swofty Core's events for F1 Manager 2024 addons - ready, screen changes, the race weekend's stages and sessions, laps, flags and pit stops, a 250 ms poll and an animation frame.
---

# Events

`api.on(name, callback)` listens to one of Swofty Core's events and gives a handle. The race weekend's events come from the game's data, read every 250 ms.

```js [ui/swofty/addons/yourname.race-log/main.js]
define(["require", "exports"], function (require, exports) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    exports.load = function (api) {
        const log = api.log;

        api.on("ready", (e) => log.info(e.loaded.length + " addons loaded, " + e.failed.length + " failed"));
        api.on("screen", (e) => log.info("screen " + e.previous + " -> " + e.id + " in " + e.view));

        api.on("weekend:start", (e) => log.info("weekend starts at " + e.name));
        api.on("session:start", (e) => log.info(e.name + " (" + e.kind + ") starts"));
        api.on("session:end", (e) => log.info(e.name + " ends"));
        api.on("weekend:end", () => log.info("weekend over"));

        api.on("lap", (e) => {
            if (e.position === 1)
                log.info("leader on lap " + e.lap + ": " + e.lastLapTime);
        });
        api.on("flag", (e) => log.info(e.previousName + " -> " + e.name + (e.sector ? " in sector " + e.sector : "")));
        api.on("pit:in", (e) => log.info("car " + e.carId + " pits on lap " + e.lap));
        api.on("pit:out", (e) => log.info("car " + e.carId + " leaves the pits"));

        let spin = 0;
        const frame = api.on("frame", (e) => { spin = (spin + e.dt * 90) % 360; });
        api.after(10000, () => frame.remove());
    };
});
```

## The events

```text
ready            { loaded, failed }                                    every addon in the registry has started
screen           { id, previous, view }                                the screen changes: weekend, mainmenu, hub, other
poll             { time }                                              every 250 ms
frame            { time, dt }                                          every animation frame, while something listens
stage            { stage, name, kind, previous }                       Weekend.currentStage changes
weekend:start    { stage, name }                                       a race weekend starts
weekend:end      { stage, name }                                       a race weekend ends
session:start    { stage, name, kind }                                 a practice, qualifying, sprint or race session starts
session:end      { stage, name, kind }                                 that session ends
lap              { carId, driverId, lap, position, lastLapTime }       a car completes a lap
flag             { type, name, sector, previous, previousName }        RaceSim.FlagState changes
pit:in           { carId, driverId, lap }                              a car enters the pit lane
pit:out          { carId, driverId, lap }                              a car leaves the pit lane
```

- `kind` is `"practice"`, `"qualifying"`, `"sprint-qualifying"`, `"sprint"` or `"race"`. See [The session](./data#the-session).
- `frame`'s `dt` is the time since the last frame, in seconds.
- A listener that throws is logged under the addon's id. The other listeners still run.
- `flag` also follows the game's own `UpdateFlag` engine event.

## Timers

```js
const tick = api.every(1000, () => api.log.debug("still here"));
const once = api.after(5000, () => api.log.info("five seconds in"));
tick.remove();
```

Swofty Core removes an addon's timers with the rest of its handles.

## Engine events

The game talks to its interface through engine events. `api.engine.on` listens to one through the game's `common/core/Engine`:

```js
api.engine.on("UpdateFlag", (context) => api.log.info("flag update " + JSON.stringify(context)));
```

See [Game modules](./game#engine-events).
