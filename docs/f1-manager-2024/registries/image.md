---
title: image
description: An image record replaces one of F1 Manager 2024's images by its image key, such as a track's banner or a team's logo, with a PNG or SVG from the addon.
---

# image

An `image` record replaces a game image with an image from the addon. Its key is an image key from the [catalogue](/f1-manager-2024/catalogues/images).

```json [registry/images.json]
{
  "records": [
    {
      "registry": "image",
      "key": "track.6.banner",
      "data": { "file": "monaco-banner.png" }
    },
    {
      "registry": "image",
      "key": "team.6.logo",
      "data": { "file": "img/williams-classic.svg" }
    }
  ]
}
```

- **`file`**: the image, a PNG, SVG, JPG or WebP file, as a path in the addon's folder `ui/swofty/addons/<id>/`.
- The game draws the image at the size of the one it replaces. Make it the same size and shape.
- One record per key applies. Two records on one key are a [conflict](/f1-manager-2024/std/conflicts).

A [`track`](/f1-manager-2024/registries/track) record brings its own minimaps and art, and needs no `image` record for them.

<!-- TODO(docs): from the uicore lane's schema (std/schemas/image.json, committed) and games/f1_manager_24/core/std/images.js (uncommitted). Check whether a second record on one key conflicts (images.js lets the later one win with a warning), and the sizes per key. -->
