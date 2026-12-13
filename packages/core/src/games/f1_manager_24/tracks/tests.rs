use std::path::{Path, PathBuf};

use rusqlite::Connection;
use serde_json::{Value, json};
use swofty_formats::unreal::iostore::StoreEntry;
use swofty_formats::unreal::locres::{Entry, LocMeta, LocRes, key_hash};
use swofty_formats::unreal::zen::Package as Zen;

use super::*;
use crate::games::NotReady;
use crate::games::f1_manager_24::build::addons::Kind;
use crate::games::f1_manager_24::build::records::Resolved;
use crate::games::f1_manager_24::build::stock::{self, Paks, Stock};
use crate::games::f1_manager_24::volta;

struct Dir(PathBuf);

impl Dir {
    fn new(tag: &str) -> Self {
        let dir = std::env::temp_dir().join(format!("swofty-f1m-tracks-{tag}-{}", std::process::id()));
        std::fs::remove_dir_all(&dir).ok();
        std::fs::create_dir_all(&dir).unwrap();
        Self(dir)
    }

    fn file(&self, rel: &str, bytes: &[u8]) {
        let path = self.0.join(rel);
        std::fs::create_dir_all(path.parent().unwrap()).unwrap();
        std::fs::write(path, bytes).unwrap();
    }
}

impl Drop for Dir {
    fn drop(&mut self) {
        std::fs::remove_dir_all(&self.0).ok();
    }
}

fn addon(dir: &Path) -> OnAddon {
    OnAddon {
        id: "swofty.f1m-bahrain-reverse".into(),
        name: "Bahrain Reverse".into(),
        version: "0.1.0".into(),
        author: "Swofty".into(),
        kinds: vec![Kind::Track],
        entry: None,
        option_list: Vec::new(),
        saved: Default::default(),
        dir: dir.to_path_buf(),
        native: Vec::new(),
    }
}

fn record(on: &OnAddon, data: Value) -> Record {
    Record::new(
        on,
        (0, 0),
        "track",
        "bahrain-reverse",
        data,
        "registry/track.json",
    )
}

fn planned<'a>(r: &'a Record, on: &'a OnAddon) -> Planned<'a> {
    let track: Track = serde_json::from_value(r.data.clone()).unwrap();
    Planned {
        record: r,
        slot: Slot::by_key(&track.slot).unwrap(),
        base: Slot::by_key(&track.base).unwrap(),
        track,
        addon: on,
        index: 0,
    }
}

fn schema() -> Value {
    serde_json::from_str(include_str!(
        "../../../../../../games/f1_manager_24/std/schemas/track.json"
    ))
    .unwrap()
}

fn keys(v: &Value) -> Vec<String> {
    v["enum"]
        .as_array()
        .unwrap()
        .iter()
        .map(|k| k.as_str().unwrap().to_owned())
        .collect()
}

#[test]
fn the_slots_are_the_schemas_in_id_order() {
    let schema = schema();
    let p = &schema["properties"];
    let all: Vec<String> = SLOTS
        .iter()
        .map(|s| s.key)
        .chain(["new"])
        .map(str::to_owned)
        .collect();
    let raced: Vec<String> = SLOTS
        .iter()
        .filter(|s| s.raced)
        .map(|s| s.key.to_owned())
        .collect();
    assert_eq!(keys(&p["slot"]), all);
    assert_eq!(keys(&p["base"]), raced);
    assert_eq!(keys(&p["calendar"]["properties"]["replaces"]), raced);
    for (i, s) in SLOTS.iter().enumerate() {
        assert_eq!(s.id as usize, i + 1, "{}", s.key);
    }
    assert_eq!(SLOTS.iter().filter(|s| !s.raced).count(), 2);
}

#[test]
fn the_schema_takes_cooked_levels_by_package_name() {
    use crate::games::f1_manager_24::build::schema::check;
    let schema = schema();
    let with =
        |levels: Value| json!({ "slot": "paul_ricard", "base": "bahrain", "name": "X", "levels": levels });
    let jerez = "/Game/SwoftyTracks/Jerez/Lvl_Jerez";
    assert_eq!(check(&schema, &with(json!({ "add": [jerez] }))), Ok(()));
    assert_eq!(
        check(&schema, &with(json!({ "add": [jerez], "keep": [] }))),
        Ok(())
    );
    assert!(check(&schema, &with(json!({ "add": [] }))).is_err());
    assert!(check(&schema, &with(json!({ "keep": ["Lighting"] }))).is_err());
    assert!(
        check(
            &schema,
            &with(json!({ "add": ["/Game/Swofty.Tracks/Lvl_Jerez"] }))
        )
        .is_err()
    );
    for bad in [
        "/Engine/Lvl_Jerez",
        "/Game//Jerez/Lvl_Jerez",
        "/Game/SwoftyTracks/Jerez/",
        "/Game/",
        "/Game",
    ] {
        assert!(check(&schema, &with(json!({ "add": [bad] }))).is_err(), "{bad}");
        assert!(!tiles::level_name_ok(bad), "{bad}");
    }
    assert!(tiles::level_name_ok(jerez));
    let track: Track = serde_json::from_value(with(json!({ "add": [jerez] }))).unwrap();
    assert_eq!(track.levels.unwrap().keep(), ["Lighting_High", "Lighting_Mobile"]);
}

#[test]
fn the_schema_takes_a_cameras_file() {
    use crate::games::f1_manager_24::build::schema::check;
    let schema = schema();
    let with =
        |cameras: Value| json!({ "slot": "paul_ricard", "base": "bahrain", "name": "X", "cameras": cameras });
    assert_eq!(check(&schema, &with(json!("cameras/jerez.cameras.json"))), Ok(()));
    assert!(check(&schema, &with(json!("cameras/jerez.txt"))).is_err());
    assert!(check(&schema, &with(json!(3))).is_err());
    let track: Track = serde_json::from_value(with(json!("cameras/x.json"))).unwrap();
    assert_eq!(track.cameras.as_deref(), Some("cameras/x.json"));
    let track: Track =
        serde_json::from_value(json!({ "slot": "bahrain", "base": "bahrain", "name": "X" })).unwrap();
    assert_eq!(track.cameras, None);
}

#[test]
fn a_track_runs_its_sessions_by_day_or_night() {
    use crate::games::f1_manager_24::build::schema::check;
    let schema = schema();
    let with =
        |time: Value| json!({ "slot": "paul_ricard", "base": "bahrain", "name": "X", "time_of_day": time });
    let read = |v: Value| serde_json::from_value::<Track>(v).unwrap().time_of_day;
    for (time, want) in [("day", TimeOfDay::Day), ("night", TimeOfDay::Night)] {
        assert_eq!(check(&schema, &with(json!(time))), Ok(()), "{time}");
        assert_eq!(read(with(json!(time))), Some(want));
    }
    for bad in [json!("dusk"), json!("Day"), json!(true)] {
        assert!(check(&schema, &with(bad.clone())).is_err(), "{bad}");
    }
    assert_eq!(
        read(json!({ "slot": "sochi", "base": "bahrain", "name": "X" })),
        None
    );
}

#[test]
fn a_slot_names_its_level() {
    let s = Slot::by_key("montreal").unwrap();
    assert_eq!(
        s.package(),
        "/Game/Circuits/GillesVilleneuve/Lvl_GillesVilleneuve"
    );
    assert_eq!(
        s.level(),
        "F1Manager24/Content/Circuits/GillesVilleneuve/Lvl_GillesVilleneuve.umap"
    );
    assert_eq!(Slot::by_key("nowhere"), None);
}

#[test]
fn a_new_id_is_count_or_a_swofty_name_with_its_own_level() {
    let count = Slot::new_id(COUNT_ID).unwrap();
    assert_eq!((count.name, count.key, count.raced), ("COUNT", "new_27", false));
    assert!(count.is_new() && !count.native());
    let s = Slot::new_id(29).unwrap();
    assert_eq!(s.name, "Swofty29");
    assert_eq!(s.package(), "/Game/Circuits/Swofty29/Lvl_Swofty29");
    assert!(s.native());
    assert!(std::ptr::eq(s, Slot::new_id(29).unwrap()));
    assert_eq!(Slot::new_id(LAST_ID).unwrap().name, "Swofty127");
    for no in [0, 26, MAX_ID, LAST_ID + 1] {
        assert_eq!(Slot::new_id(no), None, "{no}");
    }
    let track = |v: Value| {
        serde_json::from_value::<Track>(v)
            .unwrap()
            .slots()
            .map(|(s, _)| s.id)
    };
    assert_eq!(
        track(json!({ "slot": "new", "id": 29, "base": "bahrain", "name": "T" })).unwrap(),
        29
    );
    assert!(track(json!({ "slot": "new", "base": "bahrain", "name": "T" })).is_err());
    assert!(track(json!({ "slot": "new", "id": 28, "base": "bahrain", "name": "T" })).is_err());
    assert!(!SLOTS.iter().any(Slot::is_new));
}

#[test]
fn a_track_reads_its_layout() {
    let read = |v: Value| serde_json::from_value::<Track>(v).unwrap().layout();
    let base = json!({ "slot": "sochi", "base": "bahrain", "name": "X" });
    assert_eq!(read(base.clone()), Layout::Base);
    let mut v = base.clone();
    v["layout"] = json!("reverse");
    assert_eq!(read(v.clone()), Layout::Reverse);
    v["layout"] = json!("lines/x.bin");
    assert_eq!(read(v), Layout::File("lines/x.bin".into()));
}

