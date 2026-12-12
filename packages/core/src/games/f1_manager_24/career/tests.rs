use std::path::PathBuf;

use super::*;
use crate::games::f1_manager_24::saves::tests::{career_file, temp};

/// Real career saves to edit: a folder of `.sav` files, as in the saves tests.
const REAL: &str = "SWOFTY_F1M_SAVES";

/// The tables the sections read, cut down to the columns they use, with a season of two teams.
const SCHEMA: &str = "
PRAGMA page_size = 4096;
CREATE TABLE Countries (CountryID INTEGER PRIMARY KEY NOT NULL, Name TEXT NOT NULL, EnumName TEXT NOT NULL);
CREATE TABLE Seasons (SeasonID INTEGER PRIMARY KEY NOT NULL);
CREATE TABLE Teams (Formula INTEGER NOT NULL DEFAULT 1, TeamID INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL,
  TeamName TEXT NOT NULL, TeamNameLocKey TEXT NOT NULL, IsCustomTeam INTEGER NOT NULL DEFAULT 0);
CREATE TABLE Player (FirstName TEXT, LastName TEXT, TeamID INTEGER REFERENCES Teams (TeamID));
CREATE TABLE Player_State (Day INTEGER, CurrentSeason INTEGER);
CREATE TABLE Board_Confidence (Season INTEGER PRIMARY KEY NOT NULL, Confidence INTEGER NOT NULL,
  FOREIGN KEY (Season) REFERENCES Seasons (SeasonID));
CREATE TABLE Finance_TeamBalance (TeamID INTEGER UNIQUE NOT NULL, Balance bigint(20) NOT NULL,
  FOREIGN KEY (TeamID) REFERENCES Teams (TeamID));
CREATE TABLE Staff_Enum_StaffType (StaffType INTEGER PRIMARY KEY NOT NULL, Name TEXT NOT NULL);
CREATE TABLE Staff_Enum_PerformanceStatTypes (Value INTEGER PRIMARY KEY NOT NULL, Name TEXT NOT NULL);
CREATE TABLE Staff_BasicData (StaffID INTEGER PRIMARY KEY NOT NULL, FirstName TEXT NOT NULL, LastName TEXT NOT NULL,
  CountryID INTEGER NOT NULL REFERENCES Countries (CountryID), DOB INTEGER NOT NULL DEFAULT 0);
CREATE TABLE Staff_GameData (StaffID INTEGER PRIMARY KEY NOT NULL REFERENCES Staff_BasicData (StaffID),
  StaffType INTEGER NOT NULL REFERENCES Staff_Enum_StaffType (StaffType), RetirementAge INTEGER NOT NULL DEFAULT 60,
  Retired INTEGER NOT NULL DEFAULT 0);
CREATE TABLE Staff_DriverData (StaffID INTEGER PRIMARY KEY NOT NULL REFERENCES Staff_GameData (StaffID),
  Improvability INTEGER NOT NULL DEFAULT 50, Aggression INTEGER NOT NULL DEFAULT 50,
  DriverCode TEXT NOT NULL, Marketability INTEGER NOT NULL DEFAULT 50, HasSuperLicense INTEGER NOT NULL DEFAULT 0);
CREATE TABLE Staff_State (StaffID INTEGER PRIMARY KEY NOT NULL REFERENCES Staff_GameData (StaffID),
  Mentality INTEGER NOT NULL DEFAULT 50);
CREATE TABLE Staff_Contracts (StaffID INTEGER NOT NULL, ContractType INTEGER NOT NULL DEFAULT 0,
  TeamID INTEGER NOT NULL, PosInTeam INTEGER NOT NULL, EndSeason INTEGER NOT NULL DEFAULT 2025,
  Salary INTEGER NOT NULL DEFAULT 100000, PRIMARY KEY (StaffID, ContractType, TeamID),
  FOREIGN KEY (StaffID) REFERENCES Staff_GameData (StaffID), FOREIGN KEY (TeamID) REFERENCES Teams (TeamID));
