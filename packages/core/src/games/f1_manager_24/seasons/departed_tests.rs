use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

use rusqlite::Connection;
use serde_json::{Value, json};

use super::advance::{CTX_STEP, Due, MARKER_STEP, STAFF_STEP, apply};
use super::advance_tests::{person, world};
use super::departed::{Words, photos, repair};

const TAKUMA: &str = "Forename_Male_Takuma_sw";
const SATO: &str = "Surname_Sato_sw";
const ADRIAN: &str = "Forename_Male_Adrian_sw";
const SUTIL: &str = "Surname_Sutil_sw";

struct Dir(PathBuf);

impl Drop for Dir {
    fn drop(&mut self) {
        std::fs::remove_dir_all(&self.0).ok();
    }
}

fn words(year: i64) -> Words {
    let (strings, faces): (Vec<(String, &str)>, &[i64]) = match year {
        2008 => (
            vec![
                (format!("StaffName_{TAKUMA}"), "Takuma"),
                (format!("StaffName_{SATO}"), "Sato"),
                (format!("StaffName_{ADRIAN}"), "Adrian"),
                (format!("StaffName_{SUTIL}"), "Sutil"),
                ("DriverCode_Sat".to_owned(), "SAT"),
            ],
            &[2000, 2001],
        ),
        _ => (
            vec![
                (format!("StaffName_{ADRIAN}"), "Adrian"),
                (format!("StaffName_{SUTIL}"), "Sutil"),
            ],
            &[2014],
        ),
    };
    Words {
        strings: strings
            .into_iter()
            .map(|(k, v)| (k, v.to_owned()))
            .collect::<BTreeMap<_, _>>(),
        faces: faces.iter().copied().collect(),
    }
}

fn named(c: &Connection, id: i64, first: &str, last: &str, born: i64) {
    person(c, id, "", born);
    c.execute(
        "UPDATE Staff_BasicData SET FirstName = ?2, LastName = ?3 WHERE StaffID = ?1",
        rusqlite::params![id, format!("[StaffName_{first}]"), format!("[StaffName_{last}]")],
    )
    .unwrap();
}

fn pack(dir: &Path, year: i64, name: &str) -> PathBuf {
    let path = dir.join(name);
    let c = Connection::open(&path).unwrap();
    c.execute_batch("PRAGMA synchronous = OFF").unwrap();
    world(&c);
    c.execute_batch(&format!("INSERT INTO Swofty_Career VALUES ('year', '{year}')"))
        .unwrap();
    named(&c, 2001, ADRIAN, SUTIL, 30_327);
    if year == 2008 {
        named(&c, 2000, TAKUMA, SATO, 28_000);
    } else {
        named(&c, 2014, "Forename_Male_Jenson_sw", "Surname_Button_sw", 29_000);
    }
    path
}

fn rows(c: &Connection, query: &str) -> Vec<String> {
    c.prepare(query)
        .unwrap()
        .query_map([], |r| r.get(0))
        .unwrap()
        .collect::<rusqlite::Result<_>>()
        .unwrap()
}

fn name_of(c: &Connection, id: i64) -> String {
    rows(
        c,
        &format!(
            "SELECT b.FirstName || ' ' || b.LastName || ' ' || IFNULL(d.DriverCode, '') \
             FROM Staff_BasicData b JOIN Staff_DriverData d USING (StaffID) WHERE b.StaffID = {id}"
        ),
    )
    .remove(0)
}

