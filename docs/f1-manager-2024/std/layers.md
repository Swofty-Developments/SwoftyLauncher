---
title: Layers
description: A layer changes another addon's record without touching its files. Layers merge field by field on top of the record, in load order, and never delete.
---

# Layers

A layer changes another addon's record without touching its files. It names the record by its full id and gives only the fields it changes:

```json [registry/bahrain-50.json]
{
  "records": [
    {
      "registry": "track",
      "layer": "swofty.f1m-bahrain-reverse/bahrain-reverse",
      "data": { "laps": 50, "name": "Bahrain Reverse Sprint" }
    }
  ]
}
```

With Bahrain Reverse and this addon on, the track is Bahrain Reverse as its author made it, with 50 laps and the new name.

- A layer has `layer` in place of `key`: the full id, `<addon id>/<key>`, of the record it changes.
- The fields merge one by one on top of the record. An object merges into the record's object; any other value replaces the record's value.
- Layers apply in load order, the Library's order: a layer lower in the Library applies after one above it.
- A layer never deletes a record or a field. To take a stock element away, add a [`ui.element`](/f1-manager-2024/registries/ui-element) record with `mode: "hide"`.
- A layer is left out with a warning when its record isn't there: the addon is off, or has no such record.

```text
warning: yourname.bahrain-50: registry/bahrain-50.json: record 1 layers swofty.f1m-bahrain-reverse/bahrain-reverse, which no addon that is on has
```

<!-- TODO(docs): STD.md fixes layers as a field-level merge in load order that never deletes; how lists merge (a track's minimap or art lists) and the warning text come from the build lane. Check both. -->