fn stock_db(dir: &Dir) -> Vec<u8> {
    let path = dir.0.join("stock.db");
    std::fs::remove_file(&path).ok();
    let c = Connection::open(&path).unwrap();
    c.execute_batch(
        "CREATE TABLE Races_Tracks (TrackID INTEGER PRIMARY KEY, Name TEXT, CountryID INTEGER, Laps INTEGER,
            FirstRace INTEGER, TrackLength REAL, TypeOfTrack INTEGER, FastestLap REAL, FastestLapDriverID INTEGER, FastestLapYear INTEGER,
            SafetyCarChance REAL, PitLaneTimeLoss REAL, GreenFlagTimeLoss REAL, SafetyCarTimeLoss REAL,
            StartFinishLineOffset REAL, SprintLaps INTEGER, IsF2Race INTEGER, IsF3Race INTEGER);
         INSERT INTO Races_Tracks VALUES (2, 'Bahrain', 12, 57, 2004, 5.412, 2, 91.447, 259, 2005, 0.71, 22, 20, 16, 0.246, 19, 1, 1);
         INSERT INTO Races_Tracks VALUES (16, 'Sochi', 139, 53, 2014, 5.848, 2, 95.761, 1, 2019, 0.86, 26, 24, 17, 0, 18, 0, 0);
         CREATE TABLE Races_Templates (TrackID INTEGER PRIMARY KEY, RainMin REAL, RainMax REAL, TemperatureMin REAL,
            TemperatureMax REAL, WeekOfYear INTEGER, TemperatureSkew REAL, WeekendType INTEGER,
            StartingWeekDay INTEGER, Disabled INTEGER NOT NULL DEFAULT 0);
         INSERT INTO Races_Templates VALUES (2, 0, 0, 18.9, 26.2, 8, 0, 0, 3, 0);
         CREATE TABLE Parts_RecommendedTrackStats (TrackID INTEGER, CarStat INTEGER, IsCrucial INTEGER,
            FOREIGN KEY (TrackID) REFERENCES Races_Tracks (TrackID));
         INSERT INTO Parts_RecommendedTrackStats VALUES (2, 1, 1), (2, 4, 0), (16, 9, 1);
         CREATE TABLE Races_Strategies (StrategyID INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL, DriverID INTEGER,
            StintID INTEGER, TrackID INTEGER, EndingLap INTEGER, FOREIGN KEY (TrackID) REFERENCES Races_Tracks (TrackID));
         INSERT INTO Races_Strategies VALUES (1, 7, 1, 2, 20), (2, 7, 2, 2, 57), (3, 7, 1, 16, 53);
         CREATE TABLE Races (RaceID INTEGER PRIMARY KEY, SeasonID INTEGER, TrackID INTEGER,
            FOREIGN KEY (TrackID) REFERENCES Races_Tracks (TrackID));
         INSERT INTO Races VALUES (27, 2021, 2), (18, 2021, 16), (40, 2019, 16);
         CREATE TABLE Races_Results (RaceID INTEGER, FinishingPos INTEGER, DriverID INTEGER,
            FOREIGN KEY (RaceID) REFERENCES Races (RaceID));
         INSERT INTO Races_Results VALUES (27, 1, 7), (40, 1, 7);
         CREATE TABLE Player_Record (FirstWinTrackID INTEGER, FOREIGN KEY (FirstWinTrackID) REFERENCES Races_Tracks (TrackID));
         INSERT INTO Player_Record VALUES (2);
         CREATE TABLE Board_Confidence_RaceHistory (Day INTEGER PRIMARY KEY NOT NULL, TrackID INTEGER NOT NULL,
            Performance INTEGER NOT NULL, FOREIGN KEY (TrackID) REFERENCES Races_Tracks (TrackID));
         INSERT INTO Board_Confidence_RaceHistory VALUES (45550, 2, 3);",
    )
    .unwrap();
    drop(c);
    std::fs::read(path).unwrap()
}

fn track_tables(dir: &Dir) -> Vec<tables::Table> {
    let path = dir.0.join("tables.db");
    std::fs::write(&path, stock_db(dir)).unwrap();
    tables::track_tables(&Connection::open(path).unwrap()).unwrap()
}

fn applied(dir: &Dir, changes: &[Named]) -> Connection {
    let out = volta::apply(&stock_db(dir), changes, &dir.0.join("work")).unwrap();
    assert!(out.failed.is_empty(), "{:?}", out.failed);
    let path = dir.0.join("out.db");
    std::fs::write(&path, &out.db).unwrap();
    Connection::open(path).unwrap()
}

#[test]
fn a_free_slot_takes_its_base_rows_and_stays_out_of_the_calendar() {
    let dir = Dir::new("free");
    let on = addon(&dir.0);
    let r = record(
        &on,
        json!({ "slot": "sochi", "base": "bahrain", "name": "Bahrain Reverse", "laps": 50,
        "db": { "SafetyCarChance": 0.5 } }),
    );
    let c = applied(&dir, &database(&planned(&r, &on), &track_tables(&dir)));
    let row: (String, i64, i64, i64, f64, f64, i64) = c
        .query_row(
            "SELECT Name, CountryID, Laps, FirstRace, TrackLength, SafetyCarChance, IsF2Race FROM Races_Tracks \
             WHERE TrackID = 16",
            [],
            |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?, r.get(3)?, r.get(4)?, r.get(5)?, r.get(6)?)),
        )
        .unwrap();
    assert_eq!(row, ("Sochi".into(), 12, 50, 2004, 5.412, 0.5, 0));
    let templates: Vec<(i64, i64, i64)> = c
        .prepare("SELECT TrackID, WeekOfYear, Disabled FROM Races_Templates ORDER BY TrackID")
        .unwrap()
        .query_map([], |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?)))
        .unwrap()
        .map(|r| r.unwrap())
        .collect();
    assert_eq!(templates, vec![(2, 8, 0), (16, 8, 1)]);
    let stats: Vec<(i64, i64)> = c
        .prepare(
            "SELECT CarStat, IsCrucial FROM Parts_RecommendedTrackStats WHERE TrackID = 16 ORDER BY CarStat",
        )
        .unwrap()
        .query_map([], |r| Ok((r.get(0)?, r.get(1)?)))
        .unwrap()
        .map(|r| r.unwrap())
        .collect();
    assert_eq!(stats, vec![(1, 1), (4, 0)]);
    let strategies: Vec<(i64, i64, i64, i64)> = c
        .prepare("SELECT StrategyID, StintID, TrackID, EndingLap FROM Races_Strategies ORDER BY StrategyID")
        .unwrap()
        .query_map([], |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?, r.get(3)?)))
        .unwrap()
        .map(|r| r.unwrap())
        .collect();
    assert_eq!(
        strategies,
        vec![(1, 1, 2, 20), (2, 2, 2, 57), (4, 1, 16, 20), (5, 2, 16, 57)]
    );
    let races: Vec<i64> = c
        .prepare("SELECT RaceID FROM Races ORDER BY RaceID")
        .unwrap()
        .query_map([], |r| r.get(0))
        .unwrap()
        .map(|r| r.unwrap())
        .collect();
    assert_eq!(races, vec![27, 40]);
}

#[test]
fn the_track_tables_are_the_ones_keyed_by_track_id() {
    let dir = Dir::new("tables");
    let got = track_tables(&dir);
    let want = [
        ("Parts_RecommendedTrackStats", vec!["CarStat", "IsCrucial"]),
        ("Races_Strategies", vec!["DriverID", "StintID", "EndingLap"]),
    ];
    let want: Vec<tables::Table> = want
        .into_iter()
        .map(|(name, columns)| tables::Table {
            name: name.into(),
            columns: columns.into_iter().map(String::from).collect(),
        })
        .collect();
    assert_eq!(got, want);
}

#[test]
fn a_track_that_replaces_a_race_takes_its_week_and_benches_it() {
    let dir = Dir::new("replaces");
    let on = addon(&dir.0);
    let r = record(
        &on,
        json!({ "slot": "sochi", "base": "bahrain", "name": "Bahrain Reverse",
        "calendar": { "replaces": "bahrain", "sprint": true } }),
    );
    let c = applied(&dir, &database(&planned(&r, &on), &track_tables(&dir)));
    let templates: Vec<(i64, i64, i64, i64, f64)> = c
        .prepare("SELECT TrackID, WeekOfYear, WeekendType, Disabled, TemperatureMax FROM Races_Templates ORDER BY TrackID")
        .unwrap()
        .query_map([], |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?, r.get(3)?, r.get(4)?)))
        .unwrap()
        .map(|r| r.unwrap())
        .collect();
    assert_eq!(templates, vec![(2, 8, 0, 1, 26.2), (16, 8, 1, 0, 26.2)]);
}

/// The stock fixture as a career save in 2025: Bahrain's lap record is the career's, and the player has a race in the
/// Sochi slot that hasn't run.
fn save(dir: &Dir) -> Connection {
    let path = dir.0.join("save.db");
    std::fs::write(&path, stock_db(dir)).unwrap();
    let c = Connection::open(path).unwrap();
    c.execute_batch(
        "CREATE TABLE Player_State (CurrentSeason INTEGER, Day INTEGER);
         INSERT INTO Player_State VALUES (2025, 45737);
         UPDATE Races_Tracks SET FastestLap = 90.5, FastestLapDriverID = 10, FastestLapYear = 2025 WHERE TrackID = 2;
         INSERT INTO Races VALUES (160, 2025, 16);",
    )
    .unwrap();
    c
}

fn rows<T: rusqlite::types::FromSql>(c: &Connection, sql: &str) -> Vec<T> {
    c.prepare(sql)
        .unwrap()
        .query_map([], |r| r.get(0))
        .unwrap()
        .map(|r| r.unwrap())
        .collect()
}

