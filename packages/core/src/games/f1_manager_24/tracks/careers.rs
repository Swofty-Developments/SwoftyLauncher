//! The careers a track addon leaves behind. A career made or edited while a track addon was on keeps races at its
//! track id, and a track id with no level of its own in the game (a free stock slot, or an own id past the stock
//! tracks) can't load that weekend without its addon. Before Play starts the game, the launcher reads the career saves
//! and asks the player about each career that still races at such an id no track addon on takes.

use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use std::sync::{Mutex, PoisonError};

use rusqlite::{Connection, OpenFlags};

use super::super::build::addons::{Folder, OnAddon, Source};
use super::super::build::records::{self, Picks, Schemas};
use super::super::build::{self, Std};
use super::super::career::db::Db;
use super::super::career::{Career, swap};
use super::super::saves::{self, Listed};
use super::{SLOTS, Slot, Track};
use crate::games::CareerAtRisk;
use crate::{Error, Result};

/// A free slot a career database still races in.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Unrun {
    pub slot: u32,
    /// Its races of this season or later that haven't finished, by `RaceID`, in calendar order.
    pub races: Vec<i64>,
    /// The round of the first of them in its season.
    pub round: Option<i64>,
    /// Its template is on, so the seasons to come race there too.
    pub template: bool,
}

/// What each save read had, by path, with the time and size it had then.
type Known = BTreeMap<PathBuf, (i64, u64, Vec<Unrun>)>;

/// The saves read so far: Play reads only the saves that changed.
static READ: Mutex<Known> = Mutex::new(BTreeMap::new());

/// A track id the games reads a career's race by.
struct Id {
    id: u32,
}

/// The slots the stock calendar leaves out, which have no level of their own.
fn free() -> impl Iterator<Item = &'static Slot> {
    SLOTS.iter().filter(|s| !s.raced)
}

