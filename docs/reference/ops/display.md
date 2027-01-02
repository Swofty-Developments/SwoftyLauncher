---
title: Display operation
description: Set the steering wheel's LCD for every car with car.display, from the editor's display object and a picture, and what the build writes and refuses.
---

# Display operation

`car.display` sets the steering wheel's LCD. It takes a `layout` file (the editor's display object as `display.ts` defines it) and an optional `picture`, a 1024 x 576 PNG with the static art: the background, the boxes, the bar tracks and the static words. The editor draws that picture itself, so the build draws nothing. All 1024 x 576 pixels show on the wheel: the game's camera leaves out the edge of its own screen scene, so the build puts the picture and the live values inside what it shows.

```jsonc
{ "op": "car.display", "layout": "display/layout.json", "picture": "display/picture.png" }
```

It needs `compat.launcher` of `>=1.13.111`: without it the build refuses the op with a warning. Several screens need `>=1.13.112` (see below).

## It takes no car

The op has no `car` field, and it cannot be limited to one car. The LCD is one screen: its scene (`lcd_display.idf`), its template (`race_assets_f1.ui`, group `lcd_modern`) and its string table are in the shared UI archives `flow_race_assets_f1.erp` and `flow_options.erp`, and every car's race screen reads the same template. The template has no condition on the team or the car that could pick one car's screen, and a car archive holds no copy of the LCD. So the op changes the screen of every car, and the last `car.display` in load order wins; an earlier one is replaced with a warning.

## The layout

`back` is the screen's colour as `#rrggbb` (used only without a picture). `elements` is a list of `{ kind, x, y, w, h, colour, align, round, value, text }` in screen pixels, origin top left.

- `value` shows a live value as text. The values are `gear`, `speed`, `rpm`, `delta`, `lap`, `last`, `best`, `position`, `laps`, `battery`, `ers`, `fuel`, `tyreFL`, `tyreFR`, `tyreRL` and `tyreRR`.
- `bar` fills with the ERS store, `value` `battery`.
- `box` and `text` are drawn in the picture, so they take no live node.

A value with no game binding (`bias`, `diff`) is left out with a warning. So is an unknown key, which is skipped. A value whose binding the stock LCD does not show (`rpm`, `last`, `best`, `ers`) is kept with a warning, since it may stay empty.

The build refuses the whole op, with a message, when a colour is not `#rrggbb`, an element is outside the 1024 x 576 screen, `align` is not `left`, `center` or `right`, the layout is over 64 KiB, the picture is not 1024 x 576 or is over 8 MiB, or the live nodes (a `laps` value counts twice) are more than 64, the most one group of the LCD holds.

## Several screens (version 2)

A layout with `"version": 2` holds up to 5 screens, and the wheel button steps through them. Each screen is `{ back, picture, elements, safety?, red? }`; `safety` and `red` are its variants, with the same keys but no variants of their own. `alert` and `setting` are optional boxes `{ x, y, w, h }` in screen pixels, drawn over every page.

```jsonc
{ "op": "car.display", "layout": "display/layout.json",
  "pictures": { "display-0.png": "display/display-0.png", "display-0-safety.png": "display/safety-0.png" } }
```

`pictures` names each picture the layout uses, by the name the layout gives it, and the add-on file holding it. It takes the place of `picture`: a version 2 layout needs `pictures`, a version 1 layout refuses it, and the op needs `compat.launcher` of `>=1.13.112`.

A version 2 screen is one page, so 5 screens with every variant make 15 pages. A page holds 63 live nodes, since its picture is the 64th child of its group. The live values are the version 1 values, with `bias`, `diff`, `rpm`, `last`, `best` and `ers` bound to the plugin's leaves, plus `ahead`, `behind`, `aheadName`, `behindName`, `tyre`, `tyreAge`, `wearFL`..`wearRR`, `brakeFL`..`brakeRR`, `throttle`, `brake`, `flag`, `safetyDelta`, `sector1`..`sector3`, `pitTime`, `speedMph` and `left`, which the plugin fills. The alert's and the setting's text sits in its box, centred and inset; live text is upper case, as the stock LCD's is.

The build refuses the op, with a message that names the screen, when a layout has more than 5 screens, a variant inside a variant, a page over 63 live nodes, an area off the screen, a page that names a picture not in `pictures`, or a `pictures` entry the layout does not use (this one is a warning).

Page 0 shows when the plugin is not running, and the alert and setting stay hidden until it writes their leaves.

## What the build writes

Both archives get the same resources: the scene, the template and the string table are replaced, and the picture (BC7 sRGB), its material and binding, one fill material and binding per bar colour, and one clip per bar are added. The stock LCD's own geometry and texts are cleared or hidden, and the resources of the archives that nothing here touches are left byte for byte as the game has them.
