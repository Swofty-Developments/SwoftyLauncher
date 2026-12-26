//! The addon folders a room's versions replaced. Each is moved, or from another disk copied, to
//! `<data>/set-aside/replaced-addons/<game>/<id>-<version>-<time>/`, where no addon is read from, and noted in
//! [`INDEX`] there. The newest one of each addon stays for [`KEEP_DAYS`] days. Only what [`INDEX`] notes is ever deleted.

use std::collections::BTreeMap;
use std::path::{Component, Path, PathBuf};

use serde::{Deserialize, Serialize};

use super::swap::{SwapLock, swap_lock_for};
use crate::{Error, Result, io_err, read_json, waiting_out_locks, write_json_shared};

pub const KEEP_DAYS: i64 = 14;
const INDEX: &str = "replaced.json";

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
struct Replaced {
    id: String,
    folder: String,
    /// When it was replaced, in seconds since the Unix epoch.
    at: i64,
}

/// Where the replaced addons of `game` are in the data folder `data`.
pub fn dir(data: &Path, game: &str) -> PathBuf {
    crate::game_folder::recovery::set_aside_dir(data)
        .join("replaced-addons")
        .join(game)
}

fn noted(dir: &Path) -> Vec<Replaced> {
    read_json(&dir.join(INDEX)).unwrap_or_default()
}

fn locked(dir: &Path) -> Result<Option<SwapLock>> {
    swap_lock_for(&dir.join(INDEX), "the replaced addons")
}

/// Whether `folder` is the name of a folder right in the replaced addons' one.
fn plain(folder: &str) -> bool {
    let mut parts = Path::new(folder).components();
    matches!((parts.next(), parts.next()), (Some(Component::Normal(_)), None))
}

/// Replaces the addon `id` with `swap`, which moves its old folder to the path it is given, and gives that path. The
/// addon's older replaced copies go once that is done.
pub(crate) fn keep(
    data: &Path,
    game: &str,
    id: &str,
    version: &str,
    now: i64,
    swap: impl FnOnce(&Path) -> Result<()>,
) -> Result<PathBuf> {
    let dir = dir(data, game);
    std::fs::create_dir_all(&dir).map_err(io_err(&dir))?;
    let _held = locked(&dir)?;
    let base = format!("{id}-{version}-{now}");
    let folder = (1..)
        .map(|n| match n {
            1 => base.clone(),
            n => format!("{base}-{n}"),
        })
        .find(|f| !dir.join(f).exists())
        .expect("a free name");
    let mut all = noted(&dir);
    all.push(Replaced {
        id: id.to_owned(),
        folder: folder.clone(),
        at: now,
    });
    write_json_shared(&dir.join(INDEX), &all)?;
    let to = dir.join(&folder);
    swap(&to)?;
    clean_held(&dir, |r| (r.id == id && r.folder != folder) || old(r, now));
    Ok(to)
}

/// Copies the folder `from` to `to`, and checks that every file is there whole.
pub(crate) fn copy_whole(from: &Path, to: &Path) -> Result<()> {
    super::addon_install::copy_dir(from, to)?;
    let (mut here, mut there) = (BTreeMap::new(), BTreeMap::new());
    contents(from, Path::new(""), &mut here)?;
    contents(to, Path::new(""), &mut there)?;
    match here == there {
        true => Ok(()),
        false => Err(Error::Other(format!(
            "the copy of {} in {} is not complete",
            from.display(),
            to.display()
        ))),
    }
}

/// The folders in `dir`, and its files with their sizes, by their paths under it.
fn contents(dir: &Path, under: &Path, out: &mut BTreeMap<PathBuf, Option<u64>>) -> Result<()> {
    for entry in std::fs::read_dir(dir).map_err(io_err(dir))? {
        let entry = entry.map_err(io_err(dir))?;
        let (path, rel) = (entry.path(), under.join(entry.file_name()));
        let meta = std::fs::metadata(&path).map_err(io_err(&path))?;
        if meta.is_dir() {
            contents(&path, &rel, out)?;
        }
        out.insert(rel, meta.is_file().then_some(meta.len()));
    }
    Ok(())
}

fn old(r: &Replaced, now: i64) -> bool {
    now - r.at > KEEP_DAYS * 24 * 3600
}

/// Deletes the noted copies that `goes` says, and forgets those that aren't there.
fn clean_held(dir: &Path, goes: impl Fn(&Replaced) -> bool) {
    let all = noted(dir);
    let mut left = all.clone();
    left.retain(|r| {
        let at = dir.join(&r.folder);
        if !plain(&r.folder) || at.symlink_metadata().is_err() {
            return false;
        }
        !goes(r) || std::fs::remove_dir_all(&at).is_err()
    });
    if left != all {
        write_json_shared(&dir.join(INDEX), &left).ok();
    }
}

