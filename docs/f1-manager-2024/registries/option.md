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
std.options.corner      // "top-right", or the player's pick
std.options.show_flag   // true
```

- The key is the option's id.
- **`type`**: `toggle`, `choice` or `slider`, as F1 25 addons' [option types](/reference/addons/settings#option-types).
- **`label`**, **`description`**: shown in the launcher.
- **`default`**: the value until the player changes it.

The `options` list in `swofty.json` stays valid: each entry becomes an `option` record with its `id` as the key. A changed value applies from the next start of the game.

<!-- TODO(docs): from STD.md and today's options (the hello-weekend example's swofty.json; F1 25's toggle/choice/slider). Check the slider fields (min, max, step) against the schema, and where the launcher shows F1 Manager 2024 options. -->
