---
title: DB Editor
description: Edit an F1 Manager 2024 career save in the launcher. Drivers, staff, teams, facilities, the car, parts, the calendar, regulations and every other table of the save's database, with a backup before every save.
---

# DB Editor

The **DB Editor** tab, right of **Library**, edits your F1 Manager 2024 careers: drivers, staff, teams, cars and the calendar, and every other table of a career's database. Changes stay in the editor until **Save** writes the save, after a backup.

<!-- TODO(docs): from the career lane's launcher page (apps/launcher/src/features/save_editor/, ef6475acf) and career core. The saves card is drawn from page.rs (describe, the card). proof/career/launcher-01-open.png shows swofty's private saves (his and a friend's names): don't publish it; add a screenshot taken with sample saves. -->

## Pick a save

**CAREER SAVES** lists the career saves in the game's saves folder, newest first. **Open** opens one.

```text
A  Alex Smith                                              [Open]
   McLaren
21 Mar, 2025 · Race 3 of 24
━━━━━─────────────────────────────────────────────────────────────
save2.sav · just now · 6.0 MB
```

Each card has the manager, the team, the career's date and race, a bar for how far the season has gone, the file, when it was saved and its size.

```text
Windows   %LOCALAPPDATA%\F1Manager24\Saved\SaveGames\
Linux     <Steam library>/steamapps/compatdata/2591280/pfx/drive_c/users/steamuser/AppData/Local/F1Manager24/Saved/SaveGames/
```

- `save0.sav`, `save1.sav` and on are the game's save slots, and `autosave.sav` its autosave. `customisation.sav` holds liveries and isn't listed.
- **Open saves folder** shows the folder, **Backups** the backups, and **Refresh** reads the folder again.
- With no folder, the page says **F1 Manager 2024's saves weren't found**: play the game once, save a career, and press **Refresh**. With a folder but no career save yet, it says **No career saves yet**.

## Sections

The sidebar groups the sections:

- **CAREER**
  - **Career**, one sheet of fields: your first and last name, the team's balance and the board's confidence. The team, the date and the season are shown.
- **PEOPLE**
  - **Drivers**: name, driver code, race number (shown; changing it waits for a box run), nationality, date of birth, team, seat, salary, contract end, the next contract's team, salary and end, retired, retirement age, morale, improvability, aggression, marketability, super licence, and every rating, such as **Cornering** or **Overtaking**.
  - **Technical chiefs**, **Race engineers**, **Heads of aerodynamics**, **Sporting directors**: name, nationality, date of birth, team, salary, contract end, the next contract's team, salary and end, retirement, morale and every rating.
- **TEAMS**
  - **Teams**: each Formula 1 team's balance. Its drivers and salaries are shown.
  - **Facilities**: each building of each team: level, condition and state. Condition is how worn a building is; 100% is new.
  - **Pit crew**: each team's pit crew: every rating.
  - **Car performance**: each part on each team's car: the figure and score of every stat the game uses. Figure is the stat in the game's own unit and Score its value out of 1000; changing the figure moves the score with it. The bars compare every team's score out of 100.
  - **Parts in stock**: each built part: its condition.
- **SEASON**
  - **Calendar**: the races of this season: race day, track, weekend type, and rain, temperature and weather for practice, qualifying and the race. Finished races can't be changed. Dates and tracks move before the season's first race; the weather changes any time.
  - **Race results**: this season's Formula 1 drivers in championship order: position, team, points, wins, and their finish in every race run, or `DNF`.
  - **Constructors**: this season's teams in championship order: position, points, wins, podiums, poles and retirements.
  - **Career records**: each driver's championships, starts, wins, podiums, poles, points, fastest laps and sprint wins.
  - **Race results**, **Constructors** and **Career records** are read only.
  - **Regulations**: the current value of each rule, between its lowest and highest.
- **DATABASE**
  - **All tables**: every table of the career's database as the game keeps it. It warns: `Not proven in game: an edit here may be undone or stop the game. The sections hold the edits a test run showed the game takes.`

**Search this section** keeps the rows that have every word of the search, with or without accents: `perez` finds Pérez. Names show as the game spells them.

## People

The **PEOPLE** sections show **Cards** or a **Table**. The cards are grouped by team, then **Without a team** and **Retired**, with **Your team** on yours. Click a card for the person's **PROFILE**, **CONTRACT**, **STATUS** and **RATINGS**.

The cards show each person's face and flag, and each team's logo, from your copy of the game. A person the game has no face for shows their initials on their team's colour. A driver's card shows their race number, such as `#44`. **Teams**, **Pit crew** and **Constructors** show each team's logo beside its row, and **Race results** and **Career records** each driver's face.

<!-- TODO(docs): faces, logos and flags from the career lane's career/art.rs and save_editor/people.rs (6c89329be, b137d56f5, a0ad66217); future contracts from 923437442. Add the screenshot once proof exists. -->

**Compare** on up to four people of a section puts their ratings **Side by side**, with their **Average**. **Clear** empties it.

With two drivers in **Compare**, **Swap seats** swaps their race seats: each takes the other's team, seat, car number and race engineer. Both must have a race seat, in the same series.

## Change a value

Click a value and type, then press Enter or click away. A choice, such as a team or a nationality, takes a name from its list. A date takes `YYYY-MM-DD`. A percentage takes `55` or `55%`. A name is saved as the game saves the names of drivers you create, and can't hold `|`, `[` or `]`.

The editor checks each change against the game's rules before it takes it:

```text
Staff_PerformanceStats.Val takes 0 to 100, not 140
Staff_Contracts.PosInTeam takes 1 to 20, not 0
Staff_DriverData.HasSuperLicense takes 0 or 1, not 2
Races.Day: 2026-03-08 is not in 2025
Regulations_Enum_Changes.CurrentValue takes 1 to 3, not 5
not saved: two drivers have seat 1 of Ferrari
not saved: a track is on the calendar of 2025 twice
Staff_Contracts row 412 would point at a row Teams doesn't have
```

A key column, which other rows point at, and binary data don't change.

## Save and discard

- **Save 3 changes**, one for each edit you made, copies the save into `$DATA/games/f1_manager_24/career-backups/` as `<date>-<time>-<file>`, such as `20261212-214500-save1.sav`, then writes the save: `save1 saved. The save it replaced is kept in the backups.` The game's load screen shows the new date, team, manager name and next race.
- **Discard** throws away every change since the save was opened or last saved.
- **All saves** goes back to the list.

Close the game before you save. While it runs, **Save** stops with `Close F1 Manager 2024 first: it keeps the career it has loaded and its next save would replace these changes.`

The game's saves are in Steam Cloud. Steam uploads a saved change at its next sync, and the backups stay on this computer.

## Export and import

**Export database** writes the career's database as a plain SQLite file, for another tool. **Import database** takes a SQLite file back as the whole database: `/home/you/save1.db is loaded in place of the career's database. Save to write it into the save.` It must be an F1 Manager 2024 career database:

```text
career.db is not an F1 Manager 2024 career database (it has no Staff_BasicData table)
```

An import replaces every change made before it.

## Command line

```sh
swofty --game f1_manager_24 career list                                   # the career saves, newest first
swofty --game f1_manager_24 career show save1                             # the career and its sections
swofty --game f1_manager_24 career show save1 --section drivers --search Norris
swofty --game f1_manager_24 career show save1 --table Staff_BasicData --offset 200 --json
swofty --game f1_manager_24 career edit save1 teams 2 balance 150000000   # a section's field, by the row id show prints
swofty --game f1_manager_24 career set save1 Staff_DriverData 412 Aggression 80   # any table's cell, by its rowid
swofty --game f1_manager_24 career swap save1 12 38                       # two people's seats, by the row ids show prints
swofty --game f1_manager_24 career add-row save1 drivers --from 12        # a copy of a row, without a team
swofty --game f1_manager_24 career remove-row save1 drivers 412          # someone with no contract and no record in the game
swofty --game f1_manager_24 career remove-race save1 6                    # a race off this season's calendar, by the row id show prints
swofty --game f1_manager_24 career add-race save1 Monaco                  # a track on it, on the free weekend nearest its usual one
swofty --game f1_manager_24 career add-race save1 Jeddah --date 2025-03-29
swofty --game f1_manager_24 career export save1 career.db
swofty --game f1_manager_24 career import save1 career.db
swofty --game f1_manager_24 career backups
```

A save is its name in the saves folder, such as `save1` or `autosave.sav`, or a path. `--dir` names another saves folder. `edit`, `set`, `swap`, `add-row`, `remove-row`, `add-race`, `remove-race` and `import` back the save up and write it at once.

`swap` takes two people of one kind. A free agent takes the other's seat.

The command line also makes edits no test run has shown the game takes yet, which the tab doesn't offer. `show` marks a field the tab offers with `*` and one it doesn't with `?`, and `edit` warns on one:

```text
note: no box run has shown F1 Manager 2024 takes a change of Colour yet
```

Adding and removing rows, races included, is in that group.

`add-race` and `remove-race` change the current season's calendar before its first race. A season has at most 24 races, at least 6 days apart. A track goes on when the game has a race weekend for it, with that weekend's weather:

```text
the 2025 season has started: races are added and taken off before its first race
the 2025 calendar has 24 races, the most the game runs: take one off first
the game has no race weekend for Paul Ricard
```

<!-- TODO(docs): add-race and remove-race from the career lane's apps/cli/src/commands/career.rs (a4b38ce16) and core career/calendar.rs (a4fd99430); add-row, remove-row, the */? marks and the proof gate from ff669c12e, e05d336e7 and e4b1f2b60; dates as the game's top bar writes them 8aac3458e, edits counted on Save 1d22d2834, accent-free search and the game's name spellings a7baae470, decimals a1077ada4; the race number's setter is 8ee15e6f7, held back (unproven) until a box run; Figure/Score from eb7e67028 and e35d7555b, the Career sheet from 75e309cb1 (the tab shows New person, copy, remove and Take the seat only once rows are proven; none are yet). Add the tab's controls when a box run proves them. -->

The section ids are `career`, `drivers`, `chiefs`, `engineers`, `aero`, `directors`, `teams`, `facilities`, `pitcrew`, `car`, `parts`, `calendar`, `results`, `constructors`, `records` and `regulations`.