/// The free slots the career database `conn` still races in: races of this season or later that haven't finished,
/// and templates that are on.
pub fn unrun(conn: &Connection) -> rusqlite::Result<Vec<Unrun>> {
    let mut out = Vec::new();
    let own: Vec<u32> = conn
        .prepare(
            "SELECT TrackID FROM Races WHERE TrackID >= 27 UNION SELECT TrackID FROM Races_Templates \
             WHERE TrackID >= 27 AND Disabled = 0 ORDER BY TrackID",
        )?
        .query_map([], |r| r.get(0))?
        .collect::<rusqlite::Result<_>>()?;
    let ids = free().map(|s| s.id).chain(own);
    for id in ids {
        let slot = Id { id };
        let races: Vec<(i64, i64)> = conn
            .prepare(
                "SELECT r.RaceID, (SELECT count(*) FROM Races o WHERE o.SeasonID = r.SeasonID AND o.Day <= r.Day) \
                 FROM Races r WHERE r.TrackID = ?1 AND r.State <> 2 \
                 AND r.SeasonID >= coalesce((SELECT CurrentSeason FROM Player_State), 0) \
                 ORDER BY r.SeasonID, r.Day",
            )?
            .query_map([slot.id], |r| Ok((r.get(0)?, r.get(1)?)))?
            .collect::<rusqlite::Result<_>>()?;
        let template = conn
            .prepare("SELECT 1 FROM Races_Templates WHERE TrackID = ?1 AND Disabled = 0")?
            .exists([slot.id])?;
        if !races.is_empty() || template {
            out.push(Unrun {
                slot: slot.id,
                round: races.first().map(|r| r.1),
                races: races.into_iter().map(|r| r.0).collect(),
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

/// Tracks by the id of the slot each takes, and their names.
type Taken = Vec<(u32, String)>;

/// The tracks of `addons` by the slot each takes.
fn taken(addons: &[OnAddon], schemas: &Schemas, picks: &Picks) -> Taken {
    records::resolve(addons, schemas, picks)
        .of("track")
        .iter()
        .filter_map(|r| serde_json::from_value::<Track>(r.data.clone()).ok())
        .filter_map(|t| t.slots().ok().map(|(s, _)| (s.id, t.name.clone())))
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
pub fn at_risk(root: &Path, saves_dir: &Path) -> Vec<CareerAtRisk> {
    at_risk_with(root, saves_dir, &Std::find().schemas)
}

/// [`at_risk`] with the registries' `schemas`.
pub fn at_risk_with(root: &Path, saves_dir: &Path, schemas: &Schemas) -> Vec<CareerAtRisk> {
    let folder = Folder::new(root);
    let (on, _) = folder.on();
    let now: Vec<u32> = taken(&on, schemas, &folder.picks())
        .into_iter()
        .map(|t| t.0)
        .collect();
    let work = build::build_dir(root);
    let mut installed: Option<Vec<(OnAddon, Taken)>> = None;
    let mut out = Vec::new();
    for save in saves::list(saves_dir) {
        let Ok(found) = read(&save, &work) else {
            continue;
        };
        for unrun in found.into_iter().filter(|u| !now.contains(&u.slot)) {
            let Some(slot) = SLOTS
                .iter()
                .find(|s| s.id == unrun.slot)
                .or_else(|| Slot::new_id(unrun.slot))
            else {
                continue;
            };
            let installed = installed.get_or_insert_with(|| {
                folder
                    .installed()
                    .into_iter()
                    .map(|a| {
                        let tracks = taken(std::slice::from_ref(&a), schemas, &Picks::default());
                        (a, tracks)
                    })
                    .collect()
            });
            let has = installed
                .iter()
                .find_map(|(a, tracks)| tracks.iter().find(|t| t.0 == slot.id).map(|t| (a, t.1.clone())));
            let known = known_track(slot.id);
            out.push(CareerAtRisk {
                career: career_name(&save),
                save: save.path.clone(),
                slot: slot.key.to_owned(),
                track: has
                    .as_ref()
                    .map(|h| h.1.clone())
                    .or_else(|| known.map(|(addon, name)| format!("{name} ({addon})"))),
                addon: has.map(|(a, _)| (a.id.clone(), a.name.clone())),
                back: unrun.round.and(back(&save.path, &unrun.races)),
                round: unrun.round,
                races: unrun.races,
            });
        }
    }
    out
}

/// The addon and track name that own a track id past the stock tracks, from the table of ids the lanes keep.
fn known_track(id: u32) -> Option<(&'static str, &'static str)> {
    TRACK_IDS.iter().find(|t| t.0 == id).map(|t| (t.1, t.2))
}

/// The ids of the tracks Swofty's addons take: id, addon, track.
const TRACK_IDS: [(u32, &str, &str); 16] = [
    (29, "swofty.f1m-bahrain-short", "Bahrain Short"),
    (30, "swofty.f1m-bahrain-shorter", "Bahrain Shorter"),
    (31, "mod.f1m-autopolis", "Autopolis"),
    (32, "mod.f1m-sokol", "Sokol"),
    (33, "swofty.f1m-delhi", "Buddh"),
    (34, "swofty.f1m-hanoi", "Hanoi"),
    (35, "swofty.f1m-hockenheim", "Hockenheim"),
    (36, "pajko.f1m-jerez", "Jerez"),
    (37, "swofty.f1m-korea", "Yeongam"),
    (38, "swofty.f1m-nurburgring", "Nürburgring"),
    (39, "swofty.f1m-sepang", "Sepang"),
    (40, "swofty.f1m-fuji-speedway", "Fuji Speedway"),
    (41, "matasr34.f1m-adelaide", "Adelaide"),
    (42, "swofty.f1m-anderstorp", "Anderstorp"),
    (43, "twilight.f1m-bahrain-reverse", "Bahrain Reverse"),
    (44, "twilight.f1m-saudi-reverse", "Saudi Arabia Reverse"),
];

/// The stock track [`put_back`] would put on the first of `races` in the save `save`, by name.
fn back(save: &Path, races: &[i64]) -> Option<String> {
    let db = Db::open(&saves::read(save).ok()?.db).ok()?;
    swap::back(&db, *races.first()?).ok().flatten().map(|b| b.1)
}

/// Puts a stock track back on the races `races` of the career save `save` that haven't started this season
/// ([`Career::put_back`]) and saves it, keeping the save it replaces in the data folder `root`'s backups. Refuses
/// while the game runs, which would write over it.
pub fn put_back(root: &Path, save: &Path, races: &[i64]) -> Result<()> {
    if saves::game_running() {
        return Err(Error::Other(
            "F1 Manager 2024 is running: close it to change a career".into(),
        ));
    }
    let mut career = Career::open(save)?;
    career.put_back(races)?;
    career.save(root)?;
    READ.lock().unwrap_or_else(PoisonError::into_inner).remove(save);
    Ok(())
}

/// A slot's name in words: `paul_ricard` is "Paul Ricard".
pub fn slot_words(key: &str) -> String {
    key.split('_')
        .map(|w| {
            let mut c = w.chars();
            c.next()
                .map(|f| f.to_uppercase().chain(c).collect())
                .unwrap_or_default()
        })
        .collect::<Vec<String>>()
        .join(" ")
}

/// A line for the log about the career `a`.
pub fn line(a: &CareerAtRisk) -> String {
    let own = a.slot.strip_prefix("new_");
    let place = match own {
        Some(id) => format!("track id {id}"),
        None => format!("the {} slot", slot_words(&a.slot)),
    };
    let track = a.track.clone().unwrap_or_else(|| format!("{place}'s track"));
    let when = match a.round {
        Some(n) => format!("in round {n}"),
        None => "next season".to_owned(),
    };
    let fix = match &a.addon {
        Some((_, name)) => format!("turn {name} on to play it"),
        None => match own {
            Some(_) => "install the addon with that track and turn it on to play it".to_owned(),
            None => "no installed addon has that track".to_owned(),
        },
    };
    format!(
        "career {} races {track} {when}, at {place} no track addon on takes, so that weekend can't load; {fix}",
        a.career
    )
}

/// The track of the installed addon `addon` in the data folder `root`, on or off: its first `track` record as the
/// build reads it.
pub fn installed_track(root: &Path, addon: &str) -> Result<Track> {
    let folder = Folder::new(root);
    let found = folder
        .installed()
        .into_iter()
        .find(|a| a.id == addon)
        .ok_or_else(|| Error::Other(format!("{addon} is not installed")))?;
    let resolved = records::resolve(
        std::slice::from_ref(&found),
        &Std::find().schemas,
        &Picks::default(),
    );
    let record = resolved.of("track").first().ok_or_else(|| {
        let why: Vec<&str> = resolved.dropped.iter().map(|d| d.text.as_str()).collect();
        Error::Other(match why.is_empty() {
            true => format!("{addon} has no track"),
            false => format!("{addon} has no track that reads: {}", why.join("; ")),
        })
    })?;
    serde_json::from_value(record.data.clone())
        .map_err(|e| Error::Other(format!("{addon}'s track doesn't read: {e}")))
}

/// Readies `career` for races in `track`'s slot ([`super::prepare_save`]) through a copy of its database in the data
/// folder `root`'s build folder, in one transaction; nothing changes when it fails. [`Career::save`] writes it.
pub fn prepare_career(root: &Path, career: &mut Career, track: &Track) -> Result<()> {
    let work = build::build_dir(root);
    std::fs::create_dir_all(&work).map_err(|e| Error::Other(format!("{}: {e}", work.display())))?;
    let db = work.join("prepare-track.db");
    career.export(&db)?;
    let sql = |e: rusqlite::Error| Error::Other(format!("{}: {e}", db.display()));
    let prepared = Connection::open(&db).map_err(sql).and_then(|conn| {
        let tx = conn.unchecked_transaction().map_err(sql)?;
        super::prepare_save(&tx, track)?;
        tx.commit().map_err(sql)
    });
    let done = prepared.and_then(|()| career.import(&db));
    std::fs::remove_file(&db).ok();
    done
}
