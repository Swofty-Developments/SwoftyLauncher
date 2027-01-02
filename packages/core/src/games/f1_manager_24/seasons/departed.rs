//! The people of an earlier season pack that a Progressive career's current season doesn't have. Their name keys and
//! pictures are scoped to the old season, so the names are written out as text and the marker records whose picture
//! each one had.

use std::cell::{OnceCell, RefCell};
use std::collections::{BTreeMap, BTreeSet};
use std::path::{Path, PathBuf};

use rusqlite::{Connection, OptionalExtension};
use serde_json::Value;

use super::advance::{ROW, STOCK_YEAR, season_id};
use super::shift::{exists, one, sql};
use crate::games::f1_manager_24::build::addons::{Folder, OnAddon};
use crate::games::f1_manager_24::build::careers::TABLE as MARKER;
use crate::games::f1_manager_24::build::records;
use crate::games::f1_manager_24::career::db::Db;
use crate::games::f1_manager_24::career::names;
use crate::{Error, Result};

pub const NAME: &str = "departed_names";
const PHOTOS: &str = "photos";
const TEXT: &str = include_str!("departed_text.sql");
const SAME: &str = include_str!("departed_same.sql");

/// What a season's pack says only while a career is in that season.
#[derive(Debug, Clone, Default)]
pub(super) struct Words {
    /// The English text of each name key, by the key without its brackets.
    pub strings: BTreeMap<String, String>,
    /// The staff ids it has a picture of.
    pub faces: BTreeSet<i64>,
}

/// The [`Words`] of each year's installed season pack, on or off. The game's own season has none. The add-ons are
/// read once, when first asked for.
pub(super) fn installed(root: &Path) -> impl Fn(i64) -> Option<Words> {
    let folder = Folder::new(root);
    let addons = OnceCell::new();
    let read = RefCell::new(BTreeMap::new());
    move |year| {
        read.borrow_mut()
            .entry(year)
            .or_insert_with(|| words_of(addons.get_or_init(|| folder.installed()), year))
            .clone()
    }
}

fn words_of(addons: &[OnAddon], year: i64) -> Option<Words> {
    if year == STOCK_YEAR {
        return Some(Words::default());
    }
    let career = season_id(year);
    let id = career.split('/').next()?;
    let addon = addons.iter().find(|a| a.id == id)?;
    let mut words = Words::default();
    for r in records::collect(std::slice::from_ref(addon)).0 {
        if !r.careers().contains(&career) {
            continue;
        }
        match r.registry.as_str() {
            "string" if r.key.starts_with("StaffName_") || r.key.starts_with("DriverCode_") => {
                if let Some(en) = r.data.get("en").and_then(Value::as_str) {
                    words.strings.insert(r.key, en.to_owned());
                }
            }
            "image" => words.faces.extend(pictured(&r.key)),
            _ => {}
        }
    }
    Some(words)
}

fn pictured(key: &str) -> Option<i64> {
    let (id, part) = key.strip_prefix("staff.")?.split_once('.')?;
    matches!(part, "face" | "body").then(|| id.parse().ok())?
}

fn marker(conn: &Connection, key: &str) -> Result<Option<String>> {
    Ok(conn
        .query_row(
            &format!("SELECT Value FROM main.{MARKER} WHERE Key = ?1"),
            [key],
            |r| r.get::<_, Option<String>>(0),
        )
        .optional()
        .map_err(sql)?
        .flatten())
}

/// The first and current year of a Progressive career that has moved on.
fn switched(conn: &Connection) -> Result<Option<(i64, i64)>> {
    for table in [MARKER, "Staff_BasicData", "Staff_DriverData"] {
        if !exists(conn, "main", table)? {
            return Ok(None);
        }
    }
    let start = marker(conn, ROW)?
        .and_then(|m| serde_json::from_str::<Value>(&m).ok())
        .and_then(|m| m.get("start")?.as_i64());
    let year = marker(conn, "year")?.and_then(|y| y.parse::<i64>().ok());
    Ok(start.zip(year).filter(|(start, year)| *start > 0 && start < year))
}

fn photos_of(text: &str) -> BTreeMap<i64, (i64, i64)> {
    text.split(',')
        .filter_map(|entry| {
            let (id, from) = entry.split_once('=')?;
            let (year, pack) = from.split_once(':')?;
            Some((id.parse().ok()?, (year.parse().ok()?, pack.parse().ok()?)))
        })
        .collect()
}

/// Whose picture each departed person had, as `(the career's id, the season's year, that pack's id)`.
pub(super) fn photos(conn: &Connection) -> Result<Vec<(i64, i64, i64)>> {
    if !exists(conn, "main", MARKER)? {
        return Ok(Vec::new());
    }
    Ok(photos_of(&marker(conn, PHOTOS)?.unwrap_or_default())
        .into_iter()
        .map(|(id, (year, pack))| (id, year, pack))
        .collect())
}

pub(super) fn photos_in(career: &[u8]) -> Vec<(i64, i64, i64)> {
    Db::open(career)
        .and_then(|db| photos(&db.conn))
        .unwrap_or_default()
}