CREATE TABLE Staff_PerformanceStats (StaffID INTEGER NOT NULL, StatID INTEGER NOT NULL, Val INTEGER NOT NULL,
  Max INTEGER NOT NULL DEFAULT 100, PRIMARY KEY (StaffID, StatID),
  FOREIGN KEY (StaffID) REFERENCES Staff_GameData (StaffID),
  FOREIGN KEY (StatID) REFERENCES Staff_Enum_PerformanceStatTypes (Value));
CREATE TABLE Building_Enum_Types (Type INTEGER PRIMARY KEY NOT NULL, Name TEXT NOT NULL);
CREATE TABLE Building_Enum_States (State INTEGER PRIMARY KEY NOT NULL, Name TEXT NOT NULL);
CREATE TABLE Buildings (BuildingID INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL, Type INTEGER NOT NULL,
  Name TEXT NOT NULL, UpgradeLevel INTEGER NOT NULL DEFAULT 0, FOREIGN KEY (Type) REFERENCES Building_Enum_Types (Type));
CREATE TABLE Buildings_HQ (BuildingID INTEGER NOT NULL, BuildingType INTEGER NOT NULL, TeamID INTEGER NOT NULL,
  DegradationValue decimal (4, 3) NOT NULL DEFAULT (1), BuildingState INTEGER NOT NULL,
  PRIMARY KEY (BuildingType, TeamID), FOREIGN KEY (BuildingID) REFERENCES Buildings (BuildingID),
  FOREIGN KEY (BuildingState) REFERENCES Building_Enum_States (State), FOREIGN KEY (TeamID) REFERENCES Teams (TeamID));
CREATE TABLE Parts_Enum_Type (Value INTEGER PRIMARY KEY NOT NULL, Name TEXT NOT NULL);
CREATE TABLE Parts_Enum_Stats (Value INTEGER PRIMARY KEY NOT NULL, Name TEXT NOT NULL);
CREATE TABLE Parts_Designs (DesignID INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL, PartType INTEGER NOT NULL,
  BuildWorkMax INTEGER NOT NULL DEFAULT 2000, DesignNumber INTEGER NOT NULL DEFAULT 0, TeamID INTEGER NOT NULL,
  FOREIGN KEY (TeamID) REFERENCES Teams (TeamID), FOREIGN KEY (PartType) REFERENCES Parts_Enum_Type (Value));
CREATE TABLE Parts_Designs_StatValues (DesignID INTEGER NOT NULL, PartStat INTEGER NOT NULL,
  Value decimal (8, 4) NOT NULL, UnitValue decimal (8, 4) NOT NULL DEFAULT 0.0, PRIMARY KEY (DesignID, PartStat),
  FOREIGN KEY (DesignID) REFERENCES Parts_Designs (DesignID), FOREIGN KEY (PartStat) REFERENCES Parts_Enum_Stats (Value));
CREATE TABLE Parts_Items (ItemID INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL, DesignID INTEGER NOT NULL,
  BuildWork INTEGER NOT NULL DEFAULT 0, Condition decimal (7, 6) NOT NULL DEFAULT 1.0,
  ManufactureNumber INTEGER NOT NULL DEFAULT 0, AssociatedCar INTEGER DEFAULT NULL,
  FOREIGN KEY (DesignID) REFERENCES Parts_Designs (DesignID));
CREATE TABLE Parts_CarLoadout (TeamID INTEGER NOT NULL, LoadoutID INTEGER NOT NULL, PartType INTEGER NOT NULL,
  DesignID INTEGER DEFAULT NULL, ItemID INTEGER DEFAULT NULL, PRIMARY KEY (TeamID, LoadoutID, PartType),
  FOREIGN KEY (DesignID) REFERENCES Parts_Designs (DesignID), FOREIGN KEY (TeamID) REFERENCES Teams (TeamID));