#[test]
fn a_career_save_takes_the_slots_rows_and_keeps_its_own() {
    let dir = Dir::new("save");
    let c = save(&dir);
    let track: Track = serde_json::from_value(
        json!({ "slot": "sochi", "base": "bahrain", "name": "Bahrain Reverse",
        "laps": 50, "calendar": { "replaces": "bahrain" } }),
    )
    .unwrap();
    prepare_save(&c, &track).unwrap();
    let row = |c: &Connection| -> (i64, i64, f64, i64, f64) {
        c.query_row(
            "SELECT CountryID, Laps, FastestLap, FastestLapYear, SafetyCarChance FROM Races_Tracks WHERE TrackID = 16",
            [],
            |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?, r.get(3)?, r.get(4)?)),
        )
        .unwrap()
    };
    assert_eq!(row(&c), (12, 50, 90.5, 2025, 0.71));
    let templates =
        "SELECT TrackID || ':' || WeekOfYear || ':' || Disabled FROM Races_Templates ORDER BY TrackID";
    assert_eq!(rows::<String>(&c, templates), vec!["2:8:0", "16:8:1"]);
    assert_eq!(
        rows::<i64>(&c, "SELECT RaceID FROM Races ORDER BY RaceID"),
        vec![27, 40, 160]
    );
    assert_eq!(
        rows::<i64>(
            &c,
            "SELECT CarStat FROM Parts_RecommendedTrackStats WHERE TrackID = 16 ORDER BY CarStat"
        ),
        vec![1, 4]
    );
    assert_eq!(
        rows::<i64>(&c, "SELECT TrackID FROM Board_Confidence_RaceHistory"),
        vec![2]
    );

    c.execute_batch(
        "UPDATE Races_Tracks SET FastestLap = 99.9, SafetyCarChance = 0.2 WHERE TrackID = 16;
         UPDATE Races_Templates SET Disabled = 0 WHERE TrackID = 16;",
    )
    .unwrap();
    prepare_save(&c, &track).unwrap();
    assert_eq!(row(&c), (12, 50, 99.9, 2025, 0.2));
    assert_eq!(rows::<String>(&c, templates), vec!["2:8:0", "16:8:0"]);
    assert_eq!(
        rows::<i64>(
            &c,
            "SELECT count(*) FROM Parts_RecommendedTrackStats WHERE TrackID = 16"
        ),
        vec![2]
    );
}

#[test]
fn names_and_pictures_become_runtime_records() {
    let dir = Dir::new("pictures");
    dir.file("art/medium.svg", b"<svg/>");
    dir.file("art/flag.svg", b"<svg id='flag'/>");
    let on = addon(&dir.0);
    let r = record(
        &on,
        json!({ "slot": "sochi", "base": "bahrain", "layout": "reverse", "name": "Bahrain Reverse",
        "country": "Bahrain", "minimap": { "medium": "art/medium.svg" },
        "art": { "flag": "art/flag.svg", "header": "../outside.png" },
        "translations": { "fr": { "name": "Bahreïn Inversé", "country": "Bahrain" } } }),
    );
    let p = planned(&r, &on);
    let mut out = Out::default();
    names(&p, &mut out);
    pictures(&p, &mut out);
    let got: Vec<(String, String, Value)> = out
        .records
        .iter()
        .map(|r| (r.registry.clone(), r.key.clone(), r.data.clone()))
        .collect();
    assert!(got.contains(&(
        "string".into(),
        "TRACK_NAME_16".into(),
        json!({ "en": "Bahrain Reverse", "fr": "Bahreïn Inversé" })
    )));
    assert!(got.contains(&(
        "string".into(),
        "RACE_NAME_16".into(),
        json!({ "en": "Bahrain Reverse Grand Prix" })
    )));
    assert!(got.contains(&(
        "string".into(),
        "TRACK_COUNTRY_16".into(),
        json!({ "en": "Bahrain" })
    )));
    assert!(!got.iter().any(|g| g.1 == "TRACK_CITY_16"));
    assert!(got.contains(&(
        "image".into(),
        "track.16.minimap.medium".into(),
        json!({ "file": "swofty/tracks/sochi/minimap-medium.svg" })
    )));
    assert!(got.contains(&(
        "image".into(),
        "track.16.minimap.minimap".into(),
        json!({ "file": "coui://UIGameFace/img/minimap/minimapBahrainMinimap.svg" })
    )));
    assert!(got.contains(&(
        "image".into(),
        "track.16.flag".into(),
        json!({ "file": "swofty/tracks/sochi/flag.svg" })
    )));
    assert!(!got.iter().any(|g| g.1 == "track.16.background"));
    assert_eq!(out.warnings.len(), 1, "{:?}", out.warnings);
    assert!(out.ui.contains(&(
        "swofty/tracks/sochi/minimap-medium.svg".into(),
        b"<svg/>".to_vec()
    )));
    assert!(
        out.records
            .iter()
            .all(|r| r.addon == on.id && r.order.1 >= 1_000_000)
    );
}

/// Stock files by path, for the game text: only `file` has anything.
#[derive(Default)]
struct Files(BTreeMap<String, Vec<u8>>);

impl Stock for Files {
    fn size(&self, rel: &str) -> crate::Result<u64> {
        Err(crate::Error::Other(format!("{rel}: no sizes here")))
    }

    fn file(&self, rel: &str) -> crate::Result<Vec<u8>> {
        self.0
            .get(rel)
            .cloned()
            .ok_or_else(|| crate::Error::Other(format!("{rel}: not in the fake paks")))
    }

    fn package(&self, rel: &str) -> crate::Result<Vec<u8>> {
        Err(crate::Error::Other(format!("{rel}: no packages here")))
    }

    fn store_entry(&self, rel: &str) -> crate::Result<StoreEntry> {
        Err(crate::Error::Other(format!("{rel}: no store entries here")))
    }
}

fn fstring(out: &mut Vec<u8>, s: &str) {
    out.extend_from_slice(&(s.len() as i32 + 1).to_le_bytes());
    out.extend_from_slice(s.as_bytes());
    out.push(0);
}

fn locmeta(cultures: &[&str]) -> Vec<u8> {
    let mut out = Vec::new();
    for m in [0xa14c_ee4f_u32, 0x8355_4868, 0xbd46_4c6c, 0x7c50_da70] {
        out.extend_from_slice(&m.to_le_bytes());
    }
    out.push(1);
    fstring(&mut out, "en");
    fstring(&mut out, "en/Volta.locres");
    out.extend_from_slice(&(cultures.len() as i32).to_le_bytes());
    for c in cultures {
        fstring(&mut out, c);
    }
    out
}

fn text_entry(key: &str, text: &str) -> Entry {
    Entry {
        namespace: String::new(),
        namespace_hash: 0x1234,
        key: key.into(),
        key_hash: key.bytes().map(u32::from).sum(),
        source_hash: 0x5678,
        text: text.into(),
    }
}

fn locres(entries: &[(&str, &str)]) -> Vec<u8> {
    LocRes {
        version: 3,
        entries: entries.iter().map(|(k, t)| text_entry(k, t)).collect(),
    }
    .to_bytes()
    .unwrap()
}

fn texts(files: &[(String, Vec<u8>)], culture: &str) -> LocRes {
    let path = strings::path(culture);
    let (_, bytes) = files.iter().find(|(p, _)| *p == path || p == culture).unwrap();
    LocRes::parse(bytes).unwrap()
}

fn game_text() -> Files {
    let mut stock = Files::default();
    let target = strings::TARGET;
    stock.0.insert(
        format!("{target}/Volta.locmeta"),
        locmeta(&["en", "fr", "zh-Hans"]),
    );
    stock.0.insert(
        format!("{target}/en/Volta.locres"),
        locres(&[
            ("TRACK_NAME_2", "BAHRAIN INTERNATIONAL CIRCUIT"),
            ("TRACK_COUNTRY_2", "Bahrain"),
            ("TRACK_CITY_2", "Sakhir"),
            ("TRACK_NAME_16", "SOCHI AUTODROM"),
            ("TRACK_NAME_SHORT_16", "Sochi"),
            ("TRACK_NAME_CIRCUIT_LIST_16", "SOCHI AUTODROM"),
            ("RACE_NAME_16", "RUSSIAN GRAND PRIX"),
            ("TRACK_COUNTRY_16", "Russia"),
            ("TRACK_CITY_16", "Russia"),
            ("RACE_NAME_YEAR", "{Race} {Year}"),
        ]),
    );
    stock.0.insert(
        format!("{target}/fr/Volta.locres"),
        locres(&[
            ("TRACK_COUNTRY_2", "Bahreïn"),
            ("TRACK_CITY_2", "Sakhir"),
            ("TRACK_NAME_16", "AUTODROME DE SOTCHI"),
            ("TRACK_NAME_SHORT_16", "Sotchi"),
            ("TRACK_NAME_CIRCUIT_LIST_16", "AUTODROME DE SOTCHI"),
            ("RACE_NAME_16", "GRAND PRIX DE RUSSIE"),
            ("TRACK_COUNTRY_16", "Russie"),
            ("TRACK_CITY_16", "Russie"),
        ]),
    );
    stock.0.insert(
        format!("{target}/zh-Hans/Volta.locres"),
        locres(&[
            ("TRACK_COUNTRY_2", "巴林"),
            ("TRACK_NAME_SHORT_16", "索契"),
            ("TRACK_COUNTRY_16", "俄罗斯"),
            ("TRACK_CITY_16", "俄罗斯"),
        ]),
    );
    stock
}

fn reverse_with_french() -> Track {
    serde_json::from_value(json!({ "slot": "sochi", "base": "bahrain", "name": "Bahrain Reverse",
        "translations": { "fr": { "name": "Bahreïn Inversé", "race_name": "Grand Prix de Bahreïn Inversé" } } }))
    .unwrap()
}

