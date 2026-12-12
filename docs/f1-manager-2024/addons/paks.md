---
title: Pak addons
description: A pak addon ships prebuilt Unreal pak files for F1 Manager 2024 in paks/. The launcher places each pak set in the game's ~mods folder as it is, under a name that keeps the Library's load order.
---

# Pak addons

A pak addon is kind `pak`: prebuilt Unreal pak files in `paks/`, such as a livery pack cooked in the Unreal editor. The launcher places each set in the game's `~mods/` folder as it is, renamed to keep the Library's load order.

```text
yourname.livery-pack/
├── swofty.json
└── paks/
    ├── LiveryPack_P.pak
    ├── LiveryPack_P.utoc
    ├── LiveryPack_P.ucas
    └── LiveryPackFonts_P.pak
```

```json [swofty.json]
{
  "id": "yourname.livery-pack",
  "name": "Livery Pack",
  "version": "1.0.0",
  "author": "Your Name",
  "description": "Ten team liveries.",
  "kind": ["pak"],
  "compat": { "game": "f1_manager_24" }
}
```

With the addon third in the Library, **Play** places:

```text
F1Manager24/Content/Paks/~mods/
├── zzzz_swofty_P.pak                            the generated set
├── zzzz_swofty_3_yourname.livery-pack_1_P.pak   paks/LiveryPack_P.*
├── zzzz_swofty_3_yourname.livery-pack_1_P.utoc
├── zzzz_swofty_3_yourname.livery-pack_1_P.ucas
└── zzzz_swofty_3_yourname.livery-pack_2_P.pak   paks/LiveryPackFonts_P.pak
```

- A set is the `.pak`, `.utoc` and `.ucas` files with one name in `paks/`, not in a subfolder.
- The name is `zzzz_swofty_<place>_<id>_P`, with the set's number after the id when the addon has more than one. A `_` in the id becomes `-`.
- The game mounts paks later in the alphabet over earlier ones: an addon lower in the Library wins over one above it.

The game's base files are encrypted and compressed. A mod pak loads unencrypted and uncompressed: cook it with the game's Unreal version, 5.1.1, and pack it without encryption.

For interface changes, make a [UI addon](./); for data, a [database addon](./database). Those merge with other addons. Two paks that replace one game file clash, and the later one wins.

<!-- TODO(docs): check the mount order claim (later name wins) on the box, and whether the build warns when two pak addons ship the same game path. -->