CREATE TABLE Races_Tracks (TrackID INTEGER PRIMARY KEY NOT NULL, Name TEXT NOT NULL);
CREATE TABLE Races_Enum_WeekendType (Type INTEGER PRIMARY KEY NOT NULL, Name TEXT NOT NULL);
CREATE TABLE Races_Enum_State (State INTEGER PRIMARY KEY NOT NULL, Name TEXT NOT NULL);
CREATE TABLE Races (RaceID INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL, SeasonID INTEGER NOT NULL, Day INTEGER NOT NULL,
  TrackID INTEGER NOT NULL, State INTEGER NOT NULL, RainPractice decimal (4, 3) NOT NULL,
  TemperaturePractice decimal (3, 1) NOT NULL, WeatherStatePractice INTEGER NOT NULL,
  RainQualifying decimal (4, 3) NOT NULL, TemperatureQualifying decimal (3, 1) NOT NULL,
  WeatherStateQualifying INTEGER NOT NULL, RainRace decimal (4, 3) NOT NULL, TemperatureRace decimal (3, 1) NOT NULL,
  WeatherStateRace INTEGER NOT NULL, WeekendType INTEGER NOT NULL DEFAULT 0 REFERENCES Races_Enum_WeekendType (Type),
  FOREIGN KEY (State) REFERENCES Races_Enum_State (State), FOREIGN KEY (SeasonID) REFERENCES Seasons (SeasonID),
  FOREIGN KEY (TrackID) REFERENCES Races_Tracks (TrackID));
CREATE TABLE Regulations_Enum_Changes (ChangeID INTEGER PRIMARY KEY NOT NULL, Name TEXT NOT NULL,
  CurrentValue bigint (20) NOT NULL, PreviousValue INTEGER NOT NULL DEFAULT 0, MinValue bigint (20) NOT NULL,
  MaxValue bigint (20) NOT NULL);

INSERT INTO Countries VALUES (1, '[Nationality_UnitedKingdom]', 'UnitedKingdom'), (2, '[Nationality_Monaco]', 'Monaco');
INSERT INTO Seasons VALUES (2024), (2025);
INSERT INTO Teams VALUES (1, 1, 'Ferrari', '[TeamName_F1_Ferrari]', 0), (1, 2, 'McLaren', '[TeamName_F1_McLaren]', 0),
  (2, 3, 'Prema', '[TeamName_F2_Prema]', 0);
INSERT INTO Player VALUES ('Jo', 'Manager', 2);
INSERT INTO Player_State VALUES (45737, 2025);
INSERT INTO Board_Confidence VALUES (2025, 80);
INSERT INTO Finance_TeamBalance VALUES (1, 1000000), (2, 2898454);
INSERT INTO Staff_Enum_StaffType VALUES (0, 'Driver'), (2, 'RaceEngineer');
INSERT INTO Staff_Enum_PerformanceStatTypes VALUES (2, 'Cornering'), (3, 'Braking'), (25, 'Feedback');
INSERT INTO Staff_BasicData VALUES
  (1, '[StaffName_Forename_Male_Lewis]', '[StaffName_Surname_Hamilton]', 1, 31054),
  (2, '[StaffName_Forename_Male_Charles]', '[StaffName_Surname_Leclerc]', 2, 35719),
  (3, '[StaffName_Forename_Male_Lando]', '[StaffName_Surname_Norris]', 1, 36459),
  (4, '[StaffName_Forename_Male_Oscar]', '[StaffName_Surname_Piastri]', 1, 36975),
  (5, '[StaffName_Forename_Male_Free]', '[StaffName_Surname_Agent]', 1, 37000),
  (6, '[StaffName_Forename_Male_Pete]', '[StaffName_Surname_Engineer]', 1, 30000);
INSERT INTO Staff_GameData VALUES (1, 0, 42, 0), (2, 0, 35, 0), (3, 0, 36, 0), (4, 0, 36, 0), (5, 0, 36, 0), (6, 2, 60, 0);
INSERT INTO Staff_DriverData VALUES (1, 5, 55, '[DriverCode_Ham]', 97, 1), (2, 45, 32, '[DriverCode_Lec]', 93, 1),
  (3, 40, 50, '[DriverCode_Nor]', 90, 1), (4, 60, 40, '[DriverCode_Pia]', 85, 1), (5, 50, 50, '[DriverCode_Age]', 10, 0);
