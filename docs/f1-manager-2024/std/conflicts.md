---
title: Conflicts
description: When two records want one target, such as two tracks in one slot or two replacements for the timing tower, one rule picks the winner - the player's pick, then priority, then load order - and the launcher shows every conflict.
---

# Conflicts

Some registries have one target per key: one [`track`](/f1-manager-2024/registries/track) per slot, one replacement per [stock element](/f1-manager-2024/registries/ui-element). When two addons that are on want the same target, one rule picks the record that applies:

1. The player's pick in the launcher, when they made one.
2. Else the higher `priority`.
3. Else the later one in load order, lower in the Library.

```json
{
  "registry": "ui.element",
  "key": "race.timing_tower",
  "priority": 10,
  "data": { "mode": "replace", "component": "TimingTower" }
}
```

`priority` is a field of the record, next to `registry` and `key`. It is `0` unless given.

Every conflict is in the build summary, and the launcher shows it on the addon that loses, with the record that won:

```text
conflict: ui.element race.timing_tower: yourname.broadcast-tower (priority 10) replaces it; someone.tower is left out
```

<!-- TODO(docs): the conflict text, where the Library shows a losing record and how the player picks come from the build and launch lanes; check them, and add a screenshot. -->

Registries with no single target never conflict: any number of addons hide the same element or add `db` records. Two `db` records that change the same value both run, in load order, and the later value stays.
