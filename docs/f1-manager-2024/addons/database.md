---
title: Database addons
description: A database addon changes F1 Manager 2024's game database, Volta, with SQL files and JSON db.set operations. The launcher merges every database addon into the player's own Volta at each build, in load order, and ships the result in the generated pak.
---

# Database addons

The game keeps its data, from drivers and teams to tracks and weather, in one SQLite database, `Volta`, inside `F1Manager24/Content/Database/Volta.uasset`. A database addon changes it with SQL files and JSON operations in `database/`. At every build, the launcher reads the player's own Volta, runs every database addon's changes on it in load order, and puts the result in the generated pak as `zzzz_swofty_P.utoc` and `.ucas`.

```text
yourname.wet-monaco/
├── swofty.json
└── database/
    ├── 01-tracks.sql
    └── 02-weather.json
```

```json [swofty.json]
{
  "id": "yourname.wet-monaco",
  "name": "Wet Monaco",
  "version": "1.0.0",
  "author": "Your Name",
  "description": "Monaco runs 80 laps and rains more often.",
  "kind": ["database"],
  "compat": { "game": "f1_manager_24" }
}
```

```sql [database/01-tracks.sql]
UPDATE Races_Tracks SET Laps = 80, SafetyCarChance = 0.95 WHERE Name = 'Monaco';
UPDATE Races_Tracks SET PitLaneTimeLoss = 24 WHERE TrackID = 6;
```

```json [database/02-weather.json]
{
  "ops": [
    { "op": "db.set", "table": "Races_Templates", "where": { "TrackID": 6 }, "values": { "RainMin": 0.4, "RainMax": 0.9 } },
    { "op": "db.set", "table": "Races_Templates", "where": { "TrackID": 6 }, "field": "TemperatureMax", "value": 21 }
  ]
}
```

## What changes

The merged database is the one the game reads to start something new: a new career copies it when you create it. A career you already have keeps its own copy, in its save. To change a career in progress, use the [DB Editor](/f1-manager-2024/guide/db-editor).

<!-- TODO(docs): confirm on the box which modes read Volta live (Grand Prix mode, Create a Season) and add them here. -->

## The files

The launcher runs every file in `database/` in name order:

- **`*.sql`**: every statement in the file, in turn.
- **`*.json`**: a list of operations, or `{ "ops": [...] }`.

Other files are left out.

## db.set

```json
{ "op": "db.set", "table": "Races_Tracks", "where": { "TrackID": 2 }, "field": "Laps", "value": 60 }
{ "op": "db.set", "table": "Races_Tracks", "where": { "Name": "Bahrain" }, "values": { "Laps": 60, "SafetyCarChance": 0.5 } }
```

- **`table`**: the table.
- **`where`**: the columns and values that pick the rows. Every row that matches changes.
- **`field`** and **`value`**, or **`values`**: what to set. A JSON `true` or `false` is `1` or `0`.

`db.set` that matches no row is an error.

## When a change fails

Each addon runs on its own. When one of its changes fails, all of that addon's changes are left out, the other addons still apply, and the build warns with the file and the statement:

```text
warning: yourname.wet-monaco: its database changes are left out: database/01-tracks.sql: statement 2: no such column: PitLaneTimes
warning: yourname.wet-monaco: its database changes are left out: database/02-weather.json: operation 1: db.set on Races_Templates matches no row where {"TrackID":60}
```

<!-- TODO(docs): replace both warnings with real output from a build on the box. -->

The launcher log names the addons that changed the database: `database: changed by yourname.wet-monaco`.

## Size

The merged database must be no larger than the game's own: the build then warns `the changed database is … bytes, more than the … the game's own holds` and leaves the database changes out. The launcher runs `VACUUM` after the changes.

<!-- TODO(docs): must not ship. The formats lane's zen writer (swofty_formats::unreal::zen, replace_byte_array resizes the export) is written; once the build lane's volta.rs uses it and its tests pass on the box, drop this section and say a database addon can add rows. -->

## Finding tables

`Volta` has 317 tables, such as `Races_Tracks`, `Races_Templates`, `Teams`, `Staff_BasicData` and `Staff_DriverData`. A career's database has the same tables, and the [DB Editor](/f1-manager-2024/guide/db-editor)'s **All tables** shows them with their columns.
