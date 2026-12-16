use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};

use serde::Serialize;

use super::{dates, shift};
use crate::games::f1_manager_24::build::careers::TABLE as MARKER;
use crate::games::f1_manager_24::career::db::Db;
use crate::games::f1_manager_24::career::describe;
use crate::games::f1_manager_24::saves::{self, Save};
use crate::{Error, Result, io_err};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Races {
    Total,
    NoSprints,
}

pub const RACES_IN_SEASON: Races = Races::Total;

pub fn races_in_season(db: &Db, rule: Races) -> Result<i64> {
    let which = match rule {
        Races::Total => "",
        Races::NoSprints => " AND WeekendType <> 1",
    };
    db.conn
        .query_row(
            &format!(
                "SELECT count(*) FROM Races WHERE SeasonID = (SELECT CurrentSeason FROM Player_State){which}"
            ),
            [],
            |r| r.get(0),
        )
        .map_err(|e| Error::Other(format!("season rewrite: {e}")))
}

static NEXT: AtomicU64 = AtomicU64::new(0);

#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct Started {
    pub career: String,
    pub year: i64,
    pub day: i64,
    pub races: i64,
    pub backup: PathBuf,
    #[serde(skip_serializing_if = "Vec::is_empty")]
    pub repairs: Vec<String>,
    #[serde(skip_serializing_if = "Vec::is_empty")]
    pub notes: Vec<String>,
}

#[cfg(not(test))]
const REREAD_WAIT: std::time::Duration = std::time::Duration::from_secs(2);
#[cfg(test)]
const REREAD_WAIT: std::time::Duration = std::time::Duration::from_millis(20);
#[cfg(not(test))]
const REREAD_GAP: std::time::Duration = std::time::Duration::from_millis(500);
#[cfg(test)]
const REREAD_GAP: std::time::Duration = std::time::Duration::from_millis(5);

pub(super) struct Recheck<'a> {
    pub game: &'a dyn Fn() -> Vec<u32>,
    pub reverted: &'a mut dyn FnMut() -> Result<bool>,
    pub print: &'a dyn Fn() -> Option<(u64, u64)>,
    pub redo: &'a mut dyn FnMut() -> Result<()>,
}

fn pids(pids: &[u32]) -> String {
    if pids.is_empty() {
        "the game is not running".into()
    } else {
        format!(
            "the game is running (pid {})",
            pids.iter().map(u32::to_string).collect::<Vec<_>>().join(", ")
        )
    }
}

pub(super) fn recheck(
    wait: std::time::Duration,
    gap: std::time::Duration,
    r: Recheck,
) -> Result<Vec<String>> {
    let mut notes = Vec::new();
    std::thread::sleep(wait);
    notes.push(format!(
        "re-read {} ms after the write: {}",
        wait.as_millis(),
        pids(&(r.game)())
    ));
    if !(r.reverted)()? {
        notes.push("the save still holds the season".into());
        return Ok(notes);
    }
    let first = (r.print)();
    std::thread::sleep(gap);
    if (r.print)() != first {
        return Err(Error::Other(format!(
            "the save went back to the stock career after it was written and something is still writing it ({}). Your save was not overwritten again; close the game, then press Play again",
            pids(&(r.game)())
        )));
    }
    notes.push(format!(
        "the save reverted to the stock career after the write and is no longer changing ({}), writing the season once more",
        pids(&(r.game)())
    ));
    (r.redo)()?;
    std::thread::sleep(wait);
    if (r.reverted)()? {
        return Err(Error::Other(format!(
            "the save went back to the stock career twice ({}). Close the game, then press Play again",
            pids(&(r.game)())
        )));
    }
    notes.push("the second write held".into());
    Ok(notes)
}

