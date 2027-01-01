//! A session whose save wrote a career without the race weekends it loaded with keeps the version from before it: the
//! core warns in the loader log ([`LOST`]) and the launcher pins the session's start snapshot, so retention leaves it.
//! The Career Saves page names the newest of those ([`offer`]) until the player restores a version or dismisses it.
//! Nothing here changes the save itself.

use std::io::{BufRead, BufReader};
use std::path::{Path, PathBuf};

use memchr::memmem;
use serde::{Deserialize, Serialize};

use crate::Result;
use crate::game_folder::baseline::sha256_file;
use crate::saves::stall::{Played, data_entry, data_file, played};
use crate::saves::vault::{EventKind, Location, Vault};
use crate::store::Store;

pub const PIN: &str = "race-dates-lost";
/// The newest session checked, so no session's log is read twice, and the versions the player dismissed.
pub const FILE: &str = "state/race-dates.json";
/// The sessions the launcher checks at its start, for those that ended with it closed.
pub const AT_START: usize = 3;

/// The start of the core's warning (`native/src/core/career/slot_weekends_logic.hpp`).
const LOST: &str = "[saves] race dates lost:";

#[derive(Default, Serialize, Deserialize)]
struct Checked {
    #[serde(default)]
    session: String,
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    dismissed: Vec<String>,
}

fn file(data: &Path) -> PathBuf {
    data.join(FILE)
}

fn read(data: &Path) -> Checked {
    crate::read_json(&file(data)).unwrap_or_default()
}

fn write(data: &Path, checked: &Checked) -> Result<()> {
    crate::write_json_shared(&file(data), checked)
}

/// Pin the start snapshot of each session with the warning among the `limit` newest ones not checked yet: 1 as a
/// session ends, [`AT_START`] at launcher start. Returns the lines to log.
pub fn sweep(store: &Store, limit: usize, now: i64) -> Vec<String> {
    let mut checked = read(&store.root);
    let new: Vec<Played> = played(store)
        .into_iter()
        .take_while(|p| p.name() > checked.session)
        .take(limit)
        .collect();
    let Some(newest) = new.first().map(Played::name) else {
        return Vec::new();
    };
    let mut out: Vec<String> = new.iter().filter_map(|p| keep(store, p, now)).collect();
    checked.session = newest;
    if let Err(e) = write(&store.root, &checked) {
        out.push(format!(
            "saves: could not record the sessions checked for lost race dates: {e}"
        ));
    }
    out
}

/// The version from before the newest loss of race dates in one save folder.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Offer {
    pub snapshot: String,
    pub at: i64,
}

/// `None` once the player restored a version since, has that version in the save folder, or dismissed it.
pub fn offer(data: &Path, source: &str) -> Option<Offer> {
    let vault = Vault::open(data, source).ok()?;
    let before = vault
        .list()
        .ok()?
        .into_iter()
        .find(|s| s.pinned.iter().any(|w| w == PIN))?;
    if read(data).dismissed.contains(&before.id)
        || vault
            .events()
            .iter()
            .any(|e| e.kind == EventKind::Restored && e.at > before.at)
    {
        return None;
    }
    let loc = Location::of_source(data, source)
        .or_else(|| Location::active(data).filter(|l| l.source == source))?;
    let held = sha256_file(&data_file(&loc)?).ok()?;
    let entry = data_entry(&before)?;
    let restorable = before.layout.exchanges_with(loc.layout)
        && before.files.iter().all(|f| vault.blob(&f.sha256).is_file());
    (entry.sha256 != held && restorable).then_some(Offer {
        at: before.at,
        snapshot: before.id,
    })
}

/// Stop offering `snapshot`.
pub fn dismiss(data: &Path, snapshot: &str) -> Result<()> {
    let mut checked = read(data);
    checked.dismissed.push(snapshot.to_owned());
    write(data, &checked)
}

fn keep(store: &Store, p: &Played, now: i64) -> Option<String> {
    if p.before.pinned.iter().any(|w| w == PIN) || !warned(&p.dir) {
        return None;
    }
    let vault = Vault::open(&store.root, &p.before.source).ok()?;
    Some(match vault.pin(&p.before.id, PIN, now) {
        Ok(_) => format!(
            "saves: session {} saved a career without race dates it loaded with; the career vault keeps the version from \
             before it ({})",
            p.name(),
            p.before.id
        ),
        Err(e) => format!(
            "saves: session {} saved a career without race dates it loaded with, and the version from before it could not \
             be pinned: {e}",
            p.name()
        ),
    })
}

fn warned(dir: &Path) -> bool {
    let Some(log) = ["loader.log", "game-logs/loader.log"]
        .iter()
        .find_map(|rel| std::fs::File::open(dir.join(rel)).ok())
    else {
        return false;
    };
    let lost = memmem::Finder::new(LOST);
    let mut log = BufReader::new(log);
    let mut line = Vec::new();
    while log.read_until(b'\n', &mut line).is_ok_and(|n| n > 0) {
        if lost.find(&line).is_some() {
            return true;
        }
        line.clear();
    }
    false
}

#[cfg(test)]
mod tests;