INSERT INTO Staff_State VALUES (1, 40), (2, 62), (3, 50), (4, 50), (5, 50), (6, 50);
INSERT INTO Staff_Contracts VALUES (1, 0, 1, 2, 2026, 50000000), (2, 0, 1, 1, 2026, 19500000),
  (3, 0, 2, 1, 2027, 20000000), (4, 0, 2, 2, 2026, 10000000), (6, 0, 2, 1, 2026, 900000);
INSERT INTO Staff_PerformanceStats VALUES (1, 2, 93, 100), (1, 3, 95, 100), (2, 2, 90, 100), (2, 3, 88, 100),
  (3, 2, 91, 100), (3, 3, 89, 100), (4, 2, 88, 100), (4, 3, 87, 100), (5, 2, 50, 100), (5, 3, 50, 100), (6, 25, 70, 100);
INSERT INTO Building_Enum_Types VALUES (1, 'Weather Centre'), (2, 'Design Centre');
INSERT INTO Building_Enum_States VALUES (1, 'Constructing'), (2, 'Open');
INSERT INTO Buildings VALUES (10, 1, '[Building_Weather0]', 0), (11, 1, '[Building_Weather1]', 1),
  (12, 1, '[Building_Weather2]', 2), (20, 2, '[Building_Design1]', 1), (21, 2, '[Building_Design2]', 2);
INSERT INTO Buildings_HQ VALUES (11, 1, 1, 0.5, 2), (20, 2, 1, 0.9, 2), (12, 1, 2, 0.99, 2), (21, 2, 2, 1.0, 2);
INSERT INTO Parts_Enum_Type VALUES (0, 'Engine'), (4, 'FrontWing');
INSERT INTO Parts_Enum_Stats VALUES (7, 'LowSpeedDownforce'), (10, 'Power');
INSERT INTO Parts_Designs VALUES (1, 0, 2000, 1, 1), (2, 4, 500, 1, 1), (3, 0, 2000, 1, 2), (4, 4, 500, 2, 2),
  (5, 4, 500, 3, 2);
INSERT INTO Parts_Designs_StatValues VALUES (1, 10, 500, 90), (3, 10, 750, 95), (2, 7, 498.2, 4.0),
  (4, 7, 548.0, 4.1), (5, 7, 597.8, 4.2);
INSERT INTO Parts_Items VALUES (1, 1, 2000, 0.8, 1, 1), (2, 2, 500, 1.0, 1, 1), (3, 4, 500, 0.5, 1, 1),
  (4, 4, 100, 1.0, 2, NULL);
INSERT INTO Parts_CarLoadout VALUES (1, 1, 0, 1, 1), (1, 1, 4, 2, 2), (2, 1, 0, 3, NULL), (2, 1, 4, 4, 3);
INSERT INTO Races_Tracks VALUES (1, 'AlbertPark'), (2, 'Bahrain'), (10, 'Silverstone');
INSERT INTO Races_Enum_WeekendType VALUES (0, 'Normal'), (1, 'Sprint');
INSERT INTO Races_Enum_State VALUES (0, 'Pending'), (1, 'InProgress'), (2, 'Complete');
INSERT INTO Races VALUES (1, 2025, 45725, 2, 2, 0, 30, 0, 0, 30, 0, 0, 30, 0, 0),
  (2, 2025, 45739, 1, 0, 0.1, 22, 1, 0.2, 21, 1, 0.3, 20, 2, 0),
  (3, 2025, 45753, 10, 0, 0.5, 18, 4, 0.5, 18, 4, 0.5, 18, 4, 1),
  (4, 2024, 45400, 1, 2, 0, 20, 0, 0, 20, 0, 0, 20, 0, 0);
INSERT INTO Regulations_Enum_Changes VALUES (2, 'SpendingCap', 139200000, 139200000, 125000000, 175000000),
  (3, 'EngineLimit', 4, 4, 2, 6);
";

fn fixture_db() -> Vec<u8> {
    let t = temp("fixture-db");
    let path = t.join("career.db");
    let conn = rusqlite::Connection::open(&path).unwrap();
    conn.execute_batch(SCHEMA).unwrap();
    drop(conn);
    let bytes = std::fs::read(&path).unwrap();
    std::fs::remove_dir_all(&t).ok();
    bytes
}

