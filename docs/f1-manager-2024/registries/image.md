---
title: image
description: An image record replaces one of F1 Manager 2024's images by its image key, such as a track's thumbnail or a team's logo, with a PNG or SVG from the addon.
---

# image

An `image` record replaces a game image with a PNG or an SVG from the addon. Its key is an image key from the [catalogue](/f1-manager-2024/catalogues/images).

```json [registry/images.json]
{
  "records": [
    {
      "registry": "image",
      "key": "track.6.thumbnail",
      "data": { "file": "ui/swofty/addons/yourname.monaco-classic/monaco.png" }
    },
    {
      "registry": "image",
      "key": "team.logo.6",
      "data": { "file": "ui/swofty/addons/yourname.monaco-classic/williams-classic.svg" }
    }
  ]
}
```

- **`file`**: the image, a path in the addon.
- The game draws the image at the size of the one it replaces. Make it the same size and shape.
- One record per key applies. Two records on one key are a [conflict](/f1-manager-2024/std/conflicts).

A [`track`](/f1-manager-2024/registries/track) record brings its own minimaps and art, and needs no `image` record for them.

<!-- TODO(docs): from STD.md; the field name "file", where the file must live (under ui/ for Gameface to load it), the sizes per key and whether team.logo keys take a TeamID come from the uicore lane's catalogue. -->
