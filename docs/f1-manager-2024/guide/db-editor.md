---
title: DB Editor
description: Edit an F1 Manager 2024 career save in the launcher. Drivers, staff, teams, facilities, the car, parts, the calendar, regulations and every other table of the save's database, with a backup before every save.
---

# DB Editor

The **DB Editor** tab, right of **Library**, edits an F1 Manager 2024 career save: its drivers, staff, teams, facilities, car, parts, calendar and regulations, and every other table of the career's database. Changes stay in the editor until **Save** writes the save, after a backup.

<!-- TODO(docs): the launcher page is not in code yet (career lane: core in packages/core/src/games/f1_manager_24/career/). Check every label on this page against it when it lands, and add its screenshot from /mnt/work/F1/f1m/proof/career/. -->

## Pick a save

The DB Editor lists the career saves in the game's save folder, newest first, with the manager's name, the team and the date:

```text
Windows   %LOCALAPPDATA%\F1Manager24\Saved\SaveGames\
Linux     <Steam library>/steamapps/compatdata/2591280/pfx/drive_c/users/steamuser/AppData/Local/F1Manager24/Saved/SaveGames/
```

`save0.sav`, `save1.sav` and on are the game's save slots, and `autosave.sav` its autosave. `customisation.sav` holds liveries and isn't listed.

Close the game before you save.

<!-- TODO(docs): check whether the page refuses to save while F1 Manager 2024 runs. -->

## Sections

Each section is a table of rows.

- **Career**: your first and last name, the team's balance and the board's confidence. The team, the date and the season are shown.
- **Drivers**: name, driver code, nationality, date of birth, team, seat, salary, contract end, retired, retirement age, morale, improvability, aggression, marketability, super licence, and every rating, such as **Cornering** or **Overtaking**.
- **Technical chiefs**, **Race engineers**, **Heads of aerodynamics**, **Sporting directors**: name, nationality, date of birth, team, salary, contract end, retirement, morale and every rating.
- **Teams**: each Formula 1 team's balance. Its drivers and salaries are shown.
- **Facilities**: each building of each team: level, condition and state.
- **Car performance**: each part on each team's car: the rating and value of every stat. Changing a rating moves its value with it.
- **Parts in stock**: each built part: its condition.
- **Calendar**: the races of this season: race day, track, weekend type, and rain, temperature and weather for practice, qualifying and the race. A race that has run is locked.
- **Regulations**: the current value of each regulation, between its lowest and highest.
- **All tables**: every table of the database, as it is.

## Change a value

Click a cell and type. A choice, such as a team or a nationality, takes a name from its list. A date takes `YYYY-MM-DD`. A percentage takes `55` or `55%`. A name is saved as the game saves the names of drivers you create, and can't hold `|`, `[` or `]`.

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

Every change is listed with its old value. Several changes made together apply together, or not at all.

## Save and discard

- **Save** copies the save into `$DATA/games/f1_manager_24/career-backups/` as `<date>-<time>-<file>`, such as `20261212-214500-save1.sav`, then writes the save. The game's load screen shows the new date, team, manager name and next race.
- **Discard** throws away every change since the save was opened or last saved.

The game's saves are in Steam Cloud. Steam uploads a saved change at its next sync, and the backups stay on this computer.

## Export and import

**Export** writes the career's database as a plain SQLite file, for another tool. **Import** takes a SQLite file back as the whole database. It must be an F1 Manager 2024 career database:

```text
career.db is not an F1 Manager 2024 career database (it has no Staff_BasicData table)
```

An import replaces every change made before it. **Save** writes it.

## Command line

```sh
swofty --game f1_manager_24 career list                                   # the career saves, newest first
swofty --game f1_manager_24 career show save1                             # the career and its sections
swofty --game f1_manager_24 career show save1 --section drivers --search Norris
swofty --game f1_manager_24 career show save1 --table Staff_BasicData --offset 200 --json
swofty --game f1_manager_24 career edit save1 teams 2 balance 150000000   # a section's field, by the row id show prints
swofty --game f1_manager_24 career set save1 Staff_DriverData 412 Aggression 80   # any table's cell, by its rowid
swofty --game f1_manager_24 career export save1 career.db
swofty --game f1_manager_24 career import save1 career.db
swofty --game f1_manager_24 career backups
```

A save is its name in the saves folder, such as `save1` or `autosave.sav`, or a path. `--dir` names another saves folder. `edit`, `set` and `import` back the save up and write it at once.

The section ids are `career`, `drivers`, `chiefs`, `engineers`, `aero`, `directors`, `teams`, `facilities`, `car`, `parts`, `calendar` and `regulations`.

<!-- TODO(docs): the career CLI is in the career lane's working tree, not committed yet; check the commands and examples against it. -->
