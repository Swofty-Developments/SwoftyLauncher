---
title: Image keys
description: The images of F1 Manager 2024 that an image record can replace, by key, such as a track's thumbnail or a team's logo.
---

# Image keys

An [`image`](/f1-manager-2024/registries/image) record names a game image by its key. `<track>` is a [TrackID](/f1-manager-2024/registries/track#slots), 1 to 26, and `<team>` a team's id.

```text
track.<track>.thumbnail     a track's thumbnail
team.logo.<team>            a team's logo
```

<!-- TODO(docs): STD.md names track.16.thumbnail and team.logo.<id> as examples; the uicore lane keeps the catalogue. Candidates from notes/TRACKDATA.md: the ten minimap variants (img/minimap/minimap<Country><Type>.svg), the circuit banner (UITextures/Tracks/<Country>), the circuit screens' background (Loading/Tracks/...), the flag (UITextures/Flags/flag<Country>) and the scenario image. List each key the catalogue has, with its size. -->

The game's teams, by id:

```text
1 Ferrari    2 McLaren    3 Red Bull Racing    4 Mercedes AMG Petronas F1    5 Alpine
6 Williams Racing    7 Haas F1    8 AlphaTauri    9 Alfa Romeo Racing    10 Aston Martin
```

These are the names in the game's database, `Teams.TeamName`.

<!-- TODO(docs): confirm team.logo keys take Teams.TeamID, and check the names the game shows for 8 and 9 (RB, Stake/Kick Sauber in 2024) against Teams.TeamNameLocKey. -->