#[test]
fn the_names_go_into_every_culture_of_the_game_text() {
    let dir = Dir::new("text-all");
    let track = reverse_with_french();
    let files = strings::localized(&[(&track, 16, 2)], &game_text(), strings::Cultures::All, &dir.0).unwrap();
    let cultures: Vec<&str> = files.iter().map(|(c, _)| c.as_str()).collect();
    assert_eq!(cultures, ["en", "fr", "zh-Hans"]);
    assert_eq!(strings::cultures(&game_text()).unwrap(), cultures);
    assert_eq!(
        strings::path("zh-Hans"),
        "F1Manager24/Content/Localization/Volta/zh-Hans/Volta.locres"
    );
    let text = |culture: &str, key: &str| texts(&files, culture).get("", key).map(|e| e.text.clone());
    for (key, en, fr, zh) in [
        (
            "TRACK_NAME_16",
            "Bahrain Reverse",
            "Bahreïn Inversé",
            "Bahrain Reverse",
        ),
        (
            "TRACK_NAME_SHORT_16",
            "Bahrain Reverse",
            "Bahreïn Inversé",
            "Bahrain Reverse",
        ),
        (
            "TRACK_NAME_CIRCUIT_LIST_16",
            "Bahrain Reverse",
            "Bahreïn Inversé",
            "Bahrain Reverse",
        ),
        (
            "RACE_NAME_16",
            "Bahrain Reverse Grand Prix",
            "Grand Prix de Bahreïn Inversé",
            "Bahrain Reverse Grand Prix",
        ),
        ("TRACK_COUNTRY_16", "Bahrain", "Bahreïn", "巴林"),
        ("TRACK_CITY_16", "Sakhir", "Sakhir", "Sakhir"),
    ] {
        assert_eq!(text("en", key).as_deref(), Some(en), "{key}");
        assert_eq!(text("fr", key).as_deref(), Some(fr), "{key}");
        assert_eq!(text("zh-Hans", key).as_deref(), Some(zh), "{key}");
    }
    assert_eq!(
        text("en", "TRACK_NAME_2").as_deref(),
        Some("BAHRAIN INTERNATIONAL CIRCUIT")
    );
    assert_eq!(text("en", "RACE_NAME_YEAR").as_deref(), Some("{Race} {Year}"));
    assert_eq!(text("fr", "RACE_NAME_YEAR"), None);
    let zh = texts(&files, "zh-Hans");
    let added = zh.get("", "RACE_NAME_16").unwrap();
    assert_eq!(
        added,
        &Entry {
            text: "Bahrain Reverse Grand Prix".into(),
            ..text_entry("RACE_NAME_16", "")
        }
    );
    assert_eq!(zh.entries.len(), 7);
}

#[test]
fn a_culture_without_text_takes_its_parents_then_the_english() {
    let track: Track = serde_json::from_value(json!({ "slot": "sochi", "base": "bahrain", "name": "Bahrain Reverse",
        "translations": { "es": { "name": "Baréin Inverso" }, "es-MX": { "race_name": "Gran Premio de Baréin Inverso" } } }))
    .unwrap();
    let text = |culture: &str, key: &str| {
        track
            .keyed(culture)
            .into_iter()
            .find(|(prefix, _)| *prefix == key)
            .and_then(|(_, text)| text)
    };
    assert_eq!(text("es-MX", "TRACK_NAME").as_deref(), Some("Baréin Inverso"));
    assert_eq!(
        text("es-MX", "RACE_NAME").as_deref(),
        Some("Gran Premio de Baréin Inverso")
    );
    assert_eq!(
        text("es", "RACE_NAME").as_deref(),
        Some("Bahrain Reverse Grand Prix")
    );
    assert_eq!(text("de", "TRACK_NAME").as_deref(), Some("Bahrain Reverse"));
    assert_eq!(text("es-MX", "TRACK_COUNTRY"), None);
}

#[test]
fn a_build_derives_english_and_the_players_culture() {
    let dir = Dir::new("text-player");
    let track = reverse_with_french();
    let stock = game_text();
    let derived = |culture: Option<&str>| -> Vec<String> {
        strings::localized(
            &[(&track, 16, 2)],
            &stock,
            strings::Cultures::Player(culture),
            &dir.0,
        )
        .unwrap()
        .into_iter()
        .map(|(c, _)| c)
        .collect()
    };
    assert_eq!(derived(Some("fr")), ["en", "fr"]);
    assert_eq!(derived(Some("zh-Hans")), ["en", "zh-Hans"]);
    assert_eq!(derived(Some("fr-FR")), ["en", "fr"]);
    assert_eq!(derived(Some("ko")), ["en"]);
    assert_eq!(derived(None), ["en"]);
}

#[test]
fn derived_text_is_kept_until_what_it_comes_from_changes() {
    let dir = Dir::new("text-cache");
    let track = reverse_with_french();
    let mut stock = game_text();
    let fr = strings::Cultures::Player(Some("fr"));
    let first = strings::localized(&[(&track, 16, 2)], &stock, fr, &dir.0).unwrap();
    let cached = || -> Vec<String> {
        let mut names: Vec<String> = std::fs::read_dir(&dir.0)
            .unwrap()
            .map(|e| e.unwrap().file_name().into_string().unwrap())
            .collect();
        names.sort();
        names
    };
    let files = cached();
    assert_eq!(files.len(), 2);
    assert!(files[0].starts_with("en-") && files[1].starts_with("fr-"));
    std::fs::write(dir.0.join(&files[1]), b"kept").unwrap();
    let again = strings::localized(&[(&track, 16, 2)], &stock, fr, &dir.0).unwrap();
    assert_eq!(again[0], first[0]);
    assert_eq!(again[1].1, b"kept");
    stock.0.insert(
        format!("{}/fr/Volta.locres", strings::TARGET),
        locres(&[("TRACK_NAME_16", "AUTODROME DE SOTCHI")]),
    );
    let changed = strings::localized(&[(&track, 16, 2)], &stock, fr, &dir.0).unwrap();
    assert_eq!(
        texts(&changed, "fr").get("", "TRACK_NAME_16").unwrap().text,
        "Bahreïn Inversé"
    );
    let now = cached();
    assert_eq!(now.len(), 2);
    assert_eq!(now[0], files[0]);
    assert_ne!(now[1], files[1]);
    let other =
        serde_json::from_value::<Track>(json!({ "slot": "sochi", "base": "bahrain", "name": "Sakhir Back" }))
            .unwrap();
    let renamed = strings::localized(&[(&other, 16, 2)], &stock, fr, &dir.0).unwrap();
    assert_eq!(
        texts(&renamed, "en").get("", "TRACK_NAME_16").unwrap().text,
        "Sakhir Back"
    );
}

#[test]
fn a_copy_without_the_game_text_is_an_error() {
    let dir = Dir::new("text-none");
    let track: Track =
        serde_json::from_value(json!({ "slot": "sochi", "base": "bahrain", "name": "Bahrain Reverse" }))
            .unwrap();
    let cultures = strings::Cultures::Player(None);
    assert!(strings::localized(&[(&track, 16, 2)], &Files::default(), cultures, &dir.0).is_err());
}

#[test]
fn the_games_culture_is_its_steam_language() {
    let dir = Dir::new("culture");
    let game = dir.0.join("steamapps/common/F1 Manager 2024");
    std::fs::create_dir_all(&game).unwrap();
    assert_eq!(stock::game_culture(&game), None);
    let manifest = |language: &str| {
        let acf = format!(
            "\"AppState\"\n{{\n\t\"appid\"\t\t\"2591280\"\n\t\"UserConfig\"\n\t{{\n\t\t\"language\"\t\t\"{language}\"\n\t}}\n}}\n"
        );
        dir.file("steamapps/appmanifest_2591280.acf", acf.as_bytes());
    };
    manifest("french");
    assert_eq!(stock::steam_culture(&game), Some("fr"));
    manifest("schinese");
    assert_eq!(stock::steam_culture(&game), Some("zh-Hans"));
    manifest("latam");
    assert_eq!(stock::steam_culture(&game), Some("es-MX"));
    manifest("korean");
    assert_eq!(stock::steam_culture(&game), None);
    assert_eq!(stock::culture_of("Brazilian"), Some("pt"));
}

#[test]
fn the_games_own_settings_can_name_its_culture() {
    let dir = Dir::new("culture-ini");
    assert_eq!(stock::config_culture(&dir.0), None);
    let ini = "Config/Windows/GameUserSettings.ini";
    dir.file(ini, b"[/Script/Engine.GameUserSettings]\nCulture=de\n");
    assert_eq!(stock::config_culture(&dir.0), None);
    dir.file(
        ini,
        b"[Internationalization]\r\nLanguage=it\r\n\r\n[ScalabilityGroups]\r\nsg.ResolutionQuality=100\r\n",
    );
    assert_eq!(stock::config_culture(&dir.0).as_deref(), Some("it"));
    dir.file(ini, b"[Internationalization]\nLanguage=it\nCulture = fr-FR\n");
    assert_eq!(stock::config_culture(&dir.0).as_deref(), Some("fr-FR"));
}