fn fixture(name: &str) -> (PathBuf, PathBuf) {
    let t = temp(name);
    let path = t.join("save0.sav");
    let db = fixture_db();
    std::fs::write(&path, career_file([&db, b"older".as_slice(), b"oldest"])).unwrap();
    (t.join("data"), path)
}

fn cell<'a>(view: &'a View, row: i64, field: &str) -> &'a CellView {
    &view.row(row).unwrap().cells[view.field(field).unwrap()]
}

#[test]
fn every_section_reads_the_fixture() {
    let (_, path) = fixture("sections");
    let career = Career::open(&path).unwrap();
    for (id, title) in SECTIONS {
        let view = career.view(id).unwrap();
        assert_eq!(view.title, *title);
        assert!(
            !view.rows.is_empty() || ["chiefs", "aero", "directors"].contains(id),
            "{id} has no rows"
        );
    }
    let drivers = career.view("drivers").unwrap();
    assert_eq!(drivers.rows.len(), 5);
    assert_eq!(drivers.rows[0].label, "Charles Leclerc");
    assert_eq!(cell(&drivers, 1, "first").text, "Lewis");
    assert_eq!(cell(&drivers, 1, "code").text, "HAM");
    assert_eq!(cell(&drivers, 1, "country").text, "United Kingdom");
    assert_eq!(cell(&drivers, 1, "born").text, "1985-01-07");
    assert_eq!(cell(&drivers, 1, "age").text, "40");
    assert_eq!(cell(&drivers, 1, "team").text, "Ferrari");
    assert_eq!(cell(&drivers, 1, "salary").text, "$50,000,000");
    assert_eq!(cell(&drivers, 1, "stat2").value, Cell::Int(93));
    assert_eq!(drivers.fields[drivers.field("stat2").unwrap()].label, "Cornering");
    assert!(
        cell(&drivers, 5, "team").target.is_none(),
        "a free agent has no contract to edit"
    );
    assert!(drivers.field("stat25").is_none());
    let engineers = career.view("engineers").unwrap();
    assert_eq!(engineers.rows.len(), 1);
    assert_eq!(cell(&engineers, 6, "stat25").value, Cell::Int(70));
    let facilities = career.view("facilities").unwrap();
    let level = &facilities.rows[0].cells[facilities.field("level").unwrap()];
    assert_eq!(level.text, "Level 1");
    assert_eq!(
        facilities
            .choices(0, facilities.field("level").unwrap())
            .unwrap()
            .len(),
        3
    );
    let calendar = career.view("calendar").unwrap();
    assert_eq!(calendar.rows.len(), 3);
    assert!(
        cell(&calendar, 1, "track").target.is_none(),
        "a finished race is locked"
    );
    assert_eq!(cell(&calendar, 3, "weekend").text, "Sprint");
    assert_eq!(calendar.rows[2].label, "Round 3 Silverstone");
    let teams = career.view("teams").unwrap();
    assert_eq!(teams.rows.len(), 2);
    assert_eq!(cell(&teams, 2, "balance").text, "$2,898,454");
}

