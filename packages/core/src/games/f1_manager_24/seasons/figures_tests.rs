use rusqlite::Connection;

use super::figures::{fit, relation, repair};
use super::start::repair_before_share;
use crate::games::f1_manager_24::saves;
use crate::games::f1_manager_24::saves::tests::career_file;

const CAREER: &str = "
CREATE TABLE Parts_Designs (DesignID INTEGER PRIMARY KEY, PartType INTEGER NOT NULL);
CREATE TABLE Parts_Designs_StatValues (DesignID INTEGER NOT NULL, PartStat INTEGER NOT NULL, Value REAL NOT NULL,
  UnitValue REAL NOT NULL, PRIMARY KEY (DesignID, PartStat));
CREATE TABLE Swofty_Career (Key TEXT PRIMARY KEY NOT NULL, Value TEXT);
INSERT INTO Swofty_Career VALUES ('career', 'swofty.f1m-seasons-2008/2008');
INSERT INTO Parts_Designs VALUES (1, 0), (2, 4), (3, 4);
INSERT INTO Parts_Designs_StatValues VALUES (1, 10, 1000, 90), (2, 7, 616, 5.51), (2, 2, 500, 50), (2, 15, 500, 1),
  (3, 9, 561, 7.56);
";

fn career(extra: &str) -> Connection {
    let c = Connection::open_in_memory().unwrap();
    c.execute_batch(CAREER).unwrap();
    c.execute_batch(extra).unwrap();
    c
}

fn figures(c: &Connection) -> Vec<f64> {
    c.prepare("SELECT UnitValue FROM Parts_Designs_StatValues ORDER BY DesignID, PartStat")
        .unwrap()
        .query_map([], |r| r.get(0))
        .unwrap()
        .map(Result::unwrap)
        .collect()
}

#[test]
fn the_lines_give_the_stock_games_figures() {
    for (part, stat, score, figure) in [
        (0, 10, 750.0, 95.0),
        (0, 10, 500.0, 90.0),
        (0, 6, 500.0, 75.0),
        (0, 11, 250.0, 80.0),
        (0, 12, 850.0, 82.75),
        (0, 14, 400.0, 68.0),
        (4, 7, 640.8, 4.28),
        (4, 8, 653.1, 6.31),
        (4, 9, 591.2, 7.59),
        (8, 2, 657.6, 65.76),
        (3, 15, 500.0, 5150.0),
    ] {
        let (base, slope) = relation(part, stat).unwrap();
        assert!((base + slope * score - figure).abs() < 0.01, "{part} {stat}");
    }
}

#[test]
fn only_figures_off_the_stock_line_are_rewritten() {
    let c = career("");
    assert_eq!(fit(&c).unwrap(), 2);
    assert_eq!(figures(&c), [100.0, 50.0, 4.23, 1.0, 7.56]);
    assert_eq!(fit(&c).unwrap(), 0);
}

#[test]
fn a_career_is_repaired_once_and_only_when_it_is_ours_and_not_shared() {
    let c = career("");
    assert_eq!(repair(&c).unwrap(), 2);
    c.execute_batch("UPDATE Parts_Designs_StatValues SET UnitValue = 90 WHERE PartStat = 10")
        .unwrap();
    assert_eq!(repair(&c).unwrap(), 0);
    for untouched in [
        "UPDATE Swofty_Career SET Value = 'someone.else/2008' WHERE Key = 'career'",
        "DELETE FROM Swofty_Career",
        "CREATE TABLE Swofty_Lineage (CareerID TEXT)",
    ] {
        let c = career(untouched);
        let before = figures(&c);
        assert_eq!(repair(&c).unwrap(), 0, "{untouched}");
        assert_eq!(figures(&c), before);
    }
}

#[test]
fn the_save_a_room_takes_is_repaired_before_and_left_alone_once_shared() {
    let dir = std::env::temp_dir().join(format!("swofty-f1m-figures-{}", std::process::id()));
    std::fs::remove_dir_all(&dir).ok();
    std::fs::create_dir_all(&dir).unwrap();
    let bytes = |extra: &str| {
        let path = dir.join("career.db");
        std::fs::remove_file(&path).ok();
        let c = Connection::open(&path).unwrap();
        c.execute_batch(CAREER).unwrap();
        c.execute_batch(extra).unwrap();
        drop(c);
        std::fs::read(path).unwrap()
    };
    let slot = dir.join("save1.sav");
    let own = bytes("");
    std::fs::write(&slot, career_file([&own, &own, &own])).unwrap();
    assert!(repair_before_share(&dir, &slot).unwrap());
    assert!(dir.join("save1.sav.swofty-pre-figures").is_file());
    assert_ne!(saves::read(&slot).unwrap().db, own);
    let shared = bytes("CREATE TABLE Swofty_Lineage (CareerID TEXT)");
    std::fs::write(&slot, career_file([&shared, &shared, &shared])).unwrap();
    assert!(!repair_before_share(&dir, &slot).unwrap());
    assert_eq!(saves::read(&slot).unwrap().db, shared);
    std::fs::remove_dir_all(&dir).ok();
}