/// The game's own Bahrain built into the Sochi slot, driven the other way. With `F1M_TRACK_REFERENCE`, a folder
/// holding the track lane's Python prototype output (`Lvl_Sochi.umap`, `RaceTrackDataAsset.uasset`,
/// `AutogeneratedRaceTrackDataAsset.uasset`), the race-sim assets must match it byte for byte, and the level its names
/// and race line (the prototype left the public export hashes the rename now rewrites).
#[test]
fn the_real_bahrain_builds_into_the_sochi_slot_reversed() {
    let Some(game_dir) = std::env::var_os("F1M_GAME_DIR").map(PathBuf::from) else {
        return;
    };
    let paks = Paks::new(&game_dir);
    let dir = Dir::new("real");
    let on = vec![addon(&dir.0)];
    let r = record(
        &on[0],
        json!({ "slot": "sochi", "base": "bahrain", "layout": "reverse",
        "name": "Bahrain Reverse", "calendar": { "replaces": "bahrain" },
        "translations": { "zh-Hans": { "name": "巴林反向" }, "zh": { "name": "巴林反向" } } }),
    );
    let resolved = Resolved::default();
    let cx = Ctx {
        stock: &paks,
        on: &on,
        resolved: &resolved,
        work: &dir.0,
        culture: Some("zh-Hans"),
    };
    let mut out = Out::default();
    Tracks.apply(std::slice::from_ref(&r), &cx, &mut out);
    assert_eq!(out.warnings.len(), 1, "{:?}", out.warnings);
    assert!(
        out.warnings[0].contains("no text in \"zh\"") && out.warnings[0].contains("zh-Hans, zh-Hant"),
        "{:?}",
        out.warnings
    );
    let name = out.records.iter().find(|r| r.key == "TRACK_NAME_16").unwrap();
    assert_eq!(
        name.data,
        json!({ "en": "Bahrain Reverse", "zh-Hans": "巴林反向" })
    );
    assert!(!out.records.iter().any(|r| r.key == "TRACK_COUNTRY_16"));
    assert_eq!(out.files.len(), 2);
    assert!(
        out.lines
            .iter()
            .any(|l| l.starts_with("track names in en, zh-Hans; ")),
        "{:?}",
        out.lines
    );
    let stock_en = LocRes::parse(
        &paks
            .file(&format!("{}/en/Volta.locres", strings::TARGET))
            .unwrap(),
    )
    .unwrap();
    let en = texts(&out.files, "en");
    assert_eq!(en.get("", "TRACK_NAME_16").unwrap().text, "Bahrain Reverse");
    assert_eq!(
        en.get("", "RACE_NAME_16").unwrap().text,
        "Bahrain Reverse Grand Prix"
    );
    assert_eq!(
        en.get("", "TRACK_COUNTRY_16").unwrap().text,
        stock_en.get("", "TRACK_COUNTRY_2").unwrap().text
    );
    assert_eq!(en.entries.len(), stock_en.entries.len());
    let zh = texts(&out.files, "zh-Hans");
    assert_eq!(
        zh.get("", "RACE_NAME_16").unwrap().key_hash,
        stock_en.get("", "RACE_NAME_16").unwrap().key_hash
    );
    assert_eq!(zh.get("", "TRACK_NAME_16").unwrap().text, "巴林反向");
    let stock_zh = LocRes::parse(&paks.file(&strings::path("zh-Hans")).unwrap()).unwrap();
    let base_country = stock_zh
        .get("", "TRACK_COUNTRY_2")
        .or_else(|| stock_en.get("", "TRACK_COUNTRY_2"))
        .unwrap();
    assert_eq!(zh.get("", "TRACK_COUNTRY_16").unwrap().text, base_country.text);
    let paths: Vec<&str> = out.packages.iter().map(|p| p.path.as_str()).collect();
    assert_eq!(
        paths,
        [
            "F1Manager24/Content/Circuits/Sochi/Lvl_Sochi.umap",
            assets::TRACK_DATA,
            assets::AUTOGENERATED
        ]
    );
    let level = Zen::parse(&out.packages[0].data).unwrap();
    assert_eq!(level.name, "/Game/Circuits/Sochi/Lvl_Sochi");
    let bahrain = paks
        .store_entry("F1Manager24/Content/Circuits/Bahrain/Lvl_Bahrain.umap")
        .unwrap();
    assert_eq!(out.packages[0].store.as_ref(), Some(&bahrain));
    let at = level
        .exports()
        .iter()
        .position(|e| e.name == "RaceTrackSpline")
        .unwrap();
    let line = component::Component::parse(level.export_data(at).unwrap()).unwrap();
    assert_eq!((line.track_nodes, line.pit_nodes), (108, 17));
    assert_eq!(
        (line.start, line.finish, line.pit_entrance, line.pit_exit),
        (1, 0, 100, 4)
    );
    assert_eq!(line.edges.len(), 338);
    for p in &out.packages[1..] {
        let zen = Zen::parse(&p.data).unwrap();
        assert!(zen.names.iter().any(|n| n == "ERaceTrack::Sochi"), "{}", p.path);
    }
    let db = volta::apply(
        &volta::stock_db(&game_dir).unwrap(),
        &out.db,
        &dir.0.join("volta"),
    )
    .unwrap();
    assert!(db.failed.is_empty(), "{:?}", db.failed);
    let path = dir.0.join("built.db");
    std::fs::write(&path, &db.db).unwrap();
    let c = Connection::open(path).unwrap();
    let keyed: Vec<String> = c
        .prepare(
            "SELECT m.name FROM sqlite_master m, pragma_foreign_key_list(m.name) f WHERE m.type = 'table' \
             AND f.\"table\" = 'Races_Tracks' AND f.\"from\" = 'TrackID' ORDER BY m.name",
        )
        .unwrap()
        .query_map([], |r| r.get(0))
        .unwrap()
        .map(|r| r.unwrap())
        .collect();
    assert!(
        keyed.iter().any(|t| t == "Parts_RecommendedTrackStats"),
        "{keyed:?}"
    );
    for table in keyed
        .iter()
        .filter(|t| !["Races", "Seasons_PreSeasonTesting"].contains(&t.as_str()))
    {
        let rows = |id: u32| -> i64 {
            c.query_row(
                &format!("SELECT count(*) FROM \"{table}\" WHERE TrackID = {id}"),
                [],
                |r| r.get(0),
            )
            .unwrap()
        };
        assert_eq!(rows(16), rows(2), "{table}");
    }
    let empty: i64 = c
        .query_row(
            "SELECT count(*) FROM Races WHERE TrackID = 16 AND RaceID NOT IN (SELECT RaceID FROM Races_Results)",
            [],
            |r| r.get(0),
        )
        .unwrap();
    assert_eq!(empty, 0);
    if let Some(reference) = std::env::var_os("F1M_TRACK_REFERENCE").map(PathBuf::from) {
        let want = std::fs::read(reference.join("Lvl_Sochi.umap")).unwrap();
        let want = Zen::parse(&want).unwrap();
        assert_eq!(level.names, want.names);
        assert_eq!(level.exports().len(), want.exports().len());
        assert!(level.export_data(at).unwrap() == want.export_data(at).unwrap());
        for p in &out.packages[1..] {
            let name = p.path.rsplit('/').next().unwrap();
            let want = std::fs::read(reference.join(name)).unwrap();
            assert!(p.data == want, "{name} differs from the prototype's");
        }
    }
}

/// A container set in the addon's `paks/` that lists `levels` by their package paths, as a cook would.
fn paks_holding(dir: &Dir, stem: &str, levels: &[&str]) {
    use swofty_formats::unreal::iostore::{ChunkId, ChunkKind, ContainerWriter, package_id};
    use swofty_formats::unreal::pak::PakWriter;
    let mut writer = ContainerWriter::new(stem);
    for level in levels {
        let rel = level.strip_prefix("/Game/").unwrap();
        writer.add_chunk(
            ChunkId::new(package_id(level), 0, ChunkKind::ExportBundleData),
            Some(&format!("F1Manager24/Content/{rel}.umap")),
            b"cooked level".to_vec(),
        );
    }
    let paks = dir.0.join("paks");
    std::fs::create_dir_all(&paks).unwrap();
    writer.write_set(&paks, &PakWriter::new("../../../")).unwrap();
}

fn composition_of(level: &Zen) -> Vec<u8> {
    let at = level
        .exports()
        .iter()
        .position(|e| e.name == "WorldComposition")
        .unwrap();
    level.export_data(at).unwrap().to_vec()
}

#[test]
fn a_track_addon_places_its_paks() {
    use crate::games::f1_manager_24::build::paks;
    let dir = Dir::new("track-paks");
    paks_holding(&dir, "Scenery", &["/Game/SwoftyTracks/TestLoop/Lvl_TestLoop"]);
    let on = vec![addon(&dir.0)];
    assert_eq!(on[0].kinds, [Kind::Track]);
    let (placed, _) = paks::placed(&on);
    let mut names: Vec<&str> = placed.iter().map(|p| p.name.as_str()).collect();
    names.sort();
    assert_eq!(
        names,
        [
            "zzzz_swofty_1_swofty.f1m-bahrain-reverse_P.pak",
            "zzzz_swofty_1_swofty.f1m-bahrain-reverse_P.ucas",
            "zzzz_swofty_1_swofty.f1m-bahrain-reverse_P.utoc",
        ]
    );
}

#[test]
fn levels_that_cannot_stream_are_left_out() {
    let ours = "/Game/SwoftyTracks/TestLoop/Lvl_TestLoop";
    let levels = |add: &[&str]| Levels {
        add: add.iter().map(|a| (*a).to_owned()).collect(),
        keep: None,
    };
    let dir = Dir::new("levels-problem");
    let on = addon(&dir.0);
    let why = levels_problem(&on, &levels(&[ours])).unwrap();
    assert!(why.contains("no container in the addon's paks/ holds"), "{why}");
    paks_holding(&dir, "Scenery", &[ours]);
    assert_eq!(levels_problem(&on, &levels(&[ours])), None);
    let why = levels_problem(&on, &levels(&[ours, "/Game/SwoftyTracks/TestLoop/Lvl_Other"])).unwrap();
    assert!(
        why.ends_with("holds /Game/SwoftyTracks/TestLoop/Lvl_Other"),
        "{why}"
    );
    let why = levels_problem(&on, &levels(&["/Game/SwoftyTracks/testloop/Lvl_TestLoop"])).unwrap();
    assert!(
        why.ends_with("holds /Game/SwoftyTracks/testloop/Lvl_TestLoop"),
        "{why}"
    );
    dir.file("paks/Broken.utoc", b"not a container");
    let why = levels_problem(&on, &levels(&["/Game/SwoftyTracks/TestLoop/Lvl_Other"])).unwrap();
    assert!(why.contains("(could not read paks/Broken.utoc: "), "{why}");
    assert_eq!(levels_problem(&on, &levels(&[ours])), None);
    let why = levels_problem(&on, &levels(&["/Game/SwoftyTracks//Lvl"])).unwrap();
    assert!(why.contains("is not /Game followed by segments"), "{why}");
    let mut ui = addon(&dir.0);
    ui.kinds = vec![Kind::Ui];
    let why = levels_problem(&ui, &levels(&[ours])).unwrap();
    assert!(why.contains("places no paks/"), "{why}");
}

#[test]
fn levels_keep_only_the_lighting_by_default() {
    let levels = Levels {
        add: vec!["/Game/SwoftyTracks/TestLoop/Lvl_TestLoop".into()],
        keep: None,
    };
    assert_eq!(levels.keep(), ["Lighting_High", "Lighting_Mobile"]);
}