#[test]
fn edits_save_back_with_a_backup_and_a_fresh_description() {
    let (root, path) = fixture("edit");
    let before = std::fs::read(&path).unwrap();
    let mut career = Career::open(&path).unwrap();
    career.set_field("drivers", 1, "first", "Kimi").unwrap();
    career.set_field("drivers", 1, "stat2", "99").unwrap();
    career.set_field("drivers", 1, "country", "Monaco").unwrap();
    career.set_field("teams", 2, "balance", "$150,000,000").unwrap();
    career.set_field("career", 1, "first", "Alex").unwrap();
    career.set_field("calendar", 3, "rain_r", "75%").unwrap();
    career
        .set_field("facilities", 2, "level", "Level 2")
        .unwrap_or_else(|e| panic!("{e}"));
    assert_eq!(career.changes().len(), 7);
    assert_eq!(career.changes()[0].label, "Lewis Hamilton: First name");
    let backup = career.save(&root).unwrap().unwrap();
    assert_eq!(std::fs::read(backup).unwrap(), before);
    assert!(!career.dirty());

    let again = Career::open(&path).unwrap();
    let drivers = again.view("drivers").unwrap();
    assert_eq!(
        cell(&drivers, 1, "first").value,
        Cell::Text("[STRING_LITERAL:Value=|Kimi|]".into())
    );
    assert_eq!(cell(&drivers, 1, "first").text, "Kimi");
    assert_eq!(cell(&drivers, 1, "stat2").value, Cell::Int(99));
    assert_eq!(cell(&drivers, 1, "country").text, "Monaco");
    assert_eq!(
        cell(&again.view("teams").unwrap(), 2, "balance").value,
        Cell::Int(150_000_000)
    );
    assert_eq!(
        cell(&again.view("calendar").unwrap(), 3, "rain_r").value,
        Cell::Real(0.75)
    );
    let meta = again.meta().unwrap();
    assert_eq!(meta.first_name, "Alex");
    assert_eq!(
        (meta.current_race, meta.track_id, meta.races_in_season),
        (2, 1, 3)
    );
    let save = saves::read(&path).unwrap();
    assert_eq!(save.older, [b"older".to_vec(), b"oldest".to_vec()]);
    assert_eq!(
        meta.checksum,
        crate::game_folder::baseline::hex(&md5_of(&save.db))
    );
}

fn md5_of(bytes: &[u8]) -> [u8; 16] {
    use md5::{Digest, Md5};
    Md5::digest(bytes).into()
}

#[test]
fn bad_edits_are_refused_and_change_nothing() {
    let (root, path) = fixture("refuse");
    let mut career = Career::open(&path).unwrap();
    let refused = |c: &mut Career, s: &str, row: i64, f: &str, v: &str| {
        c.set_field(s, row, f, v).unwrap_err().to_string()
    };
    assert!(refused(&mut career, "drivers", 1, "stat2", "101").contains("0 to 100"));
    assert!(refused(&mut career, "drivers", 1, "first", "a|b").contains("name"));
    assert!(refused(&mut career, "drivers", 1, "first", "").contains("empty"));
    assert!(refused(&mut career, "drivers", 1, "team", "Williams").contains("not one of"));
    assert!(refused(&mut career, "drivers", 1, "age", "30").contains("can't be changed"));
    assert!(refused(&mut career, "regulations", 3, "value", "9").contains("2 to 6"));
    assert!(refused(&mut career, "calendar", 2, "date", "2024-03-01").contains("not in 2025"));
    assert!(refused(&mut career, "calendar", 2, "date", "2025-04-06").contains("two races"));
    assert!(refused(&mut career, "calendar", 2, "track", "Silverstone").contains("twice"));
    assert!(refused(&mut career, "drivers", 1, "seat", "1").contains("two drivers have seat 1"));
    let err = career
        .set_raw("Staff_BasicData", 1, "CountryID", "77")
        .unwrap_err()
        .to_string();
    assert!(err.contains("point at a row Countries doesn't have"), "{err}");
    let err = career
        .set_raw("Staff_BasicData", 1, "StaffID", "77")
        .unwrap_err()
        .to_string();
    assert!(err.contains("key"), "{err}");
    let err = career.set_raw("Nope", 1, "X", "1").unwrap_err().to_string();
    assert!(err.contains("no table Nope"), "{err}");
    assert!(career.changes().is_empty());
    assert!(!career.dirty());
    assert_eq!(career.save(&root).unwrap(), None);
    assert_eq!(
        cell(&career.view("drivers").unwrap(), 1, "stat2").value,
        Cell::Int(93)
    );
}

#[test]
fn a_rating_moves_its_value_along_the_designs_line() {
    let (_, path) = fixture("rating");
    let mut career = Career::open(&path).unwrap();
    let made = career.set_field("car", 3, "rating", "4.3").unwrap();
    assert_eq!(made.len(), 2);
    let car = career.view("car").unwrap();
    let Cell::Real(v) = cell(&car, 3, "value").value else {
        panic!("value is a number");
    };
    assert!((v - 647.6).abs() < 0.01, "{v}");
}

