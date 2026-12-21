use std::path::{Path, PathBuf};

use rusqlite::{Connection, OptionalExtension};
use serde_json::{Map, Value, json};

use super::shift::{exists, fk_violations, one, sql};
use super::start::refresh;
use crate::games::f1_manager_24::build::addons::{Folder, OnAddon, Source};
use crate::games::f1_manager_24::build::{self, careers::TABLE as MARKER};
use crate::games::f1_manager_24::career::db::Db;
use crate::games::f1_manager_24::saves::{self, Save};
use crate::{Error, Result, io_err};

pub const ADDON: &str = "swofty.f1m-progressive";
pub const ROW: &str = "progressive";
pub const ADVANCED: &str = "advance";

const OPTION: &str = "progressive";
const END_YEAR: &str = "end_year";
const DEFAULT_END: i64 = 2026;
const POLICY: &[&str] = &[include_str!("advance_policy.sql")];

#[derive(Debug, Clone, PartialEq)]
pub struct Due {
    pub year: i64,
    pub from: i64,
    pub settings: Map<String, Value>,
}

#[derive(Debug, Clone, PartialEq)]
pub enum Look {
    Nothing,
    Refused(String),
    Due(Due),
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Outcome {
    Nothing,
    Applied(i64),
    Left(String),
}

pub fn marker_of(save: &Save) -> Option<Value> {
    let db = Db::open(&save.db).ok()?;
    if !exists(&db.conn, "main", MARKER).ok()? {
        return None;
    }
    serde_json::from_str(&row(&db.conn, ROW).ok()??).ok()
}

pub fn season_id(year: i64) -> String {
    format!("swofty.f1m-seasons-{year}/{year}")
}

fn row(conn: &Connection, key: &str) -> Result<Option<String>> {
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

fn year_setting(settings: &Map<String, Value>, key: &str) -> Option<i64> {
    match settings.get(key)? {
        Value::String(s) => s.parse().ok(),
        Value::Number(n) => n.as_i64(),
        _ => None,
    }
}

pub fn look(conn: &Connection) -> Result<Look> {
    if !exists(conn, "main", MARKER)? {
        return Ok(Look::Nothing);
    }
    let Some(text) = row(conn, ROW)? else {
        return Ok(Look::Nothing);
    };
    let marker: Value = serde_json::from_str(&text)
        .map_err(|e| Error::Other(format!("the career's {ROW} marker is not JSON: {e}")))?;
    let settings = marker
        .get("settings")
        .and_then(Value::as_object)
        .cloned()
        .unwrap_or_default();
    let year: i64 = row(conn, "year")?
        .and_then(|y| y.parse().ok())
        .unwrap_or_default();
    let season = one(conn, "SELECT CurrentSeason FROM main.Player_State")?;
    let end = year_setting(&settings, END_YEAR).unwrap_or(DEFAULT_END);
    if season <= year || season > end {
        return Ok(Look::Nothing);
    }
    let played = one(
        conn,
        &format!("SELECT count(*) FROM main.Races WHERE SeasonID = {season} AND State <> 0"),
    )?;
    if played > 0 {
        return Ok(Look::Refused(format!(
            "{played} round(s) of {season} are already played, so the {season} season is not applied and the save stays as the game made it"
        )));
    }
    let from = marker
        .get("applied")
        .and_then(Value::as_i64)
        .filter(|a| *a > 0)
        .unwrap_or(year);
    Ok(Look::Due(Due {
        year: season,
        from,
        settings,
    }))
}

fn body(conn: &Connection, due: &Due, steps: &[&str], before: i64) -> Result<()> {
    conn.execute_batch(
        "CREATE TEMP TABLE advance (Year INTEGER NOT NULL, FromYear INTEGER NOT NULL);\
         CREATE TEMP TABLE advance_settings (Key TEXT PRIMARY KEY NOT NULL, Value TEXT);",
    )
    .map_err(sql)?;
    conn.execute("INSERT INTO temp.advance VALUES (?1, ?2)", [due.year, due.from])
        .map_err(sql)?;
    for (key, value) in &due.settings {
        let text = match value {
            Value::String(s) => s.clone(),
            other => other.to_string(),
        };
        conn.execute(
            "INSERT INTO temp.advance_settings VALUES (?1, ?2)",
            rusqlite::params![key, text],
        )
        .map_err(sql)?;
    }
    for step in steps {
        conn.execute_batch(step).map_err(sql)?;
    }
    conn.execute_batch(&format!(
        "INSERT OR REPLACE INTO main.{MARKER} (Key, Value) SELECT Key, Value FROM s.{MARKER};"
    ))
    .map_err(sql)?;
    let marker = json!({
        "start": serde_json::from_str::<Value>(&row(conn, ROW)?.unwrap_or_default())
            .ok()
            .and_then(|m| m.get("start").cloned())
            .unwrap_or(Value::Null),
        "settings": due.settings,
        "applied": due.year,
    });
    conn.execute(
        &format!("UPDATE main.{MARKER} SET Value = ?1 WHERE Key = ?2"),
        rusqlite::params![marker.to_string(), ROW],
    )
    .map_err(sql)?;
    conn.execute_batch("DROP TABLE temp.advance; DROP TABLE temp.advance_settings;")
        .map_err(sql)?;
    let ok: String = conn
        .query_row("PRAGMA main.integrity_check", [], |r| r.get(0))
        .map_err(sql)?;
    if ok != "ok" {
        return Err(Error::Other(format!(
            "the {} season fails its integrity check: {ok}",
            due.year
        )));
    }
    let (after, kinds) = fk_violations(conn)?;
    if after > before {
        return Err(Error::Other(format!(
            "the {} season leaves {after} foreign key violations ({before} before): {kinds}",
            due.year
        )));
    }
    Ok(())
}

fn path_text(path: &Path) -> Result<&str> {
    path.to_str()
        .ok_or_else(|| Error::Other(format!("{}: not a text path", path.display())))
}

pub fn apply(conn: &Connection, due: &Due, season: &Path, last: &Path, steps: &[&str]) -> Result<()> {
    let attached = conn
        .execute("ATTACH DATABASE ?1 AS s", [path_text(season)?])
        .map_err(sql)
        .and_then(|_| {
            conn.execute("ATTACH DATABASE ?1 AS v", [path_text(last)?])
                .map_err(sql)
        });
    let done = attached.and_then(|_| {
        let before = fk_violations(conn)?.0;
        conn.execute_batch("BEGIN IMMEDIATE").map_err(sql)?;
        match body(conn, due, steps, before) {
            Ok(()) => conn.execute_batch("COMMIT").map_err(sql),
            Err(e) => {
                conn.execute_batch("ROLLBACK").ok();
                Err(e)
            }
        }
    });
    conn.execute_batch("DETACH DATABASE s").ok();
    conn.execute_batch("DETACH DATABASE v").ok();
    done
}

pub fn backup_path(save: &Path) -> PathBuf {
    let name = save
        .file_name()
        .map(|n| n.to_string_lossy().into_owned())
        .unwrap_or_default();
    save.with_file_name(format!("{name}.swofty-pre-advance"))
}

pub fn advance_save(root: &Path, path: &Path, packs: &dyn Fn(i64) -> Option<PathBuf>) -> Result<Outcome> {
    let mut save = saves::read(path)?;
    if save.db.is_empty() {
        return Ok(Outcome::Nothing);
    }
    let db = Db::open(&save.db)?;
    let due = match look(&db.conn)? {
        Look::Nothing => return Ok(Outcome::Nothing),
        Look::Refused(why) => return Ok(Outcome::Left(why)),
        Look::Due(due) => due,
    };
    let Some(season) = packs(due.year) else {
        return Ok(Outcome::Left(format!(
            "the {} season pack is not built, so the career stays on {}",
            due.year, due.from
        )));
    };
    let Some(last) = packs(due.from) else {
        return Ok(Outcome::Left(format!(
            "the {} season pack the career was last on is not built, so {} is not applied",
            due.from, due.year
        )));
    };
    let before = std::fs::read(path).map_err(io_err(path))?;
    apply(&db.conn, &due, &season, &last, POLICY)?;
    let bytes = db.bytes()?;
    save.db = bytes.clone();
    save.older[0] = bytes;
    refresh(&db, &mut save)?;
    let backup = backup_path(path);
    std::fs::write(&backup, &before).map_err(io_err(&backup))?;
    saves::write_aged(root, path, &save).inspect_err(|_| {
        std::fs::write(path, &before).ok();
    })?;
    Ok(Outcome::Applied(due.year))
}

pub fn built_packs(root: &Path) -> impl Fn(i64) -> Option<PathBuf> {
    let built = build::saved(&build::build_dir(root));
    move |year| {
        let id = season_id(year);
        built
            .as_ref()?
            .careers
            .iter()
            .find(|c| c.id == id)
            .map(|c| c.path.clone())
    }
}

pub fn snapshot(addon: &OnAddon, start: i64) -> Option<Value> {
    if addon.id != ADDON || !matches!(addon.option(OPTION).as_deref(), Some("true" | "on")) {
        return None;
    }
    let settings: Map<String, Value> = addon
        .option_list
        .iter()
        .filter_map(|o| o.get("id").and_then(Value::as_str))
        .filter_map(|id| Some((id.to_owned(), Value::String(addon.option(id)?))))
        .collect();
    Some(json!({ "start": start, "settings": settings, "applied": start }))
}

pub fn mark_start(root: &Path, save: &mut Save, year: i64) -> Result<()> {
    let (on, _) = Folder::new(root).on();
    let Some(marker) = on.iter().find_map(|a| snapshot(a, year)) else {
        return Ok(());
    };
    let db = Db::open(&save.db)?;
    db.conn
        .execute(
            &format!("INSERT OR REPLACE INTO {MARKER} (Key, Value) VALUES (?1, ?2)"),
            rusqlite::params![ROW, marker.to_string()],
        )
        .map_err(sql)?;
    let bytes = db.bytes()?;
    save.db = bytes.clone();
    save.older[0] = bytes;
    Ok(())
}
