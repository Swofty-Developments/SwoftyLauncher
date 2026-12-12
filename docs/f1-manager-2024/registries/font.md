---
title: font
description: A font record registers a font file from the addon under a family name, for use in the addon's CSS.
---

# font

A `font` record registers a font file from the addon. Its key is the family name the addon's CSS uses.

```json [registry/fonts.json]
{
  "records": [
    {
      "registry": "font",
      "key": "TowerSans",
      "data": {
        "faces": [
          { "file": "ui/swofty/addons/yourname.tower/fonts/TowerSans-Regular.ttf" },
          { "file": "ui/swofty/addons/yourname.tower/fonts/TowerSans-Bold.ttf", "weight": "bold" },
          { "file": "ui/swofty/addons/yourname.tower/fonts/TowerSans-Italic.ttf", "style": "italic" }
        ]
      }
    }
  ]
}
```

```css [ui/swofty/addons/yourname.tower/main.css]
.tower-row { font-family: TowerSans; }
.tower-row .position { font-weight: bold; }
```

- **`faces`**: one entry per font file of the family.
  - **`file`**: the font file, a path in the addon.
  - **`weight`**, **`style`**: the weight and style this file is, `normal` unless given.
- Pick a family name no other addon uses: start it with your addon's name. The game's own fonts are `F1Font`, `DisplayFont` and `ParagraphFont`. A record with one of their names replaces the game's font.

<!-- TODO(docs): from STD.md ("registers a font file for use in the addon's CSS"); file, weight and style follow today's api.fonts.register(family, path, { weight, style }). The faces list is this page's reading of a family key with several files; check the schema. -->