#[test]
fn raw_tables_page_search_and_set() {
    let (_, path) = fixture("raw");
    let mut career = Career::open(&path).unwrap();
    let tables = career.db().tables().unwrap();
    assert!(tables.iter().any(|t| t.name == "Races" && t.rows == 4));
    let page = career
        .db()
        .rows("staff_basicdata", Some("Norris"), 0, 10)
        .unwrap();
    assert_eq!(page.table, "Staff_BasicData");
    assert_eq!((page.total, page.rows.len()), (1, 1));
    assert_eq!(page.rows[0].rowid, 3);
    let page = career.db().rows("Races", None, 1, 2).unwrap();
    assert_eq!((page.total, page.rows.len(), page.rows[0].rowid), (4, 2, 2));
    assert!(
        page.columns
            .iter()
            .any(|c| c.name == "TrackID" && c.refs.as_ref().is_some_and(|r| r.0 == "Races_Tracks"))
    );
    career.set_raw("races_tracks", 10, "name", "Sepang").unwrap();
    assert_eq!(career.changes()[0].before, Cell::Text("Silverstone".into()));
    career.discard().unwrap();
    assert!(career.changes().is_empty());
    let page = career
        .db()
        .rows("Races_Tracks", Some("Silverstone"), 0, 10)
        .unwrap();
    assert_eq!(page.total, 1);
}

#[test]
fn export_and_import_a_whole_database() {
    let (root, path) = fixture("export");
    let mut career = Career::open(&path).unwrap();
    let out = root.parent().unwrap().join("career.db");
    career.export(&out).unwrap();
    let conn = rusqlite::Connection::open(&out).unwrap();
    conn.execute("UPDATE Finance_TeamBalance SET Balance = 5 WHERE TeamID = 1", [])
        .unwrap();
    drop(conn);
    career.import(&out).unwrap();
    assert!(career.dirty());
    career.save(&root).unwrap();
    let again = Career::open(&path).unwrap();
    assert_eq!(
        cell(&again.view("teams").unwrap(), 1, "balance").value,
        Cell::Int(5)
    );
    let junk = root.parent().unwrap().join("junk.db");
    std::fs::write(&junk, b"not sqlite").unwrap();
    assert!(career.import(&junk).is_err());
}

#[test]
fn real_saves_open_in_every_section_and_save_back() {
    let Ok(dir) = std::env::var(REAL) else {
        eprintln!("skipped: set {REAL} to a folder of F1 Manager 2024 saves");
        return;
    };
    let t = temp("real-career");
    for listed in saves::list(std::path::Path::new(&dir)) {
        let path = t.join(listed.path.file_name().unwrap());
        std::fs::copy(&listed.path, &path).unwrap();
        let mut career = Career::open(&path).unwrap();
        for (id, _) in SECTIONS {
            let view = career
                .view(id)
                .unwrap_or_else(|e| panic!("{}: {id}: {e}", listed.name));
            assert!(!view.rows.is_empty(), "{}: {id} has no rows", listed.name);
        }
        let drivers = career.view("drivers").unwrap();
        let first = drivers.rows[0].id;
        career.set_field("drivers", first, "first", "Swofty").unwrap();
        let team = career.view("teams").unwrap().rows[0].id;
        career.set_field("teams", team, "balance", "123456789").unwrap();
        let meta = career.meta().unwrap();
        career.save(&t.join("data")).unwrap();
        let again = Career::open(&path).unwrap();
        assert_eq!(
            cell(&again.view("drivers").unwrap(), first, "first").text,
            "Swofty"
        );
        assert_eq!(
            cell(&again.view("teams").unwrap(), team, "balance").value,
            Cell::Int(123_456_789)
        );
        let after = again.meta().unwrap();
        assert_eq!(
            (
                after.day,
                after.team_id,
                &after.team,
                after.current_race,
                after.track_id
            ),
            (
                meta.day,
                meta.team_id,
                &meta.team,
                meta.current_race,
                meta.track_id
            ),
            "{}: the description of an unchanged career moved",
            listed.name
        );
        assert_ne!(after.checksum, meta.checksum);
    }
    std::fs::remove_dir_all(&t).ok();
}
