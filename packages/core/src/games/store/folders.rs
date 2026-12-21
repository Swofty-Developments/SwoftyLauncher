//! Replacing and deleting an addon or level folder whole. The old folder is renamed aside before anything in it is
//! deleted, so on Windows, where a folder can't be renamed while a program has a file in it open (the game holding
//! an addon's assembly), the change fails before anything is lost instead of leaving half a folder. A rename that
//! meets a file still briefly in use (an antivirus reading the files just copied) is tried again first.

use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};

use crate::{Error, Result, waiting_out_locks};

/// A folder that is being deleted.
const REMOVED: &str = ".old-";

/// The folder a swap is replacing, which is the only copy until the new one has its name.
const REPLACED: &str = ".prev-";

fn aside(dir: &Path, prefix: &str) -> PathBuf {
    static NEXT: AtomicU64 = AtomicU64::new(0);
    let n = NEXT.fetch_add(1, Ordering::Relaxed);
    let name = dir
        .file_name()
        .map(|n| n.to_string_lossy().into_owned())
        .unwrap_or_default();
    dir.with_file_name(format!("{prefix}{name}-{}-{n}", std::process::id()))
}

/// The folder a [`REPLACED`] folder named `file` came from, beside it.
fn replaced_from(parent: &Path, file: &str) -> Option<PathBuf> {
    let name = file.strip_prefix(REPLACED)?.rsplitn(3, '-').nth(2)?;
    Some(parent.join(name))
}

fn in_use(what: &str, dir: &Path, e: &std::io::Error) -> Error {
    Error::Other(format!(
        "could not {what} {}: {e}; if the game or another Swofty Launcher window is open, close it and try \
         again; if neither is, your antivirus may still be checking the files, so try again in a minute",
        dir.display()
    ))
}

/// Deletes the folders an earlier change set aside in `parent` and could not delete then. A replaced folder
/// whose new copy isn't in place yet is kept.
pub fn clear_aside(parent: &Path) {
    for entry in std::fs::read_dir(parent).into_iter().flatten().flatten() {
        let file = entry.file_name().to_string_lossy().into_owned();
        if file.starts_with(REMOVED) || replaced_from(parent, &file).is_some_and(|from| from.exists()) {
            std::fs::remove_dir_all(entry.path()).ok();
        }
    }
}

/// Puts back the folders in `parent` that a swap set aside and never replaced, as when the launcher closed
/// between the two renames, then deletes what else was set aside. Gives a line for each folder put back.
pub fn recover(parent: &Path) -> Vec<String> {
    let mut notes = Vec::new();
    for entry in std::fs::read_dir(parent).into_iter().flatten().flatten() {
        let file = entry.file_name().to_string_lossy().into_owned();
        let Some(from) = replaced_from(parent, &file).filter(|from| !from.exists()) else {
            continue;
        };
        notes.push(match std::fs::rename(entry.path(), &from) {
            Ok(()) => format!("put {} back after an interrupted update", from.display()),
            Err(e) => format!(
                "could not put {} back after an interrupted update: {e}",
                from.display()
            ),
        });
    }
    clear_aside(parent);
    notes
}

/// Puts the folder `staging` at `dest`, replacing the folder there.
pub fn swap_in(staging: &Path, dest: &Path) -> Result<()> {
    let old = dest.exists().then(|| aside(dest, REPLACED));
    if let Some(old) = &old
        && let Err(e) = waiting_out_locks(|| std::fs::rename(dest, old))
    {
        return Err(in_use("replace", dest, &e));
    }
    if let Err(e) = waiting_out_locks(|| std::fs::rename(staging, dest)) {
        if let Some(old) = &old {
            waiting_out_locks(|| std::fs::rename(old, dest)).ok();
        }
        return Err(in_use("replace", dest, &e));
    }
    if let Some(old) = old {
        std::fs::remove_dir_all(&old).ok();
    }
    if let Some(parent) = dest.parent() {
        clear_aside(parent);
    }
    Ok(())
}

/// Deletes the folder `dir` whole.
pub fn remove(dir: &Path) -> Result<()> {
    let old = aside(dir, REMOVED);
    if let Err(e) = waiting_out_locks(|| std::fs::rename(dir, &old)) {
        return Err(in_use("remove", dir, &e));
    }
    std::fs::remove_dir_all(&old).ok();
    if let Some(parent) = dir.parent() {
        clear_aside(parent);
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn tmp(name: &str) -> PathBuf {
        let dir = std::env::temp_dir().join(format!("swofty-swap-{name}-{}", std::process::id()));
        std::fs::remove_dir_all(&dir).ok();
        std::fs::create_dir_all(&dir).unwrap();
        dir
    }

    fn folder(dir: &Path, file: &str) {
        std::fs::create_dir_all(dir).unwrap();
        std::fs::write(dir.join(file), b"x").unwrap();
    }

    #[test]
    fn a_swap_stopped_between_its_renames_is_put_back() {
        let parent = tmp("stopped");
        let dest = parent.join("a.season-2010");
        folder(&aside(&dest, REPLACED), "old.txt");
        folder(&parent.join(".staging-a.season-2010"), "new.txt");
        clear_aside(&parent);
        assert!(!dest.exists());
        let notes = recover(&parent);
        assert_eq!(notes.len(), 1, "{notes:?}");
        assert!(dest.join("old.txt").is_file());
        std::fs::remove_dir_all(&parent).ok();
    }

    #[test]
    fn a_finished_swap_and_a_removal_are_not_brought_back() {
        let parent = tmp("finished");
        let dest = parent.join("a.done");
        folder(&dest, "new.txt");
        folder(&aside(&dest, REPLACED), "old.txt");
        folder(&aside(&parent.join("a.gone"), REMOVED), "old.txt");
        assert!(recover(&parent).is_empty());
        let left: Vec<_> = std::fs::read_dir(&parent)
            .unwrap()
            .flatten()
            .map(|e| e.file_name().to_string_lossy().into_owned())
            .collect();
        assert_eq!(left, ["a.done"]);
        std::fs::remove_dir_all(&parent).ok();
    }
}
