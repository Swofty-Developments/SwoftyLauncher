//! The careers a track addon leaves behind. A career made or edited while a track addon in a free slot was on keeps
//! races in that slot, and a free slot (one the stock calendar leaves out) has no level of its own in the game, so with
//! no track addon in it that weekend can't load. Play reads the career saves first and stops, naming the career,
//! while one of them still races in a free slot that no track addon on takes.

use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use std::sync::{Mutex, PoisonError};

use rusqlite::{Connection, OpenFlags};

use super::super::build::addons::{Folder, OnAddon, Source};
use super::super::build::records::{self, Picks, Schemas};
use super::super::build::{self, Std};
use super::super::saves::{self, Listed};
use super::{SLOTS, Slot, Track};
use crate::{Error, Result};

/// A free slot a career database still races in.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Unrun {
    pub slot: u32,
    /// Its races of this season or later that haven't finished.
    pub races: i64,
    /// Its template is on, so the seasons to come race there too.
    pub template: bool,
}

/// A career that races in a free slot no track addon on takes.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Stranded {
    /// The career's manager and save, such as `Jacob Nardella (save1)`.
    pub career: String,
    pub slot: &'static Slot,
    pub unrun: Unrun,
    /// The installed addons whose tracks take the slot, by name.
    pub addons: Vec<String>,
}

/// What each save read had, by path, with the time and size it had then.
type Known = BTreeMap<PathBuf, (i64, u64, Vec<Unrun>)>;

/// The saves read so far: Play reads only the saves that changed.
static READ: Mutex<Known> = Mutex::new(BTreeMap::new());

/// The slots the stock calendar leaves out, which have no level of their own.
fn free() -> impl Iterator<Item = &'static Slot> {
    SLOTS.iter().filter(|s| !s.raced)
}

/// The free slots the career database `conn` still races in: races of this season or later that haven't finished,
/// and templates that are on.
pub fn unrun(conn: &Connection) -> rusqlite::Result<Vec<Unrun>> {
    let mut out = Vec::new();
    for slot in free() {
        let races: i64 = conn.query_row(
            "SELECT count(*) FROM Races WHERE TrackID = ?1 AND State <> 2 \
             AND SeasonID >= coalesce((SELECT CurrentSeason FROM Player_State), 0)",
            [slot.id],
            |r| r.get(0),
        )?;
        let template = conn
            .prepare("SELECT 1 FROM Races_Templates WHERE TrackID = ?1 AND Disabled = 0")?
            .exists([slot.id])?;
        if races > 0 || template {
            out.push(Unrun {
                slot: slot.id,
                races,
                template,
            });
        }
    }
    Ok(out)
}

/// [`unrun`] for the save `save`, read through a copy of its database in `work`, or taken from [`READ`].
fn read(save: &Listed, work: &Path) -> Result<Vec<Unrun>> {
    let mut known = READ.lock().unwrap_or_else(PoisonError::into_inner);
    if let Some((modified, size, found)) = known.get(&save.path)
        && *modified == save.modified
        && *size == save.size
    {
        return Ok(found.clone());
    }
    let db = saves::read(&save.path)?.db;
    std::fs::create_dir_all(work).map_err(|e| Error::Other(format!("{}: {e}", work.display())))?;
    let path = work.join("career-check.db");
    std::fs::write(&path, &db).map_err(|e| Error::Other(format!("{}: {e}", path.display())))?;
    let found = Connection::open_with_flags(&path, OpenFlags::SQLITE_OPEN_READ_ONLY).and_then(|c| unrun(&c));
    std::fs::remove_file(&path).ok();
    let found = found.map_err(|e| Error::Other(format!("{}: {e}", save.path.display())))?;
    known.insert(save.path.clone(), (save.modified, save.size, found.clone()));
    Ok(found)
}

