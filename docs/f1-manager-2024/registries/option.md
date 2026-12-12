---
title: option
description: An option record is a setting of the addon the player changes in the launcher, read in game from std.options. The options list in swofty.json stays valid and becomes option records.
---

# option

An `option` record is a setting the player changes in the launcher. In game, the addon reads the value from `std.options`.

```json [registry/options.json]
{
  "records": [
    {
      "registry": "option",
      "key": "corner",
      "data": {
        "type": "choice",
        "label": "Corner",
        "description": "Where the box sits in the race view.",
        "values": [
          { "value": "top-right", "label": "Top right" },
          { "value": "top-left", "label": "Top left" },
          { "value": "bottom-left", "label": "Bottom left" },
          { "value": "bottom-right", "label": "Bottom right" }
        ],
        "default": "top-right"
      }
    },
    {
      "registry": "option",
      "key": "show_flag",
      "data": { "type": "toggle", "label": "Show the flag", "description": "Show the current flag under the lap.", "default": true }
    },
    {
      "registry": "option",
      "key": "opacity",
      "data": { "type": "slider", "label": "Opacity", "min": 20, "max": 100, "step": 5, "default": 85 }
    }
  ]
}
```

```js
std.options.corner                  // "top-right", or the player's pick
std.option("opacity", 85)           // the value, or 85 when the addon has none
```

- The key is the option's id.
- **`type`**: `toggle`, `choice` or `slider`, as F1 25 addons' [option types](/reference/addons/settings#option-types).
- **`default`**: required. A boolean for `toggle`, a number for `slider`, one of `values` for `choice`.
- **`label`**, **`description`**: shown on the addon's page in the launcher.
- **`values`**: required for `choice`. Each is a string, or `{ "value", "label" }`.
- **`min`**, **`max`**: required for `slider`. **`step`** is optional.
- An option can switch a record on and off: see [Conditions](/f1-manager-2024/std/#conditions).
- **`hidden`**: `true` keeps the option out of the launcher's settings. The addon still reads its value: the default, unless something else sets it.

The `options` list in `swofty.json` stays valid: each entry becomes an `option` record with its `id` as the key.

An option changed in the launcher reaches the game at its next start: the value goes into the build. An option changed in game, on the addon's page in the **SWOFTY** menu, applies at once, and the records that depend on it with [`when`](/f1-manager-2024/std/#conditions) follow it straight away.

<!-- TODO(docs): from the uicore lane's schema (std/schemas/option.json, 9cd5fafff); launcher vs in-game from the lead. The in-game options on the addon's SWOFTY menu page are not in core/lib/menu.js yet (core.js has setOption and an option event, uncommitted); describe the page and add std.setOption and the option event to the runtime pages once committed. Check where the launcher shows F1 Manager 2024 options. -->
