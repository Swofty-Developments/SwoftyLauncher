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
- A key the game nests in another key shows the record's text too:

```text
[RACE_NAME_YEAR:Race=[RACE_NAME_16]:Year={2024}]
goes to the game as
[RACE_NAME_YEAR:Race=|Bahrain Reverse Grand Prix|:Year={2024}]
```

  The nested text loses any `|`, `[` and `]`.

The track keys are `TRACK_NAME_<id>`, `RACE_NAME_<id>`, `TRACK_COUNTRY_<id>` and `TRACK_CITY_<id>`, by [TrackID](/f1-manager-2024/registries/track#slots). A [`track`](/f1-manager-2024/registries/track) record sets its own name and country, and needs no `string` record for them.

<!-- TODO(docs): from the uicore lane's schema (std/schemas/string.json, committed) and games/f1_manager_24/core/std/strings.js (51356a712, the language from System.LanguageCode; nested keys fa8892ce4, not proven in game yet). A track record writes the track keys itself, as string records and into the game's Volta.locres (track 647ef6404). Open: the game's System.LanguageCode gives `cz` for Czech and `zh` for both Chinese, so a `cs` text never shows, and a track's `zh-Hans`, `zh-Hant` and `es-MX` translations become string-record languages the schema doesn't list (reported to the lead 00:30). -->