/// The slots the track records of `addons` take.
fn taken(addons: &[OnAddon], schemas: &Schemas, picks: &Picks) -> Vec<u32> {
    records::resolve(addons, schemas, picks)
        .of("track")
        .iter()
        .filter_map(|r| serde_json::from_value::<Track>(r.data.clone()).ok())
        .filter_map(|t| Slot::by_key(&t.slot))
        .map(|s| s.id)
        .collect()
}

fn career_name(save: &Listed) -> String {
    let manager = save
        .meta
        .as_ref()
        .map(|m| format!("{} {}", m.first_name, m.last_name).trim().to_owned())
        .filter(|m| !m.is_empty());
    match manager {
        Some(m) => format!("{m} ({})", save.name),
        None => save.name.clone(),
    }
}

/// The careers in the saves folder `saves_dir` that race in a free slot no track addon on in the data folder `root`
/// takes. A save that can't be read is left to the game.
pub fn stranded(root: &Path, saves_dir: &Path) -> Vec<Stranded> {
    stranded_with(root, saves_dir, &Std::find().schemas)
}

/// [`stranded`] with the registries' `schemas`.
pub fn stranded_with(root: &Path, saves_dir: &Path, schemas: &Schemas) -> Vec<Stranded> {
    let folder = Folder::new(root);
    let (on, _) = folder.on();
    let now = taken(&on, schemas, &folder.picks());
    if free().all(|s| now.contains(&s.id)) {
        return Vec::new();
    }
    let work = build::build_dir(root);
    let mut installed: Option<Vec<(String, Vec<u32>)>> = None;
    let mut out = Vec::new();
    for save in saves::list(saves_dir) {
        let Ok(found) = read(&save, &work) else {
            continue;
        };
        for unrun in found.into_iter().filter(|u| !now.contains(&u.slot)) {
            let Some(slot) = SLOTS.iter().find(|s| s.id == unrun.slot) else {
                continue;
            };
            let installed = installed.get_or_insert_with(|| {
                folder
                    .installed()
                    .iter()
                    .map(|a| {
                        let one = taken(std::slice::from_ref(a), schemas, &Picks::default());
                        (a.name.clone(), one)
                    })
                    .collect()
            });
            let addons = installed
                .iter()
                .filter(|(_, slots)| slots.contains(&slot.id))
                .map(|(name, _)| name.clone())
                .collect();
            out.push(Stranded {
                career: career_name(&save),
                slot,
                unrun,
                addons,
            });
        }
    }
    out
}

/// A slot's name in words: `paul_ricard` is "Paul Ricard".
fn slot_words(slot: &Slot) -> String {
    slot.key
        .split('_')
        .map(|w| {
            let mut c = w.chars();
            c.next()
                .map(|f| f.to_uppercase().chain(c).collect())
                .unwrap_or_default()
        })
        .collect::<Vec<String>>()
        .join(" ")
}

/// Why Play stops for `stranded`: each career, the slot it races in and what gets past it.
pub fn refusal(stranded: &[Stranded]) -> String {
    let lines: Vec<String> = stranded
        .iter()
        .map(|s| {
            let when = match (s.unrun.races, s.unrun.template) {
                (0, _) => "next season".to_owned(),
                (1, false) => "in a race still to come".to_owned(),
                (1, true) => "in a race still to come and next season".to_owned(),
                (n, false) => format!("in {n} races still to come"),
                (n, true) => format!("in {n} races still to come and next season"),
            };
            let fix = match s.addons.as_slice() {
                [] => "install and turn on the track addon it was made with".to_owned(),
                names => format!("turn {} back on", names.join(" or ")),
            };
            format!(
                "the career {} races in the {} track slot {when}, and no track addon on takes that slot, so that \
                 weekend can't load; {fix}",
                s.career,
                slot_words(s.slot)
            )
        })
        .collect();
    format!(
        "Play stops before F1 Manager 2024 starts: {}",
        lines.join(". Also, ")
    )
}
