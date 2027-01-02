---
title: Track conditions
description: What the rain is drawn with and how much grip each kind of surface gives, set by an addon for the running session.
---

# Track conditions

`swofty/systems/track_conditions.hpp` changes two things about the track while a session runs: the materials the rain is drawn with and the grip each kind of surface gives. A snow track, for example, draws snowflakes instead of rain and makes the grass slippery. It is experimental.

The weather itself is scripted with [`session.weather.setup`](./weather#the-setup-event).

```cpp
#include <swofty/systems/track_conditions.hpp>

namespace tc = swofty::track_conditions;
constexpr const char *ME = "mod.snow-track";

SWOFTY_ON_LOAD
{
    tc::use(ME, {tc::Part::rain_materials, tc::Part::surface_grip});
}

// once the session of the addon's track loads
void snow()
{
    tc::set_rain_material(ME, tc::RainLayer::near_range, tc::RainKind::heavy_rain,
                          "eaid://vfx_package/rain/materials/snowfall_heavy_rain.material");
    tc::set_grip(ME, tc::Surface::tarmac, 0.85f);
    tc::set_grip(ME, tc::Surface::grass, 0.5f);
}
```

## Asking for a part

Call `use` in `SWOFTY_ON_LOAD`, with every part the addon will change. The core hooks the game for a part only when an addon asked for it while loading. With no such addon, the game's code is untouched.

`state` tells whether a part takes requests:

| `Result` | When |
|---|---|
| `ok` | a session is loading or running and requests are taken |
| `late` | the part is on, but no session is loaded, the session is a shared one, or it is `surface_grip` in Time Trial or an F1 World event |
| `unavailable` | no addon asked for the part, its layout is not proven on this game build, or the core has no track conditions |

## Requests

- **They last one session.** The core drops every request and puts the game's values back as a session loads, and again as it unloads. Make them again when the next session loads, for example from a `flow.state` handler or when `state` is `ok` again.
- **Each addon has its own.** `owner` is the addon's id. A new request replaces the owner's earlier one for the same value, and `reset` withdraws all of them.
- **Shared sessions are left alone.** Online, in a room, or in a game mode the core does not recognise as single-game, every request answers `late`.
- **Grip stays the game's in Time Trial and F1 World events**, where laps and results are compared with other players'. `set_grip` answers `late` there, on every track. The rain materials can still change.
- **They apply on the next frame**, and every call is safe from any thread.

| Call | Range | Withdrawn by | Several addons |
|---|---|---|---|
| `set_rain_material` | a `.material` name | an empty name | the newest counts |
| `set_grip` | 0.1 to 2 | 1 | they multiply, held to 0.1 to 2 |

A value outside its range answers `invalid` and changes nothing.

## Rain materials

The game draws rain in two layers, `near_range` and `mid_range`, and has one material for each of four kinds of rain in both: `dry`, `intermediate_wet`, `heavy_rain` and `storm`. It blends the two kinds next to the current intensity, so replace all four to be safe.

Ship the new material in an archive the game has loaded, under a name of its own. Don't replace the game's `rainfall_*.material`: that archive loads once at boot, so every track would change.

::: warning
The core checks the form of the name, not that the material exists.
:::

## Surface grip

`set_grip` multiplies the grip the tyres of every car get from a kind of surface, the AI's cars included. It works in Grand Prix, split screen, career, My Team and story sessions. The kinds are `tarmac`, `rumble_strip`, `concrete`, `rock`, `gravel`, `mud`, `sand`, `grass`, `water`, `cobblestone`, `metal` and `ridged`. They come from the surface record of the ground under each wheel.

The scale is on top of the game's own factors for the surface, the tyre and the water on it.

## Status

| Part | Game function | Proven on |
|---|---|---|
| `rain_materials` | the tables at +0x10 and +0x90 of the system `Game_RainfallSystem_Initialise` starts | Steam 1.0.145 |
| `surface_grip` | `Car_Surface_SampleAt`, slot 5 of `vt_Car_VehicleEnvironment`: the grip factors at +0x20 and +0x24 of its answer, by the surface record's type at +0x78 | the KB build, Steam 1.0.145 |

On another build a part stays off and logs one `[build]` line. The rain materials also check that the tables hold exactly the game's eight names before anything is written.

```text
[track] mod.snow-track asks for: rain materials surface grip
[track] rain materials: 8 of 8 are an addon's
[track] surface grip scaled (tarmac x0.85, grass x0.50)
```
