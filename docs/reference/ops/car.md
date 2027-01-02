---
title: Car operations
description: Swap parts into a car archive, replace its textures and remove its parts with car.part, car.texture and car.remove, and what the build does with them.
---

# Car operations

Car operations change the car archives of the teams, `2025_asset_groups/<x>_vehicle_package/teams/<team>/wep/<car>.erp`, by part slot or texture. They are written in an op file like the other ops, and need `compat.launcher` of `>=1.13.110`: without it the build refuses the add-on's car ops with a warning.

```jsonc
{ "op": "car.part", "car": "2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/wep/ferrari.erp", "slot": "rear-wing",
  "from": { "archive": "2025_asset_groups/f1_2025_vehicle_package/teams/mclaren/wep/mclaren.erp" },
  "offset": [0, 0, 0], "scale": [1, 1, 1], "rotate": [0, 0, 0], "finish": "livery" }
{ "op": "car.texture", "car": "2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/wep/ferrari.erp",
  "area": "livery", "resource": "ferrari_livery.gfxsurface", "source": "textures/livery.erp" }
{ "op": "car.remove", "car": "2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/wep/ferrari.erp", "slot": "halo" }
```

## Fields

- `car` is the car archive to change. It must be exactly `2025_asset_groups/<x>_vehicle_package/teams/<folder>/wep/<file>.erp`, or the team folder's `common_fom.erp`. `common.erp` and `tyrecompounds` are refused. Case does not matter, and the build gives the path the game's spelling.
- `slot` is one of `nose`, `front-wing`, `sidepods`, `engine-cover`, `floor`, `diffuser`, `rear-wing`, `halo`, `mirrors`, `camera-wing`, `wheels`, `brakes`, `suspension`, `steering-wheel`, `chassis`.
- `from` takes the part from exactly one of two places. `archive` is a car archive the game or another add-on puts, as the game has it. `source` is a car archive of the add-on's own, relative to its folder.
- `offset`, `scale` (default `[1, 1, 1]`) and `rotate` (degrees, default `[0, 0, 0]`) place the part. `finish` is `livery` (default), `carbon`, or `own`.
- `area` of a texture is `livery`, `wheel` or `dash`. `resource` is the name of the car's resource to replace.
- `source` of a texture is an add-on `.erp` archive holding a resource of the same `resource` name and the same kind. That resource replaces the car's whole.

## The shared model

The 2025 My Team cars and the FOM car have no car model in their own `wep` archive. The model is `fom_car.idf` in the team folder's `common_fom.erp`, so name `common_fom.erp` as the `car` to change them. A part or a remove on the `wep` archive of one of those cars changes nothing and gives a warning that names `common_fom.erp`. When a `common.erp` beside it holds a copy of the model, the copy is changed too, with the same parts and removes and with each texture the copy has, and without such a copy the build never writes `common.erp`.

## What the build does

- Per car, the build applies the ops that win the conflict: removes first, then parts, then textures. A car written by one add-on is written once.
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

## Not yet supported

- `finish: "own"` is refused with a warning, and the slot stays stock. The source's own materials are not copied yet. Use `livery` or `carbon`.
