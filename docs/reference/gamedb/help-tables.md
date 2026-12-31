# Hint and tutorial tables

These tables hold the texts that explain the game: the hints on a loading screen, the tutorials, the help pages and the facts about a track. An addon changes them with [database operations](/reference/ops/database).

Every value below is the stock value of the shipping database. Meanings come from the field names, unless a row says otherwise.

::: warning Not tested in game
None of these values has been changed in game yet. A row counts for the whole game, so it also changes the modes your addon doesn't touch. For your own season add rows of its own, and leave the game's rows as they are.
:::

The tables hold keys, not text. A key such as `lng_hint_settings_001_body` is a line of the language file. To write your own text give the row a key of your own and add the text to the language file.

## Hints

`player_hints.hint` has 237 hints for the loading screens. A hint has a `title` and a `body`, and says where it can come up:

| Field | What it limits |
|---|---|
| `game_mode_setup` | The setup modes |
| `game_mode_championship` | The careers and the Grand Prix mode |
| `championships`, `championship_events` | The championships |
| `game_mode`, `game_mode_time_trial` | Other modes |
| `meta_mode_must_be_active` | A mode such as the 2026 season |

By the first part of the label:

| Group | Hints |
|---|---|
| `track_f1` | 69 |
| `dc` | 35 |
| `mt` | 35 |
| `settings` | 30 |
| `career` | 27 |
| `experience` | 26 |
| `f1w` | 15 |

A setup mode of your own isn't in any of these lists, so the hints for `f1` probably don't show there. Add its name to `game_mode_setup` to get them.

## Tutorials

`tutorials.tutorial` has 105 tutorials with 240 slides in `tutorialSlide`. A slide has a `title`, a `description`, a picture (`image`) and a voice line (`audio`). `show_in_tutorial_screen` and `tutorial_screen_order` put a tutorial in the list of the career's laptop.

`tutorial_steps.tutorialSteppedCollection.tutorialStepped` holds the guided tours, in which the game explains a screen step by step:

| `tutorial_grouping` | Tours |
|---|---|
| `My_Team` | 69 |
| `F1_World` | 30 |
| `My_Team_Seasonal` | 27 |
| `Team_HQ` | 25 |
| `My_Team_Setup` | 19 |
| `Driver_Career` | 13 |
| `My_Team_Stop_Time` | 9 |
| `Flashbacks` | 5 |
| `Team_HQ_Two_Players` | 3 |
| `Two_Player_Career` | 2 |
| `None` | 1 |

A tour starts when all of its `tutorial_triggers` are true. The triggers are in `tutorial_steps.triggers.tutorialTrigger`.

## Help pages

`virtual_help_tutorials.topic` holds the help of a mode, by category:

| Topic | Categories | Articles |
|---|---|---|
| `my_team` | `overview`, `facilities`, `owner`, `r_and_d`, `renown_and_form`, `contracts`, `finances`, `race_day_management` | 31 |
| `my_team_om_xm` | `overview`, `facilities`, `owner`, `r_and_d`, `renown_and_form`, `contracts`, `finances`, `race_day_management` | 31 |

## Facts about a track

`track_trivia.TrackTriviaTrack` has a row for 32 tracks, with 218 facts in `TrackTriviaTrivia`. The labels say what a fact is about: `TrackTrivia_…` the track and `CountryTrivia_…` the country.

A track of your own needs a row with its code in `track`. Without one it has no facts.

## News

`news.categories.Category` holds the kinds of news in the main menu. A kind can go after a time, in seconds:

| Row | `CategoryDisabledAfter.time` |
|---|---|
| `Generic` | - |
| `PaddockPass` | - |
| `Esports` | - |
| `RaceNet` | 604,800 |
| `Sale` | - |
| `Gameplay` | - |
| `Mail` | - |

604,800 seconds are a week.

## Example

A hint that only shows in the setup mode `f1`:

```json
{
  "ops": [
    { "op": "set", "select": "player_hints.hint[_metadata_=settings_001]",
      "field": "game_mode_setup", "value": "f1" }
  ]
}
```

Never remove a row: the game reads them all and [crashes on a missing key](/reference/gamedb/reading#missing-keys).

## See also

- [Game mode and session tables](/reference/gamedb/game-mode-tables) for the setup modes.
- [Key schema](/reference/gamedb/schema) for the fields of the main tables, and `re/db/db_keys.tsv` for the code that reads a key.