/// `(the career's id, the pack's id)` of everyone in the career whom the season database at `pack` pictures.
fn same(conn: &Connection, pack: &Path, faces: &BTreeSet<i64>) -> Result<Vec<(i64, i64)>> {
    if faces.is_empty() {
        return Ok(Vec::new());
    }
    let path = pack
        .to_str()
        .ok_or_else(|| Error::Other(format!("{}: not a text path", pack.display())))?;
    conn.execute("ATTACH DATABASE ?1 AS o", [path]).map_err(sql)?;
    let found = (|| -> Result<Vec<(i64, i64)>> {
        conn.execute_batch("DELETE FROM temp._face; DELETE FROM temp._same")
            .map_err(sql)?;
        for id in faces {
            conn.execute("INSERT INTO temp._face VALUES (?1)", [id])
                .map_err(sql)?;
        }
        conn.execute_batch(SAME).map_err(sql)?;
        conn.prepare("SELECT id, pack FROM temp._same")
            .and_then(|mut s| s.query_map([], |r| Ok((r.get(0)?, r.get(1)?)))?.collect())
            .map_err(sql)
    })();
    conn.execute_batch("DETACH DATABASE o").map_err(sql)?;
    found
}

/// The marker's new picture list, or None where the current season's database isn't there to tell who has left.
fn listed(
    conn: &Connection,
    packs: &dyn Fn(i64) -> Option<PathBuf>,
    year: i64,
    now: &Words,
    old: &[(i64, Words)],
) -> Result<Option<String>> {
    let Some(current) = packs(year).filter(|p| p.is_file()) else {
        return Ok(None);
    };
    let mut found = BTreeMap::new();
    let mut checked = BTreeSet::new();
    for (from, words) in old {
        let Some(pack) = packs(*from).filter(|p| p.is_file()) else {
            continue;
        };
        checked.insert(*from);
        for (id, theirs) in same(conn, &pack, &words.faces)? {
            found.entry(id).or_insert((*from, theirs));
        }
    }
    // An entry whose season can't be looked at again stays as it was recorded.
    for (id, from) in photos_of(&marker(conn, PHOTOS)?.unwrap_or_default()) {
        if !checked.contains(&from.0) {
            found.entry(id).or_insert(from);
        }
    }
    for (id, _) in same(conn, &current, &now.faces)? {
        found.remove(&id);
    }
    Ok(Some(
        found
            .iter()
            .map(|(id, (from, theirs))| format!("{id}={from}:{theirs}"))
            .collect::<Vec<_>>()
            .join(","),
    ))
}

fn written(conn: &Connection, photos: Option<&str>) -> Result<usize> {
    let before = one(conn, "SELECT total_changes()")?;
    conn.execute_batch(TEXT).map_err(sql)?;
    if let Some(list) = photos
        && marker(conn, PHOTOS)?.unwrap_or_default() != list
    {
        conn.execute(
            &format!("INSERT OR REPLACE INTO main.{MARKER} (Key, Value) VALUES (?1, ?2)"),
            [PHOTOS, list],
        )
        .map_err(sql)?;
    }
    Ok(usize::try_from(one(conn, "SELECT total_changes()")? - before).unwrap_or_default())
}

pub(super) fn repair(
    conn: &Connection,
    packs: &dyn Fn(i64) -> Option<PathBuf>,
    words: &dyn Fn(i64) -> Option<Words>,
) -> Result<usize> {
    let Some((start, year)) = switched(conn)? else {
        return Ok(0);
    };
    // Without the current season's pack there is no telling which keys it defines.
    let Some(now) = words(year) else {
        return Ok(0);
    };
    let old: Vec<(i64, Words)> = (start..year).rev().filter_map(|y| Some((y, words(y)?))).collect();
    conn.execute_batch(
        "DROP TABLE IF EXISTS temp._text; DROP TABLE IF EXISTS temp._said;
         DROP TABLE IF EXISTS temp._face; DROP TABLE IF EXISTS temp._same;
         CREATE TEMP TABLE _text (key TEXT PRIMARY KEY, text TEXT);
         CREATE TEMP TABLE _said (key TEXT PRIMARY KEY, text TEXT);
         CREATE TEMP TABLE _face (id INTEGER PRIMARY KEY);
         CREATE TEMP TABLE _same (id INTEGER PRIMARY KEY, pack INTEGER);",
    )
    .map_err(sql)?;
    for (_, words) in &old {
        for (key, en) in &words.strings {
            let bracketed = format!("[{key}]");
            conn.execute(
                "INSERT OR IGNORE INTO temp._said VALUES (?1, ?2)",
                [&bracketed, en],
            )
            .map_err(sql)?;
            if !now.strings.contains_key(key) && names::literal_ok(en) {
                conn.execute(
                    "INSERT OR IGNORE INTO temp._text VALUES (?1, ?2)",
                    [&bracketed, &names::literal(en)],
                )
                .map_err(sql)?;
            }
        }
    }
    for (key, en) in &now.strings {
        conn.execute(
            "INSERT OR IGNORE INTO temp._said VALUES (?1, ?2)",
            [&format!("[{key}]"), en],
        )
        .map_err(sql)?;
    }
    // A season database that can't be read costs the pictures, never the names.
    let photos = listed(conn, packs, year, &now, &old).unwrap_or_else(|e| {
        eprintln!("swofty-core: {NAME}: the pictures were left as they were: {e}");
        None
    });
    conn.execute_batch("SAVEPOINT departed").map_err(sql)?;
    let done = written(conn, photos.as_deref());
    match done {
        Ok(_) => conn.execute_batch("RELEASE departed").map_err(sql)?,
        Err(_) => {
            conn.execute_batch("ROLLBACK TO departed; RELEASE departed").ok();
        }
    }
    conn.execute_batch(
        "DROP TABLE temp._text; DROP TABLE temp._said; DROP TABLE temp._face; DROP TABLE temp._same",
    )
    .map_err(sql)?;
    done
}