fn print_of(path: &Path) -> Option<(u64, u64)> {
    let m = std::fs::metadata(path).ok()?;
    let t = m
        .modified()
        .ok()?
        .duration_since(std::time::UNIX_EPOCH)
        .ok()?
        .as_nanos() as u64;
    Some((t, m.len()))
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct Of {
    pub career: String,
    pub year: i64,
}

pub fn career_of(save: &Save) -> Result<Of> {
    let db = Db::open(&save.db)?;
    let marker = |key: &str| -> Option<String> {
        db.conn
            .query_row(
                &format!("SELECT Value FROM {MARKER} WHERE Key = ?1"),
                [key],
                |r| r.get(0),
            )
            .ok()
    };
    let season: i64 = db
        .conn
        .query_row("SELECT CurrentSeason FROM Player_State", [], |r| {
            r.get::<_, Option<i64>>(0)
        })
        .ok()
        .flatten()
        .unwrap_or_default();
    Ok(match marker("career") {
        Some(career) => Of {
            year: marker("year").and_then(|y| y.parse().ok()).unwrap_or(season),
            career,
        },
        None => Of {
            career: "stock".into(),
            year: season,
        },
    })
}

pub fn already(path: &Path, career_ids: &[&str]) -> Option<Started> {
    let save = saves::read(path).ok()?;
    let of = career_of(&save).ok()?;
    if !career_ids.contains(&of.career.as_str()) {
        return None;
    }
    let db = Db::open(&save.db).ok()?;
    Some(Started {
        career: of.career,
        year: of.year,
        day: save.meta()?.day,
        races: races_in_season(&db, RACES_IN_SEASON).ok()?,
        backup: backup_path(path),
        repairs: Vec::new(),
        notes: Vec::new(),
    })
}

fn temp(tag: &str) -> PathBuf {
    std::env::temp_dir().join(format!(
        "swofty-f1m-{tag}-{}-{}.db",
        std::process::id(),
        NEXT.fetch_add(1, Ordering::Relaxed)
    ))
}

pub fn backup_path(save: &Path) -> PathBuf {
    let name = save
        .file_name()
        .map(|n| n.to_string_lossy().into_owned())
        .unwrap_or_default();
    save.with_file_name(format!("{name}.swofty-pre-start"))
}

pub fn rewrite_save(save: &Save, season: &Path, volta: &[u8], created: &str) -> Result<(Save, shift::Done)> {
    let db = Db::open(&save.db)?;
    let volta_path = temp("volta");
    std::fs::write(&volta_path, volta).map_err(io_err(&volta_path))?;
    let done = shift::rewrite(&db, season, &volta_path, created);
    std::fs::remove_file(&volta_path).ok();
    let done = done?;
    let bytes = db.bytes()?;
    let mut out = save.clone();
    out.db = bytes.clone();
    out.older[0] = bytes;
    describe(&db, &mut out)?;
    let counted = races_in_season(&db, RACES_IN_SEASON)?;
    if let Ok(n) = i8::try_from(counted) {
        out.set_meta(
            "RacesInSeason",
            crate::games::f1_manager_24::saves::gvas::Value::Int8(n),
        );
    }
    out.mirror_meta();
    Ok((out, done))
}

/// Rewrites the fresh stock career in the save at `path` into the season of the career type whose database is
/// `season` (`volta` is the player's own Volta bytes): copies the save to `<name>.swofty-pre-start` beside it, rewrites
/// db1 and db2 to the season (db3 stays empty), sets the `Swofty_Career` marker, brings the header's two
/// descriptions and checksums up to date, and restores the copy on any failure. `root` is the data folder (its
/// save backups). A save that already has a career type is refused.
pub fn start(root: &Path, path: &Path, season: &Path, volta: &[u8]) -> Result<Started> {
    let save = saves::read(path)?;
    if career_of(&save)?.career != "stock" {
        return Err(Error::Other(format!(
            "{} already has a career type",
            path.display()
        )));
    }
    let backup = backup_path(path);
    std::fs::copy(path, &backup).map_err(io_err(&backup))?;
    let restore = |e: Error| {
        std::fs::copy(&backup, path).ok();
        e
    };
    let (rewritten, done) =
        rewrite_save(&save, season, volta, &dates::iso(crate::time::now_secs())).map_err(&restore)?;
    saves::write(root, path, &rewritten).map_err(&restore)?;
    let check = || -> Result<()> {
        let back = saves::read(path)?;
        let of = career_of(&back)?;
        let meta = back
            .meta()
            .ok_or_else(|| Error::Other("the rewritten save has no description".into()))?;
        let mut off = Vec::new();
        if of.career != done.career {
            off.push(format!("career {} for {}", of.career, done.career));
        }
        if of.year != done.year {
            off.push(format!("year {} for {}", of.year, done.year));
        }
        if meta.day != done.day {
            off.push(format!("header day {} for {}", meta.day, done.day));
        }
        if !off.is_empty() {
            return Err(Error::Other(format!(
                "the rewritten save doesn't read back as the season ({})",
                off.join(", ")
            )));
        }
        Ok(())
    };
    check().map_err(&restore)?;
    let mut redo = || -> Result<()> {
        let again = saves::read(path)?;
        let (bytes, _) = rewrite_save(&again, season, volta, &dates::iso(crate::time::now_secs()))?;
        saves::write(root, path, &bytes)?;
        check()
    };
    let notes = recheck(
        REREAD_WAIT,
        REREAD_GAP,
        Recheck {
            game: &|| super::super::play::running().into_iter().map(|r| r.pid).collect(),
            reverted: &mut || Ok(career_of(&saves::read(path)?)?.career == "stock"),
            print: &|| print_of(path),
            redo: &mut redo,
        },
    )?;
    Ok(Started {
        career: done.career,
        year: done.year,
        day: done.day,
        races: done.races,
        backup,
        repairs: done.repairs,
        notes,
    })
}

#[derive(Debug)]
pub struct Released {
    pub changed: bool,
    pub backup: Option<PathBuf>,
}

pub fn release_backup(save: &Path) -> PathBuf {
    let name = save
        .file_name()
        .map(|n| n.to_string_lossy().into_owned())
        .unwrap_or_default();
    save.with_file_name(format!("{name}.swofty-pre-release"))
}

pub fn release(root: &Path, path: &Path, fresh_only: bool) -> Result<Released> {
    let mut save = saves::read(path)?;
    let mut changed = false;
    let mut released = |bytes: &mut Vec<u8>| -> Result<()> {
        if bytes.is_empty() {
            return Ok(());
        }
        let db = Db::open(bytes)?;
        if shift::release_tutorial(&db.conn, fresh_only)? {
            *bytes = db.bytes()?;
            changed = true;
        }
        Ok(())
    };
    released(&mut save.db)?;
    for older in &mut save.older {
        released(older)?;
    }
    if !changed {
        return Ok(Released {
            changed: false,
            backup: None,
        });
    }
    let backup = release_backup(path);
    if !backup.exists() {
        std::fs::copy(path, &backup).map_err(io_err(&backup))?;
    }
    let restore = |e: Error| {
        std::fs::copy(&backup, path).ok();
        e
    };
    saves::write(root, path, &save).map_err(&restore)?;
    let check = || -> Result<()> {
        let back = saves::read(path)?;
        let db = Db::open(&back.db)?;
        if shift::release_tutorial(&db.conn, fresh_only)? {
            return Err(Error::Other("the tutorial is still on after the repair".into()));
        }
        Ok(())
    };
    check().map_err(&restore)?;
    Ok(Released {
        changed: true,
        backup: Some(backup),
    })
}

pub fn release_newest(root: &Path, saves_dir: &Path) -> Option<String> {
    let newest = saves::list(saves_dir).into_iter().next()?;
    let save = saves::read(&newest.path).ok()?;
    if career_of(&save).ok()?.career == "stock" {
        return None;
    }
    let released = release(root, &newest.path, true).ok()?;
    let backup = released.backup?;
    Some(format!(
        "Turned off the first-time tutorial that was stuck in {}. The save before is {}.",
        newest.name,
        backup.display()
    ))
}

pub fn repair_feeder(root: &Path, path: &Path) -> Result<bool> {
    let mut save = saves::read(path)?;
    let mut changed = false;
    let mut fixed = |bytes: &mut Vec<u8>| -> Result<()> {
        if bytes.is_empty() {
            return Ok(());
        }
        let db = Db::open(bytes)?;
        if shift::repair_feeder(&db.conn)? + shift::repair_engagement(&db.conn)? > 0 {
            *bytes = db.bytes()?;
            changed = true;
        }
        Ok(())
    };
    fixed(&mut save.db)?;
    for older in &mut save.older {
        fixed(older)?;
    }
    if !changed {
        return Ok(false);
    }
    let backup = path.with_file_name(format!(
        "{}.swofty-pre-feeder",
        path.file_name()
            .map(|n| n.to_string_lossy().into_owned())
            .unwrap_or_default()
    ));
    if !backup.exists() {
        std::fs::copy(path, &backup).map_err(io_err(&backup))?;
    }
    saves::write(root, path, &save).inspect_err(|_| {
        std::fs::copy(&backup, path).ok();
    })?;
    Ok(true)
}

pub fn repair_feeder_all(root: &Path, saves_dir: &Path) -> Option<String> {
    let fixed: Vec<String> = saves::list(saves_dir)
        .into_iter()
        .filter(|s| {
            saves::read(&s.path)
                .ok()
                .and_then(|r| career_of(&r).ok())
                .is_some_and(|c| c.career != "stock")
        })
        .filter(|s| repair_feeder(root, &s.path).unwrap_or(false))
        .map(|s| s.name)
        .collect();
    if fixed.is_empty() {
        return None;
    }
    Some(format!(
        "Gave last season's Formula 2 and 3 standings their positions in {}, and moved the sponsor engagement start off the first of the month, so the scouting email on 21 April, 13 September and the Continue button on 1 April no longer hang the game.",
        fixed.join(", ")
    ))
}
