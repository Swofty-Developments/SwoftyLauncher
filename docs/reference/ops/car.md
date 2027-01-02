---
title: Car operations
description: Swap parts into a car archive, paint it, reshape it, replace its textures and remove its parts with car.part, car.paint, car.shape, car.wheel, car.texture, car.wing and car.remove, and what the build does with them.
---

# Car operations

Car operations change the car archives of the teams, `2025_asset_groups/<x>_vehicle_package/teams/<team>/wep/<car>.erp`, by part slot, paint or texture. They are written in an op file like the other ops, and need `compat.launcher` of `>=1.13.110`, `>=1.13.111` with `car.paint`, `car.wheel` or `car.wing`, or `>=1.13.112` with `car.shape` or `car.model`: without it the build refuses the add-on's car ops with a warning.

```jsonc
{ "op": "car.part", "car": "2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/wep/ferrari.erp", "slot": "rear-wing",
  "from": { "archive": "2025_asset_groups/f1_2025_vehicle_package/teams/mclaren/wep/mclaren.erp" },
  "offset": [0, 0, 0], "scale": [1, 1, 1], "rotate": [0, 0, 0], "finish": "livery" }
{ "op": "car.texture", "car": "2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/wep/ferrari.erp",
  "area": "livery", "resource": "ferrari_livery.gfxsurface", "source": "textures/livery.erp" }
{ "op": "car.paint", "car": "2025_asset_groups/f1_2026_vehicle_package/teams/ferrari/wep/ferrari.erp",
  "layout": "paint/layout.bin", "colour": "paint/colour.png", "surface": "paint/surface.png" }
{ "op": "car.wing", "car": "2025_asset_groups/f1_2026_vehicle_package/teams/ferrari/wep/ferrari.erp", "angle": 40, "speed": 15, "actuator": 0.5 }
{ "op": "car.remove", "car": "2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/wep/ferrari.erp", "slot": "halo" }
```

## Fields

- `car` is the car archive to change. It must be exactly `2025_asset_groups/<x>_vehicle_package/teams/<folder>/wep/<file>.erp`, or the team folder's `common_fom.erp`. `common.erp` and `tyrecompounds` are refused. Case does not matter, and the build gives the path the game's spelling.
- `slot` is one of `nose`, `front-wing`, `sidepods`, `engine-cover`, `floor`, `diffuser`, `rear-wing`, `halo`, `mirrors`, `camera-wing`, `wheels`, `brakes`, `suspension`, `steering-wheel`, `chassis`. Each is its own slot: `floor` is the floor alone, and `diffuser` and `chassis` are not part of it. `car.model` takes every one of them but `steering-wheel`.
- `from` takes the part from exactly one of two places. `archive` is a car archive the game or another add-on puts, as the game has it. `source` is a car archive of the add-on's own, relative to its folder.
- `offset`, `scale` (default `[1, 1, 1]`) and `rotate` (degrees, default `[0, 0, 0]`) place the part. `finish` is `livery` (default), `carbon`, or `own`.
- `area` of a texture is `livery`, `wheel` or `dash`. `resource` is the name of the car's resource to replace.
- `source` of a texture is an add-on `.erp` archive holding a resource of the same `resource` name and the same kind. That resource replaces the car's whole.