/// Puts back an addon whose replacement stopped between the two renames, which left it only here and the room's
/// version as `staged` names it in `addons`, then deletes the copies older than [`KEEP_DAYS`] days. Gives a line for
/// each addon put back.
pub(crate) fn settle(
    data: &Path,
    game: &str,
    addons: &Path,
    now: i64,
    staged: impl Fn(&str) -> String,
) -> Vec<String> {
    let dir = dir(data, game);
    if !dir.join(INDEX).is_file() {
        return Vec::new();
    }
    let Ok(_held) = locked(&dir) else {
        return Vec::new();
    };
    let mut notes = Vec::new();
    for r in noted(&dir).iter().rev().filter(|r| plain(&r.folder)) {
        let (from, to) = (dir.join(&r.folder), addons.join(&r.id));
        if from.is_dir() && !to.exists() && addons.join(staged(&r.id)).is_dir() {
            match waiting_out_locks(|| std::fs::rename(&from, &to)) {
                Ok(()) => notes.push(format!("put {} back after an interrupted update", to.display())),
                // A copy: the folder itself is still beside the addon, for the store to put back.
                Err(e) if e.kind() == std::io::ErrorKind::CrossesDevices => {}
                Err(e) => notes.push(format!(
                    "could not put {} back after an interrupted update: {e}",
                    to.display()
                )),
            }
        }
    }
    clean_held(&dir, |r| old(r, now));
    notes
}

#[cfg(test)]
mod tests {
    use super::*;

    const DAY: i64 = 24 * 3600;

    fn data(name: &str) -> PathBuf {
        let root = std::env::temp_dir().join(format!("swofty-replaced-{name}-{}", std::process::id()));
        std::fs::remove_dir_all(&root).ok();
        std::fs::create_dir_all(root.join("addons")).unwrap();
        root
    }

    fn addon(data: &Path, id: &str, text: &str) -> PathBuf {
        let dir = data.join("addons").join(id);
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(dir.join("a.txt"), text).unwrap();
        dir
    }

    fn replace(data: &Path, id: &str, text: &str, now: i64) -> PathBuf {
        let from = addon(data, id, text);
        keep(data, "g", id, "1.0.0", now, |to| {
            std::fs::rename(&from, to).map_err(io_err(to))
        })
        .unwrap()
    }

    fn settled(data: &Path, now: i64) -> Vec<String> {
        settle(data, "g", &data.join("addons"), now, |id| format!(".new-{id}"))
    }

    fn text(dir: &Path) -> String {
        std::fs::read_to_string(dir.join("a.txt")).unwrap()
    }

    #[test]
    fn the_newest_copy_of_each_addon_stays_for_two_weeks() {
        let data = data("newest");
        let first = replace(&data, "a.one", "first", 0);
        let other = replace(&data, "a.two", "other", 0);
        let second = replace(&data, "a.one", "second", 5 * DAY);
        assert!(!first.exists());
        assert_eq!((text(&second), text(&other)), ("second".into(), "other".into()));
        settled(&data, 14 * DAY);
        assert!(second.exists() && other.exists());
        settled(&data, 14 * DAY + 1);
        assert!(second.exists() && !other.exists());
        settled(&data, 19 * DAY + 1);
        assert!(!second.exists());
        std::fs::remove_dir_all(&data).ok();
    }

    #[test]
    fn only_what_the_launcher_put_there_is_deleted() {
        let data = data("foreign");
        let kept = replace(&data, "a.one", "kept", 0);
        let dir = dir(&data, "g");
        let own = dir.join("a.one-0.9.0-0");
        std::fs::create_dir_all(&own).unwrap();
        let outside = addon(&data, "a.two", "installed");
        let mut all = noted(&dir);
        for folder in ["../../../addons/a.two", "..", ""] {
            all.push(Replaced {
                id: "a.two".into(),
                folder: folder.into(),
                at: 0,
            });
        }
        write_json_shared(&dir.join(INDEX), &all).unwrap();
        settled(&data, 100 * DAY);
        assert!(!kept.exists());
        assert!(own.exists() && outside.exists() && dir.exists());
        std::fs::remove_dir_all(&data).ok();
    }

    #[test]
    fn a_replacement_that_fails_or_stops_part_way_loses_nothing() {
        let data = data("stopped");
        let dest = addon(&data, "a.one", "mine");
        let failed = keep(&data, "g", "a.one", "1.0.0", 0, |_| {
            Err(crate::Error::Other("in use".into()))
        });
        assert!(failed.is_err());
        assert_eq!(text(&dest), "mine");

        let kept = replace(&data, "a.one", "mine", 1);
        assert!(settled(&data, 2).is_empty(), "removed since, not cut short");
        assert!(kept.exists() && !dest.exists());
        std::fs::create_dir_all(data.join("addons/.new-a.one")).unwrap();
        assert_eq!(settled(&data, 2).len(), 1);
        assert_eq!(text(&dest), "mine");
        std::fs::remove_dir_all(&data).ok();
    }
}
