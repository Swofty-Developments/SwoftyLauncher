---
title: std.events
description: std.events tells an addon what happens in F1 Manager 2024 - screens, weekends, sessions, stages, laps, flags, pit stops, fastest laps, overtakes, retirements and team radio - with a handler that never breaks the game.
---

# std.events

`std.events.on(name, handler)` calls `handler(event)` each time something happens in the game. It gives a handle with `remove()`.

```js [ui/swofty/addons/yourname.race-log/main.js]
define([], function () {
    var std;

    return {
        load: function (s) {
            std = s;
            std.events.on("session:start", function (e) { std.log.info("session", e.kind); });
            std.events.on("lap", function (e) { std.log.info("lap", e.lap, "of", std.race.session.totalLaps); });
            std.events.on("flag", function (e) { std.log.info("flag", e.name); });
            std.events.on("pit:in", function (e) { std.log.info(e.car.driver.code, "pits"); });
            std.events.on("overtake", function (e) { std.log.info(e.car.driver.code, "passes", e.passed.driver.code); });
            std.events.on("retirement", function (e) { std.log.warn(e.car.driver.code, "retires"); });
        },
    };
});
```

<!-- TODO(docs): the event names are from STD.md; every event's fields (e.kind, e.lap, e.name, e.car, e.passed, e.driver) are this page's reading and come from the uicore lane. Check them. -->

## Events

```text
screen            the game shows another screen
weekend:start     a race weekend starts
weekend:end       it ends
session:start     a practice, qualifying, sprint or race session starts
session:end       it ends
stage             the weekend moves to another stage
lap               the leader starts a lap
flag              a flag notice, such as YellowFlag or SafetyCarStart
pit:in            a car comes into the pits
pit:out           it goes back out
fastest-lap       a new fastest lap of the session
overtake          a car passes another
retirement        a car retires
team-radio        a team radio message
frame             every frame the game draws
poll              every 250 ms
```

- A handler that throws is logged, and the next handler still runs.
- `frame` and `poll` run often: keep them short.
- Swofty Std takes an addon's handlers out when it fails.

<!-- TODO(docs): check the poll interval (250 ms today in the core) and whether frame stays. -->
