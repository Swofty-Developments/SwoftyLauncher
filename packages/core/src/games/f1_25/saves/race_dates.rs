//! A session whose save wrote a career without the race weekends it loaded with keeps the version from before it: the
//! core warns in the loader log ([`LOST`]) and the launcher pins the session's start snapshot, so retention leaves it.
//! Nothing here reads or changes the save itself.

use std::io::{BufRead, BufReader};
use std::path::Path;

use crate::saves::stall::{Played, played};
use crate::saves::vault::Vault;
use crate::store::Store;

pub const PIN: &str = "race-dates-lost";

/// The start of the core's warning (`native/src/core/career/slot_weekends_logic.hpp`).
const LOST: &str = "[saves] race dates lost:";

/// Pin the start snapshot of every recent session with the warning. Returns the lines to log.
pub fn sweep(store: &Store, now: i64) -> Vec<String> {
    played(store).iter().filter_map(|p| keep(store, p, now)).collect()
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
    ["loader.log", "game-logs/loader.log"]
        .iter()
        .filter_map(|rel| std::fs::File::open(dir.join(rel)).ok())
        .any(|f| {
            BufReader::new(f)
                .split(b'\n')
                .map_while(Result::ok)
                .any(|line| line.windows(LOST.len()).any(|w| w == LOST.as_bytes()))
        })
}

#[cfg(test)]
mod tests;
