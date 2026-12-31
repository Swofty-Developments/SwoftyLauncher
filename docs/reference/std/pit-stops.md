---
title: Pit stops
description: Time penalties, extra box holds and the addon rows on the MFD pit page, from swofty/systems/sessions.hpp and swofty/mfd.hpp.
---

# Pit stops

The pit stop calls read and change a car's time penalty, hold a car in its pit box for extra seconds at its next stop, and drive the NO / YES rows an addon adds to the race MFD's pit page. Together they let an addon serve a time penalty in the pits.

```cpp [native/src/serve_penalty.cpp]
#include <algorithm>
#include <swofty/events.hpp>
#include <swofty/live.hpp>
#include <swofty/mfd.hpp>
#include <swofty/systems/sessions.hpp>

using namespace swofty;

uint32_t g_serves = 0;

void frame(double, void *)
{
    auto player = live::player();
    auto selected = hud::mfd::value("serve_penalty");
    if (!player || !selected)
        return;

    cars::live::Car me(player->vehicle);
    auto penalty = sessions::time_penalty(me);
    auto hold = sessions::pit_hold(me);
    if (!penalty || !hold)
        return;

    if (hold->serves < g_serves)
        g_serves = 0;
    if (hold->serves > g_serves) {
        sessions::set_time_penalty(me, std::max(0.0, *penalty - hold->served));
        g_serves = hold->serves;
        hud::mfd::set_value("serve_penalty", 0);
        return;
    }

    sessions::set_pit_hold(me, *selected == 1 ? float(*penalty) : 0.0f);
}

SWOFTY_REGISTER
{
    events::on_frame(frame);
}
```

The addon declares its row in the manifest.

```json
"hud": {
  "mfd_rows": [
    { "id": "serve_penalty", "page": "pit_settings", "label": "Serve Penalty", "values": ["NO", "YES"] }
  ]
}
```

## Time penalties

```cpp
namespace swofty::sessions {

std::optional<double> time_penalty(cars::live::Car car);   // seconds added to the car's race time
Result set_time_penalty(cars::live::Car car, double seconds);   // 0 to 3600

}
```

The penalty is the one the classification adds at the end of the race and the HUD shows next to the car. `time_penalty` is empty before the session's rules start and for a car the session has no result for. `set_time_penalty` answers `late` then, and `invalid` for a negative, infinite or over-3600 value. A changed penalty shows on the HUD and the results screen as if the stewards had set it. The core logs every write as `[sessions] time penalty of car <n>: <new> s, was <old> s`.

## Box holds

```cpp
namespace swofty::sessions {

enum class PitCrew { none, stretch, freeze };

struct PitHold {
    float armed;      // extra seconds the car's next stop holds
    float holding;    // extra seconds of the stop in progress, 0 outside the box
    float served;     // extra seconds the last served stop held
    uint32_t serves;  // stops that served extra seconds this session
    PitCrew crew;     // how the crew waited at the last served stop
};

Result set_pit_hold(cars::live::Car car, float seconds);   // 0 disarms; at most 600
std::optional<PitHold> pit_hold(cars::live::Car car);

}
```

`set_pit_hold` arms the car's next stop: the car stays in its box for that many seconds more than the crew's own work. Any length works, 3 s, 15 s or 20 s. The armed seconds are fixed when the car enters the pit lane, so a change after that applies to the stop after. A stop serves its seconds when the car leaves the box; `serves` goes up by one, `served` holds the seconds and `armed` goes back to 0. A new session starts every car over.

The crew waits through the extra seconds before it works, the way it does for a stop-go penalty:

- **stretch** (the default): the crew plays the game's stop-go wait, timed to the hold, then works at normal speed.
- **freeze**: the crew stands still for the hold, then does a normal stop. A stop with no stop-go animation falls back to it.
- **none**: the crew works at once and the car waits afterwards.

The core config's `pit_hold_crew` (`stretch`, `freeze` or `none`) or `SWOFTY_PIT_HOLD_CREW` picks the style. `SWOFTY_PIT_HOLD=0` turns holds off; `set_pit_hold` then answers `unavailable`.

## Manual pit stops

```cpp
#include <swofty/systems/pitlane.hpp>

namespace swofty::pitlane {

enum class Minigame { play, press_for_me, skip };
enum class Release { game, no_wait, no_wait_ignore_traffic };

struct ManualStop {
    bool on;
    Minigame minigame;
    Release release;
    bool allowed;   // the settings can act now
    bool active;    // the game is being answered "manual" for the car now
};

Result set_manual_stop(uint32_t vehicle, bool on, Minigame minigame = Minigame::play);
Result set_release(uint32_t vehicle, Release release);
std::optional<ManualStop> manual_stop(uint32_t vehicle);

}
```

**These work in single-player sessions.** In a multiplayer room (including co-op, for both players), an online or LAN session, Time Trial, or a session the core cannot identify, the set calls answer `blocked` and a setting already on has no effect. They also answer `blocked` for a car no player on this machine drives, so AI cars are never changed. Turning a setting off always works.

`set_manual_stop` makes the car's pit stop the game's manual one for that car alone: the player drives the pit lane and into the box. `minigame` says what happens with the quick-time event at the start of the stop:

- **play**: the player plays it.
- **press_for_me**: it runs, and the core answers its PitStop press.
- **skip**: it does not start.

`set_release` changes what the box release waits for once the crew is done. `no_wait` drops the wait for the anti-stall start prompt; `no_wait_ignore_traffic` also releases the car into passing traffic, so it can be hit. Both act only while the player has the car, so not on a stop the AI drives.

`set_manual_stop` never changes a stop that is under way:

| Called | Effect |
|---|---|
| on track or in the garage | at once |
| on, while the AI already drives the car through the pit lane or box | the automatic stop ends as usual; manual from the next pit entry |
| off, in the middle of a manual stop | that stop stays manual; automatic from the next pit entry |

Until the change takes effect `on` shows what was asked for and `active` what the car runs. What a stop was started as holds until the car is back on track or in the garage, even if the session can no longer be judged (a car retiring in split screen, say). `active` is false while the session is refused or the AI drives the car. A car the AI drives gets the game's own behaviour whatever is set, so the game's handover back to the player always happens.

**Known limit.** The game has one handover of a car to the AI, with the pit lane flag, that does not look at the manual setting, and what starts it is not known. If it takes a manual car during a stop, the game handles that car as automatic until it gives it back, and the stop may not be counted as it would be by hand. The core log says so once under `[pit manual]`.

Both settings clear when a new session starts, so set them after it has started. Those of an add-on that is switched off, or has had a handler detached for faulting, clear when the car's stop ends at the latest. Nothing in the game is hooked until the first call that turns one on. The core installs all its hooks or none: on a build where one is missing the set calls answer `unavailable`, and the core log names it under `[pit manual]`. Both calls need the live state (telemetry).

## Pit page rows

The [MFD SDK](/reference/std/mfd) reads and sets the calling addon's row by ID. The example clears the row after each served hold. The configured label and choices appear on the pit settings page.

## Builds

The pit hold bindings cover Steam 1.0.141 and 1.0.145. When the running build has no matching bindings, `set_pit_hold` and `pit_hold` report that the hold is unavailable. The core log names missing bindings under `[pit hold]`.
