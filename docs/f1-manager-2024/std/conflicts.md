---
title: Conflicts
description: When two records want one target, such as two tracks in one slot or two replacements for the timing tower, one rule picks the winner - the player's pick, then priority, then load order - and the launcher shows every conflict.
---

# Conflicts

Some registries have one target: one [`track`](/f1-manager-2024/registries/track) per slot, one replacement or overlay per [stock element](/f1-manager-2024/registries/ui-element), one [`string`](/f1-manager-2024/registries/string), [`image`](/f1-manager-2024/registries/image) or [`font`](/f1-manager-2024/registries/font) per key. When two addons that are on want the same target, one rule picks the record that applies:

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

`priority` is a field of the record, next to `registry` and `key`: a whole number, `0` unless given. A layer has none.

Every conflict is a warning in the build summary, with the addons that claim the target in load order and why the winner has it:

```text
ui.element race.timing_tower is claimed by someone.tower and yourname.broadcast-tower; yourname.broadcast-tower has it as its priority is the highest
track sochi is claimed by yourname.bahrain-reverse and someone.portimao; someone.portimao has it as it loads later
string TRACK_NAME_16 is claimed by yourname.bahrain-reverse and someone.portimao; yourname.bahrain-reverse has it as the player picked it
```

The launcher keeps the player's picks in `picks.json`. A pick holds while the picked addon still claims the target.

Two records with one key in one addon and one registry are no conflict: the second is left out.

<!-- TODO(docs): the warning text is from the build lane's build/records.rs (cdd295669); the conflict UI and picks from the launch lane's efefc4c08 ("show f1 manager 2024 addon conflicts and keep the player's pick"). Describe where the Library shows a conflict and how the player picks, and add a screenshot. -->

Registries with no single target never conflict: any number of addons hide the same element or add `db` records. Two `db` records that change the same value both run, in load order, and the later value stays.
