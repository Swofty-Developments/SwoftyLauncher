---
title: db
description: A db record changes F1 Manager 2024's own database for new careers, with SQL, a set or an insert. Each record runs on its own and a failing one is left out with a warning.
---

# db

A `db` record changes the game's own database, `Volta`: drivers, teams, tracks, weather, anything the game keeps there. New careers copy it. A career that already exists keeps its own database, see [Scopes](/f1-manager-2024/std/scopes).

```json [registry/db.json]
{
  "records": [
    {
      "registry": "db",
      "key": "monaco-laps",
      "data": { "set": { "table": "Races_Tracks", "where": { "TrackID": 6 }, "values": { "Laps": 80, "SafetyCarChance": 0.95 } } }
    },
    {
      "registry": "db",
      "key": "wet-monaco",
      "data": {
        "sql": [
          "UPDATE Races_Templates SET RainMin = 0.4, RainMax = 0.9 WHERE TrackID = 6",
          "UPDATE Races_Templates SET TemperatureMax = 21 WHERE TrackID = 6"
        ]
      }
    },
    {
      "registry": "db",
      "key": "sochi-weather",
      "data": {
        "insert": {
          "table": "Races_Templates",
          "values": {
            "TrackID": 16, "RainMin": 0.05, "RainMax": 0.3, "TemperatureMin": 16, "TemperatureMax": 24,
            "WeekOfYear": 38, "TemperatureSkew": 0, "WeekendType": 0, "StartingWeekDay": 4, "Disabled": 0
          }
        }
      }
    },
    {
      "registry": "db",
      "key": "names",
      "data": { "sql": "db/names.sql" }
    }
  ]
}
```

```sql [db/names.sql]
UPDATE Staff_BasicData SET FirstName = '[STRING_LITERAL:Value=|Lando|]', LastName = '[STRING_LITERAL:Value=|Norris Jr|]' WHERE StaffID = 12;
```

- **`set`**: `table`, `where` (the columns and values that pick the rows) and `values` (what to set). Every row that matches changes. A `set` that matches no row fails.
- **`sql`**: a list of statements, or the path of a `.sql` file in the addon. The statements run in order.
- **`insert`**: `table` and `values`, one new row.

A JSON `true` or `false` is `1` or `0`. Names in the game's tables are localisation keys, such as `[StaffName_Surname_Norris]`. A name of your own is `[STRING_LITERAL:Value=|Text|]`, as the game writes the names of drivers you create.

<!-- TODO(docs): set/sql/insert are from STD.md; their exact shape (wrapped in data as here, or with an "op" field), the insert of several rows and whether insert replaces an existing key come from the build lane's schema (games/f1_manager_24/std/schemas/db.json). The build today reads database/*.sql and database/*.json (op db.set) per addon instead; drop that once records replace it. -->

## When a record fails

Each record runs on its own. A record that fails is left out with a warning, and every other record still applies:

```text
warning: yourname.wet-monaco: db wet-monaco: statement 2: no such column: TemperatureMaximum
warning: yourname.wet-monaco: db monaco-laps: set on Races_Tracks matches no row where {"TrackID":60}
```

<!-- TODO(docs): replace both warnings with real ones from a build on the box. -->

Records run in load order, and within an addon in the order of its record files and records. Two records that change the same value both run, and the later value stays.

## Size

The changed database must be no larger than the game's own: the build then warns `the changed database is … bytes, more than the … the game's own holds` and leaves the database changes out. The launcher runs `VACUUM` after the records.

<!-- TODO(docs): must not ship. The formats lane's zen writer (swofty_formats::unreal::zen, replace_byte_array resizes the export) is written; once the build lane's volta.rs uses it and its tests pass on the box, drop this section and say a record can add rows freely. -->

## Finding tables

`Volta` has 317 tables, such as `Races_Tracks`, `Races_Templates`, `Teams`, `Staff_BasicData` and `Staff_DriverData`. A career's database has the same tables, and the [DB Editor](/f1-manager-2024/guide/db-editor)'s **All tables** shows them with their columns.
