---
title: Scopes
description: Records change the game, never a player's saves. db and track records reach new careers; existing careers keep their own database until the player changes it in the DB Editor.
---

# Scopes

Records change the game, never a player's saves. This is the standard library's isolation: turning an addon on or off never changes a career the player already has.

- **`db` records** change the game's own database. A new career copies that database when it starts, with the changes. A career that already exists keeps its own copy, in its save.
- **`track` records** fill a slot in the game. Their database rows, such as laps and length, reach new careers the same way.
- **The runtime registries**, such as `string`, `image` and `ui.element`, apply in game while the addon is on, in every career.

To change a career in progress, the player uses the [DB Editor](/f1-manager-2024/guide/db-editor).

<!-- TODO(docs): STD.md plans a save scope (an opt-in for records that change saves) after 1.0; add it here when it exists. Confirm on the box which game modes read the game's database live (Grand Prix mode, Create a Season). -->