- `layout`, `colour` and `surface` paint the car. See [Painting a car](#painting-a-car).

- `angle` is how far the rear wing's flap turns when it opens, in degrees, and below 0 it turns backwards. `speed` is the share of the way left that the flap covers in a second. `actuator` is the share of the flap's turn that its actuator makes. Without `speed` or `actuator` the car keeps its own.

## Painting a car

The game's paint sheets put both sides of a car, and often several panels, on the same spot. `car.paint` gives the painted body a layout of the add-on's own, on every detail level, and then uses the add-on's sheets.

- `layout` is a file that says where the body lies on the sheets. It starts with the bytes `SWPL`, then the version `1` and the number of triangles as little-endian 32-bit integers. Each triangle follows as 15 little-endian 32-bit floats: its three corners on the car in metres, then the three corners' `u` and `v` on the sheet, with `v` 0 at the top row. Each triangle of the car takes its place from the nearest one in the file that faces the same way, so the file describes the car after its part swaps.
- `colour` is a PNG with the car's colours. The car's own sponsors are not shown, so draw the sponsors on it.
- `surface` is a PNG with the roughness in green and the metalness in blue. Without it the whole car is evenly glossy.
- Each side of a PNG is a power of two from 64 to 4096.
- The paint goes on after the parts and textures of every add-on. The last add-on in load order that paints a car wins the whole of it. Special liveries are not painted.

## Changing the steering wheel

`car.wheel` takes the car's own steering wheel away and puts the add-on's in its place, on every detail level.

```json
{ "op": "car.wheel", "car": "2025_asset_groups/f1_2026_vehicle_package/teams/ferrari/wep/ferrari.erp",
  "model": { "root": "data", "path": "wheel/wheel.bin" },
  "colour": { "root": "data", "path": "wheel/colour.png" },
  "surface": { "root": "data", "path": "wheel/surface.png" },
  "lights": ["#00ff00", "#00ff00", "#00ff00", "#00ff00", "#00ff00", "#ff0000", "#ff0000", "#ff0000", "#ff0000", "#ff0000", "#0000ff", "#0000ff", "#0000ff", "#0000ff", "#0000ff"] }
```

- `model` holds the wheel. It starts with the bytes `SWWH`, then the version `1` and the number of detail levels, finest first, as little-endian 32-bit integers. Each level is its number of pieces and then the pieces. A piece is its role, its number of vertices and its number of indices, then eight 32-bit floats per vertex (position in metres in the car's space, normal, `u` and `v`) and its 32-bit indices, three to a triangle.
- The roles are `0` body, `1` left paddle, `2` right paddle, `3` and `4` the two dials, `5` the screen and `6` the rev lights. The screen shows the game's display and the lights are lit by the game.
- `colour` and `surface` are PNGs for everything but the screen and the lights, with the roughness in green and the metalness in blue, as in `car.paint`.
- `lights` is optional: the colour of each of the 15 rev lights when lit, from left to right. Without it the car keeps the game's colours.
- The wheel takes the slot `steering-wheel`, so the last add-on in load order that changes that slot wins it.
- A detail level that draws the car's wheel as part of its bodywork, far from the camera, keeps the car's own.

## Reshaping a car

`car.shape` changes the shape of a car's parts by a recipe of closed-form deformations. The recipe is a JSON file of the add-on, so no mesh is named in the op and a shared design carries no game files.

```jsonc
{ "op": "car.shape", "car": "2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/wep/ferrari.erp", "recipe": "shape/nose.json" }
```

The recipe is `{ "version": 1, "steps": [...] }`, at most 2000 steps and 200000 dabs in all. Each step has a `tool`, a `slot` (any slot of `car.part` except `steering-wheel`, by its own name, or `null` for every piece of the car but the steering wheel), and the dabs the tool reads, as places `p` and unit normals `n` in metres on the unchanged car. Tools are `grab`, `push`, `suck`, `flatten`, `pinch`, `twist`, `crease`, `ripple`, `restore` and `place`, which read dabs, and `taper`, `bend`, `spin` and `wave`, which move the whole slot by its `axis`, `toward`, `pivot` and `length`. `strength` is from -2 to 2, `radius` from 0.005 to 3, and `side` of 1 or -1 moves only the vertices on that side, judged on each point's own x. A step that is not a whole-slot tool moves a point by its dab and, when the slot is centred on x = 0, by the mirror of that dab, and both halves read the point's place from before the step. Each point's normal is taken from its neighbours on the surface over a 0.5 mm step along two directions, and keeps the sign that result gives, even where the surface folds. The steering wheel is shaped by `car.wheel`, not here. Collision meshes and crash damage shapes are not changed.

The last `car.shape` of a car in load order is the one taken, and it runs after `car.part`, `car.wheel` and `car.paint`.

## Putting a model in a slot

`car.model` puts a model made in the editor in a slot of a car in place of the slot's own pieces. It needs `compat.launcher` of `>=1.13.112`.

```jsonc
{ "op": "car.model", "car": "2025_asset_groups/f1_2026_vehicle_package/teams/mercedes/wep/mercedes.erp", "slot": "camera-wing", "model": "model/model-camera-wing.bin" }
```

The slot is any slot of `car.part` except `steering-wheel`, by its own name: use `car.wheel` for the steering wheel. The model is a `model.bin` file, little endian: `SWMD`, then the version 1, the triangle count (1 to 60000) and how many of the triangles wear paint, all as u32s. Then per triangle three corners of six f32s: the place in metres on the car, then the unit normal. The first triangles wear the car's paint, and the rest are bare carbon. A file with other numbers, a place beyond 10 m from the car, a normal that is not of unit length, or a length that does not match its count is refused with a warning, and the slot stays stock.

The model is put on every level of detail, split into several pieces where a level would pass its vertex or index limit. The build runs the op in this order: `car.remove`, then `car.part` and `car.model`, then `car.wheel`, `car.paint` and `car.shape`. The last of `car.part`, `car.model` and `car.remove` for a slot of a car is the one taken.

## The shared model

The 2025 My Team cars and the FOM car have no car model in their own `wep` archive. The model is `fom_car.idf` in the team folder's `common_fom.erp`, so name `common_fom.erp` as the `car` to change them. A part or a remove on the `wep` archive of one of those cars changes nothing and gives a warning that names `common_fom.erp`. When a `common.erp` beside it holds a copy of the model, the copy is changed too, with the same parts and removes and with each texture the copy has, and without such a copy the build never writes `common.erp`.

## What the build does

- Per car, the build applies the ops that win the conflict: removes first, then parts, then textures, then the paint. A car written by one add-on is written once.
- Where two add-ons change the same slot or texture of the same car, the later add-on in load order wins, and the build reports the conflict with both add-on names. Different slots from different add-ons combine.
- A part taken from a `from.archive` reads the archive as the game or another add-on puts it, never the car being changed, so two cars taking parts from each other come out the same in any order.
- Parts and removes also apply to the car's special liveries: archives in the same folder named `<car>_<suffix>.erp`, whether the game has them or an add-on puts them. Textures do not. A special with no car model of its own, such as a livery-only one, is skipped without a warning.
- Only the car's mesh, model, buffer, material binding, material, surface and SRV resources can be written. A car op that would write anything else, such as the handling file (`VTF`) or the database, is refused.
- On a season car, whose pieces are named `swofty_<car>_<group>_<nn>`, a swapped part's painted pieces wear the car's `paint` texture and its other pieces are carbon.
- A part that can't be taken, such as a slot the car model library cannot take from that car, or a `from.archive` that is not in the game or an add-on, is a build warning that names the add-on, the car and the slot. The slot stays stock and the build goes on.
- A part or remove that the car model library reports on, such as a level over its triangle budget, is a warning on every build, including builds that reuse the result. A part that fails leaves its slot stock with a warning, and is tried again on the next build.
- The meshes the game draws for parts that come loose or break off are cut again from the changed car, so a swapped part keeps its shape in a crash.
- Triangles that a swap or a remove leaves unused are taken out. A part that gives the car more triangles than the game can draw is refused with a warning, and its slot stays stock.
- The build reuses a composed car by its content: the car's archive, the winning ops, and the sources they read. Changing one car composes only that car again.

- `car.wing` changes the handling files of a car of the game, as a [`vehicle.handling` record](/std/systems/car-physics) does. Sessions with equal performance take the opening from the game's base car.

## Not yet supported

- `finish: "own"` is refused with a warning, and the slot stays stock. The source's own materials are not copied yet. Use `livery` or `carbon`.