/// The game's own Bahrain built into the Paul Ricard slot with an addon's cooked level in place of its scenery: the
/// level streams Bahrain's lighting and the addon's level, and keeps Bahrain's race line.
#[test]
fn the_real_bahrain_streams_an_addons_level_in_the_paul_ricard_slot() {
    let Some(game_dir) = std::env::var_os("F1M_GAME_DIR").map(PathBuf::from) else {
        return;
    };
    let paks = Paks::new(&game_dir);
    let dir = Dir::new("levels");
    let ours = "/Game/SwoftyTracks/TestLoop/Lvl_TestLoop";
    paks_holding(&dir, "Scenery", &[ours]);
    let on = vec![addon(&dir.0)];
    let r = record(
        &on[0],
        json!({ "slot": "paul_ricard", "base": "bahrain", "name": "Test Loop",
        "levels": { "add": [ours] }, "time_of_day": "day" }),
    );
    let resolved = Resolved::default();
    let cx = Ctx {
        stock: &paks,
        on: &on,
        resolved: &resolved,
        work: &dir.0,
        culture: None,
    };
    let mut out = Out::default();
    Tracks.apply(std::slice::from_ref(&r), &cx, &mut out);
    assert!(out.warnings.is_empty(), "{:?}", out.warnings);
    assert!(
        out.lines
            .iter()
            .any(|l| l.contains("streams /Game/SwoftyTracks/TestLoop/Lvl_TestLoop")),
        "{:?}",
        out.lines
    );
    assert!(
        out.lines
            .iter()
            .any(|l| l.ends_with("runs its sessions in daylight")),
        "{:?}",
        out.lines
    );
    let (slot, base) = (
        Slot::by_key("paul_ricard").unwrap(),
        Slot::by_key("bahrain").unwrap(),
    );
    let day = assets::track_data(
        &paks.package(assets::TRACK_DATA).unwrap(),
        &[(slot, base)],
        &[(slot, TimeOfDay::Day)],
    )
    .unwrap();
    let built = out
        .packages
        .iter()
        .find(|p| p.path == assets::TRACK_DATA)
        .unwrap();
    assert!(built.data == day);
    assert_eq!(
        out.packages[0].path,
        "F1Manager24/Content/Circuits/PaulRicard/Lvl_PaulRicard.umap"
    );
    let level = Zen::parse(&out.packages[0].data).unwrap();
    assert_eq!(level.name, "/Game/Circuits/PaulRicard/Lvl_PaulRicard");
    let c = tiles::Composition::parse(&composition_of(&level)).unwrap();
    let streamed: Vec<&str> = c
        .tiles
        .iter()
        .map(|t| level.names[t.package.index as usize].as_str())
        .collect();
    assert_eq!(
        streamed,
        [
            "/Game/Circuits/Bahrain/Levels/Lvl_Lighting_High",
            "/Game/Circuits/Bahrain/Levels/Lvl_Lighting_Mobile",
            ours,
        ]
    );
    assert_eq!(c.streaming, vec![0; 3]);
    let bahrain = paks
        .package("F1Manager24/Content/Circuits/Bahrain/Lvl_Bahrain.umap")
        .unwrap();
    let bahrain = Zen::parse(&bahrain).unwrap();
    let line = |z: &Zen| {
        let at = z
            .exports()
            .iter()
            .position(|e| e.name == "RaceTrackSpline")
            .unwrap();
        z.export_data(at).unwrap().to_vec()
    };
    assert!(line(&level) == line(&bahrain));
    let pictures: Vec<&str> = out
        .records
        .iter()
        .filter(|r| r.registry == "image")
        .map(|r| r.key.as_str())
        .collect();
    assert!(
        !pictures.iter().any(|k| k.contains(".minimap.")),
        "a track with its own scenery takes none of the base's minimaps: {pictures:?}"
    );
}

/// A record with a `cameras` file gets the base's level with its cameras moved and its line kept; the same record
/// without one leaves the base's level alone.
#[test]
fn the_real_bahrain_places_a_cameras_file_and_is_left_alone_without_one() {
    let Some(game_dir) = std::env::var_os("F1M_GAME_DIR").map(PathBuf::from) else {
        return;
    };
    let paks = Paks::new(&game_dir);
    let stock = paks
        .package("F1Manager24/Content/Circuits/Bahrain/Lvl_Bahrain.umap")
        .unwrap();
    let line = |data: &[u8]| {
        let z = Zen::parse(data).unwrap();
        let at = z
            .exports()
            .iter()
            .position(|e| e.name == "RaceTrackSpline")
            .unwrap();
        z.export_data(at).unwrap().to_vec()
    };
    let nodes = component::Component::parse(&line(&stock)).unwrap().nodes;
    let p = |i: usize| nodes[i].pos;
    let up = |i: usize, h: f64| [p(i)[0], p(i)[1], p(i)[2] + h];
    let dir = Dir::new("cameras");
    let file = json!({
        "main": [
            { "at": up(0, 500.0), "look": p(5), "from": p(0), "to": p(50) },
            { "at": up(50, 500.0), "look": p(55), "from": p(50), "to": p(0) }
        ],
        "helicams": [{ "at": up(20, 5000.0), "start": p(20), "tangent": [1000.0, 0.0, 0.0] }]
    });
    dir.file("cameras/c.json", file.to_string().as_bytes());
    let on = vec![addon(&dir.0)];
    let resolved = Resolved::default();
    let build = |data: Value| {
        let r = record(&on[0], data);
        let cx = Ctx {
            stock: &paks,
            on: &on,
            resolved: &resolved,
            work: &dir.0,
            culture: None,
        };
        let mut out = Out::default();
        Tracks.apply(std::slice::from_ref(&r), &cx, &mut out);
        out
    };
    let level_of = |out: &Out| {
        out.packages
            .iter()
            .find(|p| p.path == "F1Manager24/Content/Circuits/Bahrain/Lvl_Bahrain.umap")
            .map(|p| p.data.clone())
    };
    let placed = build(
        json!({ "slot": "bahrain", "base": "bahrain", "name": "Bahrain", "cameras": "cameras/c.json" }),
    );
    assert!(placed.warnings.is_empty(), "{:?}", placed.warnings);
    assert!(
        placed
            .lines
            .iter()
            .any(|l| l.ends_with("places its cameras from cameras/c.json")),
        "{:?}",
        placed.lines
    );
    let level = level_of(&placed).unwrap();
    assert!(level != stock);
    assert!(line(&level) == line(&stock));
    cameras::check(&level).unwrap();
    let plain = build(json!({ "slot": "bahrain", "base": "bahrain", "name": "Bahrain" }));
    assert!(plain.warnings.is_empty(), "{:?}", plain.warnings);
    assert!(level_of(&plain).is_none());
}

/// An added level no container of the addon holds leaves the base's scenery as it is, and the rest still builds.
#[test]
fn the_real_bahrain_keeps_its_scenery_when_an_added_level_is_missing() {
    let Some(game_dir) = std::env::var_os("F1M_GAME_DIR").map(PathBuf::from) else {
        return;
    };
    let paks = Paks::new(&game_dir);
    let dir = Dir::new("levels-missing");
    let on = vec![addon(&dir.0)];
    let r = record(
        &on[0],
        json!({ "slot": "paul_ricard", "base": "bahrain", "name": "Test Loop",
        "levels": { "add": ["/Game/SwoftyTracks/TestLoop/Lvl_TestLoop"] } }),
    );
    let resolved = Resolved::default();
    let cx = Ctx {
        stock: &paks,
        on: &on,
        resolved: &resolved,
        work: &dir.0,
        culture: None,
    };
    let mut out = Out::default();
    Tracks.apply(std::slice::from_ref(&r), &cx, &mut out);
    assert_eq!(out.warnings.len(), 1, "{:?}", out.warnings);
    assert!(
        out.warnings[0].contains("its levels are left out and the bahrain scenery stays"),
        "{:?}",
        out.warnings
    );
    assert!(
        !out.lines.iter().any(|l| l.contains(" streams ")),
        "{:?}",
        out.lines
    );
    let level = Zen::parse(&out.packages[0].data).unwrap();
    assert_eq!(level.name, "/Game/Circuits/PaulRicard/Lvl_PaulRicard");
    let bahrain = paks
        .package("F1Manager24/Content/Circuits/Bahrain/Lvl_Bahrain.umap")
        .unwrap();
    assert!(composition_of(&level) == composition_of(&Zen::parse(&bahrain).unwrap()));
}

#[test]
fn the_real_bahrain_builds_a_line_file_in_its_own_slot() {
    let Some(game_dir) = std::env::var_os("F1M_GAME_DIR").map(PathBuf::from) else {
        return;
    };
    let paks = Paks::new(&game_dir);
    let dir = Dir::new("line");
    dir.file(
        "short.line.json",
        br#"{ "cuts": [{ "from": [-11858, -54254], "via": [[-11438, -53467], [-11233, -51704], [-11959, -49133],
            [-12799, -47554], [-14367, -44625], [-15594, -41896]], "to": [-16133, -40500] }] }"#,
    );
    let on = vec![addon(&dir.0)];
    let r = record(
        &on[0],
        json!({ "slot": "bahrain", "base": "bahrain", "layout": "short.line.json", "name": "Bahrain Short",
        "laps": 81, "length_km": 3.79 }),
    );
    let resolved = Resolved::default();
    let cx = Ctx {
        stock: &paks,
        on: &on,
        resolved: &resolved,
        work: &dir.0,
        culture: None,
    };
    let mut out = Out::default();
    Tracks.apply(std::slice::from_ref(&r), &cx, &mut out);
    assert!(out.warnings.is_empty(), "{:?}", out.warnings);
    assert!(
        out.lines
            .iter()
            .any(|l| l.contains("the line in short.line.json")),
        "{:?}",
        out.lines
    );
    let level = out
        .packages
        .iter()
        .find(|p| p.path == "F1Manager24/Content/Circuits/Bahrain/Lvl_Bahrain.umap")
        .unwrap();
    let zen = Zen::parse(&level.data).unwrap();
    assert_eq!(zen.name, "/Game/Circuits/Bahrain/Lvl_Bahrain");
    let at = zen
        .exports()
        .iter()
        .position(|e| e.name == "RaceTrackSpline")
        .unwrap();
    let line = component::Component::parse(zen.export_data(at).unwrap()).unwrap();
    assert!(line.track_nodes < 100, "{}", line.track_nodes);
    assert_eq!(line.pit_nodes, 17);
}

