---
title: string
description: A string record replaces one of F1 Manager 2024's strings by its localisation key, such as a track's or a race's name, in each language.
---

# string

A `string` record replaces a game string by its localisation key, in each language the record gives.

```json [registry/strings.json]
{
  "records": [
    {
      "registry": "string",
      "key": "TRACK_NAME_16",
      "data": { "en": "Bahrain International Circuit (Reverse)", "de": "Bahrain International Circuit (Rückwärts)" }
    },
    {
      "registry": "string",
      "key": "RACE_NAME_16",
      "data": { "en": "Bahrain Reverse Grand Prix" }
    },
    {
      "registry": "string",
      "key": "TRACK_COUNTRY_16",
      "data": { "en": "Bahrain" }
    }
  ]
}
```

- The key is the game's localisation key without its brackets: the game shows `[TRACK_NAME_16]` as the name of the track in slot 16.
- `en` is required. A language the record doesn't give shows the `en` text. The game's language picks the text.
- The languages: `en`, `de`, `fr`, `es`, `it`, `pt`, `nl`, `pl`, `cs`, `hu`, `ru`, `tr`, `fi`, `sv`, `no`, `da`, `ja`, `ko`, `zh` and `th`.
- One record per key applies. Two records on one key are a [conflict](/f1-manager-2024/std/conflicts).

The track keys are `TRACK_NAME_<id>`, `RACE_NAME_<id>`, `TRACK_COUNTRY_<id>` and `TRACK_CITY_<id>`, by [TrackID](/f1-manager-2024/registries/track#slots). A [`track`](/f1-manager-2024/registries/track) record sets its own name and country, and needs no `string` record for them.

<!-- TODO(docs): from the uicore lane's schema (std/schemas/string.json, committed) and games/f1_manager_24/core/std/strings.js (uncommitted, the language from System.LanguageCode). Check whether string has a single winner and whether a track record writes the track keys itself. -->