#[test]
fn people_the_next_season_lacks_keep_their_names_and_pictures_with_either_signings() {
    for market in ["game", "real"] {
        let dir =
            Dir(std::env::temp_dir().join(format!("swofty-f1m-departed-{market}-{}", std::process::id())));
        std::fs::remove_dir_all(&dir.0).ok();
        std::fs::create_dir_all(&dir.0).unwrap();
        let c = Connection::open_in_memory().unwrap();
        c.execute_batch("PRAGMA foreign_keys = OFF").unwrap();
        world(&c);
        let marker = json!({ "start": 2008, "settings": { "market": market }, "applied": 2008 });
        c.execute_batch(&format!(
            "INSERT INTO Player VALUES (2, 0); INSERT INTO Player_State VALUES (2009, 44927);\
             INSERT INTO Swofty_Career VALUES ('year', '2008'), ('progressive', '{marker}');"
        ))
        .unwrap();
        named(&c, 2000, TAKUMA, SATO, 28_000);
        named(&c, 2001, ADRIAN, SUTIL, 30_327);
        c.execute_batch("UPDATE Staff_DriverData SET DriverCode = '[DriverCode_Sat]' WHERE StaffID = 2000")
            .unwrap();
        let due = Due {
            year: 2009,
            from: 2008,
            settings: [("market".to_owned(), Value::String(market.into()))]
                .into_iter()
                .collect(),
        };
        apply(
            &c,
            &due,
            &pack(&dir.0, 2009, "s.db"),
            &pack(&dir.0, 2008, "v.db"),
            Some(&[CTX_STEP, STAFF_STEP, MARKER_STEP]),
        )
        .unwrap();

        let (old, new) = (pack(&dir.0, 2008, "2008.db"), pack(&dir.0, 2009, "2009.db"));
        let packs = |year: i64| Some(if year == 2008 { old.clone() } else { new.clone() });
        let said = |year: i64| Some(words(year));
        assert!(repair(&c, &packs, &said).unwrap() > 0);

        assert_eq!(
            name_of(&c, 2000),
            "[STRING_LITERAL:Value=|Takuma|] [STRING_LITERAL:Value=|Sato|] [STRING_LITERAL:Value=|SAT|]"
        );
        assert_eq!(
            name_of(&c, 2001),
            format!("[StaffName_{ADRIAN}] [StaffName_{SUTIL}] ")
        );
        assert_eq!(photos(&c).unwrap(), [(2000, 2008, 2000), (2001, 2008, 2001)]);
        let buttons: i64 = c
            .query_row(
                "SELECT count(*) FROM Staff_BasicData WHERE LastName = '[StaffName_Surname_Button_sw]'",
                [],
                |r| r.get(0),
            )
            .unwrap();
        assert_eq!(buttons, i64::from(market == "real"));
        assert_eq!(repair(&c, &packs, &said).unwrap(), 0);
    }
}

#[test]
fn a_switched_career_waits_for_the_packs_it_needs() {
    let c = Connection::open_in_memory().unwrap();
    world(&c);
    c.execute_batch(
        "INSERT INTO Swofty_Career VALUES ('year', '2009'), ('progressive', '{\"start\":2008}');",
    )
    .unwrap();
    named(&c, 2000, TAKUMA, SATO, 28_000);
    let packs = |_: i64| -> Option<PathBuf> { None };
    assert_eq!(repair(&c, &packs, &|_| None).unwrap(), 0);
    assert_eq!(
        repair(&c, &packs, &|year| (year == 2008).then(|| words(year))).unwrap(),
        0
    );
    assert_eq!(
        repair(&c, &packs, &|year| (year == 2009).then(|| words(year))).unwrap(),
        0
    );
    assert_eq!(repair(&c, &packs, &|year| Some(words(year))).unwrap(), 2);
    assert!(photos(&c).unwrap().is_empty());
}

#[test]
fn a_season_database_that_is_gone_or_broken_still_gives_the_names_back() {
    let dir = Dir(std::env::temp_dir().join(format!("swofty-f1m-departed-gone-{}", std::process::id())));
    std::fs::remove_dir_all(&dir.0).ok();
    std::fs::create_dir_all(&dir.0).unwrap();
    let (gone, broken) = (dir.0.join("gone.db"), dir.0.join("broken.db"));
    std::fs::write(
        &broken,
        "not a database, however long it is made to look to SQLite",
    )
    .unwrap();
    let sound = pack(&dir.0, 2008, "2008.db");
    let said = |year: i64| Some(words(year));
    for (old, current) in [(&gone, &sound), (&broken, &sound), (&sound, &broken)] {
        let c = Connection::open_in_memory().unwrap();
        world(&c);
        c.execute_batch(
            "INSERT INTO Swofty_Career VALUES ('year', '2009'), ('progressive', '{\"start\":2008}');",
        )
        .unwrap();
        named(&c, 2000, TAKUMA, SATO, 28_000);
        let packs = |year: i64| {
            Some(if year == 2008 {
                old.clone()
            } else {
                current.clone()
            })
        };
        assert_eq!(repair(&c, &packs, &said).unwrap(), 2);
        assert!(name_of(&c, 2000).contains("|Sato|"));
        assert!(photos(&c).unwrap().is_empty());
    }
    assert!(!gone.exists());
}