fn career_db(dir: &Dir, sql: &str) -> Vec<u8> {
    let path = dir.0.join("career.db");
    std::fs::remove_file(&path).ok();
    let c = Connection::open(&path).unwrap();
    c.execute_batch(
        "CREATE TABLE Player_State (CurrentSeason INTEGER);
         INSERT INTO Player_State VALUES (2025);
         CREATE TABLE Races (RaceID INTEGER PRIMARY KEY, SeasonID INTEGER, Day INTEGER, TrackID INTEGER, State INTEGER);
         CREATE TABLE Races_Templates (TrackID INTEGER, Disabled INTEGER);
         INSERT INTO Races VALUES (11, 2021, 44300, 8, 2), (18, 2021, 44400, 16, 0), (94, 2022, 44700, 8, 2),
             (150, 2025, 45700, 1, 2), (151, 2025, 45714, 3, 0), (152, 2025, 45728, 5, 0);",
    )
    .unwrap();
    c.execute_batch(sql).unwrap();
    drop(c);
    std::fs::read(&path).unwrap()
}

#[test]
fn a_career_races_in_a_free_slot_while_a_race_there_is_to_come_or_its_template_is_on() {
    let dir = Dir::new("unrun");
    let open = |bytes: Vec<u8>| {
        let path = dir.0.join("open.db");
        std::fs::write(&path, bytes).unwrap();
        Connection::open(path).unwrap()
    };
    let stock = open(career_db(
        &dir,
        "INSERT INTO Races_Templates VALUES (2, 0), (16, 1);",
    ));
    assert_eq!(careers::unrun(&stock).unwrap(), vec![]);
    let swapped = open(career_db(
        &dir,
        "UPDATE Races SET TrackID = 16 WHERE RaceID = 152; UPDATE Races SET TrackID = 8, State = 1 WHERE RaceID = 151;
         INSERT INTO Races VALUES (160, 2025, 45800, 16, 0), (161, 2025, 45690, 16, 2);
         INSERT INTO Races_Templates VALUES (2, 1), (16, 0);",
    ));
    assert_eq!(
        careers::unrun(&swapped).unwrap(),
        vec![
            careers::Unrun {
                slot: 8,
                races: vec![151],
                round: Some(3),
                template: false
            },
            careers::Unrun {
                slot: 16,
                races: vec![152, 160],
                round: Some(4),
                template: true
            },
        ]
    );
}

#[test]
fn a_career_left_racing_in_a_free_slot_is_at_risk_until_a_track_addon_takes_it() {
    let dir = Dir::new("at-risk");
    let saves = dir.0.join("SaveGames");
    let db = career_db(&dir, "UPDATE Races SET TrackID = 16 WHERE RaceID = 151;");
    dir.file(
        "SaveGames/save2.sav",
        &crate::games::f1_manager_24::saves::tests::career_file([&db, &db, &db]),
    );
    let root = dir.0.join("data");
    let addon = |id: &str, slot: &str| {
        let at = format!("data/games/f1_manager_24/addons/{id}");
        dir.file(
            &format!("{at}/swofty.json"),
            json!({ "id": id, "name": "Bahrain Reverse addon", "version": "0.1.4", "kind": ["track"],
                "compat": { "game": "f1_manager_24", "std": "^1" } })
            .to_string()
            .as_bytes(),
        );
        dir.file(
            &format!("{at}/registry/track.json"),
            json!({ "records": [{ "registry": "track", "key": "bahrain-reverse",
                "data": { "slot": slot, "base": "bahrain", "layout": "reverse", "name": "Bahrain Reverse" } }] })
            .to_string()
            .as_bytes(),
        );
    };
    addon("swofty.f1m-bahrain-reverse", "sochi");
    let mut schemas = crate::games::f1_manager_24::build::records::Schemas::built_in();
    schemas.insert("track", schema());
    let found = careers::at_risk_with(&root, &saves, &schemas);
    assert_eq!(
        found,
        vec![crate::games::CareerAtRisk {
            career: "Test Driver (save2)".into(),
            save: saves.join("save2.sav"),
            slot: "sochi".into(),
            track: Some("Bahrain Reverse".into()),
            addon: Some((
                "swofty.f1m-bahrain-reverse".into(),
                "Bahrain Reverse addon".into()
            )),
            round: Some(2),
            races: vec![151],
            back: None,
        }]
    );
    assert_eq!(
        careers::line(&found[0]),
        "career Test Driver (save2) races Bahrain Reverse in round 2, in the Sochi slot no track addon on takes, so \
         that weekend can't load; turn Bahrain Reverse addon on to play it"
    );
    dir.file(
        "data/games/f1_manager_24/enabled.json",
        br#"{"enabled": ["swofty.f1m-bahrain-reverse"]}"#,
    );
    assert_eq!(careers::at_risk_with(&root, &saves, &schemas), vec![]);
    let addons = root.join("games/f1_manager_24/addons");
    assert_eq!(not_ready(&addons.join("swofty.f1m-bahrain-reverse")), vec![]);
    addon("swofty.f1m-bahrain-short", "bahrain");
    assert_eq!(
        not_ready(&addons.join("swofty.f1m-bahrain-short")),
        vec![NotReady::StockTrack("bahrain".into())]
    );
    dir.file(
        "data/games/f1_manager_24/addons/swofty.f1m-slot29-test/registry/track.json",
        json!({ "records": [{ "registry": "track", "key": "slot29",
            "data": { "slot": "new", "id": 29, "base": "bahrain", "name": "Slot 29 Test" } }] })
        .to_string()
        .as_bytes(),
    );
    assert_eq!(
        not_ready(&addons.join("swofty.f1m-slot29-test")),
        match NEW_SLOTS {
            true => vec![],
            false => vec![NotReady::NewTrackId(29)],
        }
    );
}

/// The game's own Bahrain built into the new id 29: both race-sim maps get an entry keyed `ERaceTrack::Swofty29`
/// (found again by a second build over the first), the track map's pointing at `Lvl_Swofty29`, and the names get keys
/// of their own with the hash the game's text uses.
#[test]
fn the_real_bahrain_gets_entries_and_names_at_a_new_id() {
    let Some(game_dir) = std::env::var_os("F1M_GAME_DIR").map(PathBuf::from) else {
        return;
    };
    let paks = Paks::new(&game_dir);
    let pairs = [(Slot::new_id(29).unwrap(), Slot::by_key("bahrain").unwrap())];
    fn track_data(stock: &[u8], pairs: &[(&Slot, &Slot)]) -> Result<Vec<u8>> {
        assets::track_data(stock, pairs, &[])
    }
    for (rel, merge) in [
        (
            assets::TRACK_DATA,
            track_data as fn(&[u8], &[(&Slot, &Slot)]) -> Result<Vec<u8>>,
        ),
        (assets::AUTOGENERATED, assets::autogenerated),
    ] {
        let stock = paks.package(rel).unwrap();
        let built = merge(&stock, &pairs).unwrap();
        let zen = Zen::parse(&built).unwrap();
        assert!(zen.names.iter().any(|n| n == "ERaceTrack::Swofty29"), "{rel}");
        assert_eq!(
            zen.export_data(0).unwrap().len(),
            Zen::parse(&stock).unwrap().export_data(0).unwrap().len() + 8 + stock_value(&paks, rel),
            "{rel}"
        );
        assert_eq!(merge(&built, &pairs).unwrap(), built, "{rel}");
        if rel == assets::TRACK_DATA {
            assert!(
                zen.names
                    .iter()
                    .any(|n| n == "/Game/Circuits/Swofty29/Lvl_Swofty29")
            );
            assert!(zen.names.iter().any(|n| n == "Lvl_Swofty29"));
        }
    }
    let meta = LocMeta::parse(&paks.file(&format!("{}/Volta.locmeta", strings::TARGET)).unwrap()).unwrap();
    let native = LocRes::parse(
        &paks
            .file(&format!("{}/{}", strings::TARGET, meta.native_locres))
            .unwrap(),
    )
    .unwrap();
    for e in &native.entries {
        assert_eq!(key_hash(native.version, &e.key), e.key_hash, "{}", e.key);
    }
    let dir = Dir::new("new-id-names");
    let track: Track = serde_json::from_value(
        json!({ "slot": "new", "id": 29, "base": "bahrain", "layout": "reverse", "name": "Slot 29 Test" }),
    )
    .unwrap();
    let texts =
        strings::localized(&[(&track, 29, 2)], &paks, strings::Cultures::Player(None), &dir.0).unwrap();
    let en = LocRes::parse(&texts[0].1).unwrap();
    let name = en.get("", "TRACK_NAME_29").unwrap();
    assert_eq!(name.text, "Slot 29 Test");
    assert_eq!(name.key_hash, key_hash(en.version, "TRACK_NAME_29"));
    assert!(
        en.get("", "TRACK_NAME_2")
            .is_some_and(|e| e.text != "Slot 29 Test")
    );
}

/// The size of Bahrain's value in the map of the stock package `rel`: from its key to Shanghai's.
fn stock_value(paks: &Paks, rel: &str) -> usize {
    let stock = paks.package(rel).unwrap();
    let zen = Zen::parse(&stock).unwrap();
    let data = zen.export_data(0).unwrap();
    let key = |name: &str| {
        let idx = zen.names.iter().position(|n| n == name).unwrap() as u32;
        let mut k = idx.to_le_bytes().to_vec();
        k.extend_from_slice(&[0; 4]);
        data.windows(8).position(|w| w == k.as_slice()).unwrap()
    };
    key("ERaceTrack::Shanghai") - key("ERaceTrack::Bahrain") - 8
}

#[test]
fn a_career_with_rounds_in_a_free_slot_is_found_once_an_own_id_addon_is_on_and_two_ask() {
    let dir = Dir::new("migrate-find");
    let saves = dir.0.join("SaveGames");
    let db = career_db(
        &dir,
        "UPDATE Races SET TrackID = 16 WHERE RaceID = 151; UPDATE Races SET TrackID = 8 WHERE RaceID = 152;",
    );
    dir.file(
        "SaveGames/save2.sav",
        &crate::games::f1_manager_24::saves::tests::career_file([&db, &db, &db]),
    );
    dir.file(
        "SaveGames/autosave.sav",
        &crate::games::f1_manager_24::saves::tests::career_file([&db, &db, &db]),
    );
    let root = dir.0.join("data");
    let addon = |id: &str, key: &str, name: &str, at: u32| {
        let dir_of = format!("data/games/f1_manager_24/addons/{id}");
        dir.file(
            &format!("{dir_of}/swofty.json"),
            json!({ "id": id, "name": name, "version": "0.2.0", "kind": ["track"],
                "compat": { "game": "f1_manager_24", "std": "^1" } })
            .to_string()
            .as_bytes(),
        );
        dir.file(
            &format!("{dir_of}/registry/track.json"),
            json!({ "records": [{ "registry": "track", "key": key,
                "data": { "slot": "new", "id": at, "base": "bahrain", "layout": "reverse", "name": name } }] })
            .to_string()
            .as_bytes(),
        );
    };
    let mut schemas = crate::games::f1_manager_24::build::records::Schemas::built_in();
    schemas.insert("track", schema());
    addon(
        "twilight.f1m-bahrain-reverse",
        "bahrain-reverse",
        "Bahrain Reverse",
        43,
    );
    addon("twilight.f1m-saudi-reverse", "saudi-reverse", "Saudi Reverse", 44);
    addon("pajko.f1m-jerez", "jerez", "Jerez", 36);
    assert_eq!(careers::to_migrate_with(&root, &saves, &schemas), vec![], "off");
    dir.file(
        "data/games/f1_manager_24/enabled.json",
        br#"{"enabled": ["twilight.f1m-bahrain-reverse"]}"#,
    );
    let found = careers::to_migrate_with(&root, &saves, &schemas);
    assert_eq!(found.len(), 1);
    assert_eq!((found[0].slot, found[0].slot_name.as_str()), (16, "Sochi"));
    assert_eq!(found[0].saves.len(), 2, "autosave and save2 are one career");
    assert_eq!(found[0].choices.len(), 1);
    assert!(!found[0].ask() && found[0].choices[0].on && found[0].choices[0].to == 43);
    dir.file(
        "data/games/f1_manager_24/enabled.json",
        br#"{"enabled": ["twilight.f1m-bahrain-reverse", "twilight.f1m-saudi-reverse"]}"#,
    );
    let found = careers::to_migrate_with(&root, &saves, &schemas);
    assert_eq!(found.len(), 2);
    let eight = found.iter().find(|c| c.slot == 8).unwrap();
    assert!(eight.ask());
    assert_eq!(
        eight.choices.iter().map(|c| (c.to, c.on)).collect::<Vec<_>>(),
        vec![(44, true), (36, false)]
    );
    dir.file(
        "data/games/f1_manager_24/enabled.json",
        br#"{"enabled": ["twilight.f1m-saudi-reverse", "pajko.f1m-jerez"]}"#,
    );
    let found = careers::to_migrate_with(&root, &saves, &schemas);
    assert_eq!(found.len(), 1, "Sochi has no addon on now");
    assert_eq!(
        found[0]
            .choices
            .iter()
            .map(|c| (c.to, c.name.as_str(), c.on))
            .collect::<Vec<_>>(),
        vec![(44, "Saudi Arabia Reverse", true), (36, "Jerez", true)]
    );
}

#[test]
fn migrate_all_moves_real_careers_to_their_addons_ids_and_backs_each_up() {
    let Ok(samples) = std::env::var("SWOFTY_F1M_SAMPLES") else {
        eprintln!("skipped: set SWOFTY_F1M_SAMPLES to a folder with an F1 Manager 2024 career");
        return;
    };
    let Some(sample) = crate::games::f1_manager_24::saves::list(Path::new(&samples))
        .into_iter()
        .next()
    else {
        eprintln!("skipped: no career in {samples}");
        return;
    };
    let dir = Dir::new("migrate-all");
    let root = dir.0.join("data");
    let saves = dir.0.join("SaveGames");
    std::fs::create_dir_all(&saves).unwrap();
    let setup = dir.0.join("setup");
    let mut firsts: Vec<i64> = Vec::new();
    for (name, slot, nth) in [("save2.sav", 16, 0), ("save3.sav", 8, 1)] {
        let path = saves.join(name);
        std::fs::copy(&sample.path, &path).unwrap();
        let mut career = crate::games::f1_manager_24::career::Career::open(&path).unwrap();
        let race: i64 = career
            .db()
            .conn
            .query_row(
                "SELECT RaceID FROM Races WHERE State = 0 ORDER BY Day LIMIT 1 OFFSET ?1",
                [nth],
                |r| r.get(0),
            )
            .unwrap();
        career
            .write(|w| {
                w.label("test");
                let was: i64 = w
                    .db()
                    .conn
                    .query_row("SELECT TrackID FROM Races WHERE RaceID = ?1", [race], |r| {
                        r.get(0)
                    })
                    .map_err(|e| crate::Error::Other(e.to_string()))?;
                w.db()
                    .conn
                    .execute("UPDATE Races SET TrackID = ?1 WHERE RaceID = ?2", [slot, race])
                    .map_err(|e| crate::Error::Other(e.to_string()))?;
                w.noted(
                    crate::games::f1_manager_24::career::edit::Edit {
                        table: "Races".into(),
                        rowid: race,
                        column: "TrackID".into(),
                        value: crate::games::f1_manager_24::career::db::Cell::Int(slot),
                    },
                    crate::games::f1_manager_24::career::db::Cell::Int(was),
                );
                Ok(())
            })
            .unwrap();
        career.save(&setup).unwrap();
        firsts.push(race);
    }
    let track_of = |name: &str, race: i64| -> i64 {
        crate::games::f1_manager_24::career::Career::open(&saves.join(name))
            .unwrap()
            .db()
            .conn
            .query_row("SELECT TrackID FROM Races WHERE RaceID = ?1", [race], |r| {
                r.get(0)
            })
            .unwrap()
    };
    let rows_of = |name: &str, track: i64| -> i64 {
        crate::games::f1_manager_24::career::Career::open(&saves.join(name))
            .unwrap()
            .db()
            .conn
            .query_row(
                "SELECT count(*) FROM Races_Tracks WHERE TrackID = ?1",
                [track],
                |r| r.get(0),
            )
            .unwrap()
    };
    assert_eq!(
        (track_of("save2.sav", firsts[0]), track_of("save3.sav", firsts[1])),
        (16, 8)
    );
    let addon = |id: &str, key: &str, name: &str, at: u32| {
        let dir_of = format!("data/games/f1_manager_24/addons/{id}");
        dir.file(
            &format!("{dir_of}/swofty.json"),
            json!({ "id": id, "name": name, "version": "0.2.0", "kind": ["track"],
                "compat": { "game": "f1_manager_24", "std": "^1" } })
            .to_string()
            .as_bytes(),
        );
        dir.file(
            &format!("{dir_of}/registry/track.json"),
            json!({ "records": [{ "registry": "track", "key": key,
                "data": { "slot": "new", "id": at, "base": "bahrain", "layout": "reverse", "name": name } }] })
            .to_string()
            .as_bytes(),
        );
    };
    addon(
        "twilight.f1m-bahrain-reverse",
        "bahrain-reverse",
        "Bahrain Reverse",
        43,
    );
    addon("twilight.f1m-saudi-reverse", "saudi-reverse", "Saudi Reverse", 44);
    addon("pajko.f1m-jerez", "jerez", "Jerez", 36);
    dir.file(
        "data/games/f1_manager_24/enabled.json",
        br#"{"enabled": ["twilight.f1m-bahrain-reverse", "twilight.f1m-saudi-reverse", "pajko.f1m-jerez"]}"#,
    );
    let mut schemas = crate::games::f1_manager_24::build::records::Schemas::built_in();
    schemas.insert("track", schema());
    let found = careers::to_migrate_with(&root, &saves, &schemas);
    assert_eq!(found.len(), 2, "{found:?}");
    let key = found[0].key.clone();
    assert!(found.iter().all(|c| c.key == key));

    let none = careers::migrate_all_with(&root, &saves, &[], &schemas).unwrap();
    assert_eq!(
        none.len(),
        1,
        "the slot 16 career moves on its own, the slot 8 one waits: {none:?}"
    );
    assert_eq!(track_of("save2.sav", firsts[0]), 43);
    assert_eq!(track_of("save3.sav", firsts[1]), 8);
    assert!(rows_of("save2.sav", 43) > 0, "the save has the track's own rows");
    assert_eq!(crate::games::f1_manager_24::saves::backups(&root).len(), 1);

    let lines = careers::migrate_all_with(&root, &saves, &[(key, 8, 44)], &schemas).unwrap();
    assert_eq!(lines.len(), 1, "{lines:?}");
    assert_eq!(track_of("save3.sav", firsts[1]), 44);
    assert!(rows_of("save3.sav", 44) > 0);
    assert_eq!(crate::games::f1_manager_24::saves::backups(&root).len(), 2);
    let again = careers::migrate_all_with(&root, &saves, &[], &schemas).unwrap();
    assert!(again.is_empty(), "{again:?}");
    assert_eq!(crate::games::f1_manager_24::saves::backups(&root).len(), 2);
    let before = crate::games::f1_manager_24::career::Career::open(
        &crate::games::f1_manager_24::saves::backups(&root)[0],
    )
    .unwrap();
    assert!(
        before
            .db()
            .conn
            .query_row("SELECT count(*) FROM Races WHERE TrackID IN (16, 8)", [], |r| r
                .get::<_, i64>(
                0
            ))
            .unwrap()
            >= 1
    );
}
