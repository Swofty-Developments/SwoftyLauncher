//! A data folder whose link points at a folder that isn't there: its drive is unplugged, or the folder was deleted.
//! Nothing is done about it without the player: an unplugged drive is normal.

use std::path::{Path, PathBuf};

use super::{journal_pending, link, trail};
use crate::data::paths;

#[derive(Debug, Clone, PartialEq, Eq, thiserror::Error)]
pub enum Refused {
    #[error("{} is not a link to a folder that is missing.", .0.display())]
    NotDead(PathBuf),
    #[error("A move of your addons and saves is not finished.")]
    MoveUnfinished,
    #[error("{0}")]
    Io(String),
}

/// Where the link at `root` points, when `root` is a link to a folder that isn't there.
pub fn find(root: &Path) -> Option<PathBuf> {
    paths::dangling_link(root)?;
    link::target(root)
}

/// Replaces the dead link at `root` with an empty folder. Only the link is removed, and only while it still is a link
/// to a folder that isn't there.
pub fn start_fresh(root: &Path) -> Result<(), Refused> {
    if journal_pending(root) {
        return Err(Refused::MoveUnfinished);
    }
    if find(root).is_none() {
        return Err(Refused::NotDead(root.to_path_buf()));
    }
    link::remove(root)
        .and_then(|()| std::fs::create_dir(root))
        .map_err(|e| Refused::Io(format!("{}: {e}", root.display())))
}

/// A log line about the data folder's link.
pub fn line(what: &str, about: impl std::fmt::Display) -> String {
    format!("data folder: {what}: {about}")
}

/// Records a line beside the data folder, where it can be written while the folder can't and Send Logs reads it.
pub fn note(root: &Path, text: &str) {
    trail::note(root, text);
}

#[cfg(test)]
mod tests {
    use super::super::{Location, Ops, adopt, recover};
    use super::*;

    struct Temp(PathBuf);

    impl Temp {
        fn new(name: &str) -> Self {
            let dir = std::env::temp_dir().join(format!("swofty-dead-{name}-{}", std::process::id()));
            std::fs::remove_dir_all(&dir).ok();
            std::fs::create_dir_all(&dir).unwrap();
            Self(dir)
        }
    }

    impl Drop for Temp {
        fn drop(&mut self) {
            std::fs::remove_dir_all(&self.0).ok();
        }
    }

    /// A data folder's link, and the folder it pointed at, which is gone.
    fn dead(dir: &Path) -> (PathBuf, PathBuf) {
        let (root, target) = (dir.join("Swofty"), dir.join("moved"));
        std::fs::create_dir(&target).unwrap();
        link::create(&target, &root).unwrap();
        std::fs::remove_dir(&target).unwrap();
        (root, target)
    }

    #[test]
    fn a_dead_link_is_found_until_its_folder_is_back() {
        let tmp = Temp::new("found");
        let (root, target) = dead(&tmp.0);
        assert_eq!(find(&root), Some(target.clone()));
        assert_eq!(find(&tmp.0.join("absent")), None);
        std::fs::create_dir(&target).unwrap();
        assert_eq!(find(&root), None);
    }

    #[test]
    fn starting_fresh_removes_only_the_link() {
        let tmp = Temp::new("fresh");
        let (root, target) = dead(&tmp.0);
        std::fs::write(tmp.0.join("beside"), b"kept").unwrap();
        start_fresh(&root).unwrap();
        assert_eq!(link::target(&root), None);
        assert!(root.is_dir() && std::fs::read_dir(&root).unwrap().next().is_none());
        assert!(!target.exists());
        assert_eq!(std::fs::read(tmp.0.join("beside")).unwrap(), b"kept");
    }

    #[test]
    fn a_live_link_and_a_real_folder_are_refused() {
        let tmp = Temp::new("refused");
        let (root, target) = dead(&tmp.0);
        std::fs::create_dir(&target).unwrap();
        std::fs::write(target.join("save"), b"kept").unwrap();
        assert_eq!(start_fresh(&root), Err(Refused::NotDead(root.clone())));
        assert_eq!(link::target(&root), Some(target.clone()));
        assert_eq!(std::fs::read(target.join("save")).unwrap(), b"kept");
        assert_eq!(start_fresh(&target), Err(Refused::NotDead(target.clone())));
        assert!(target.join("save").is_file());
        let empty = tmp.0.join("empty");
        std::fs::create_dir(&empty).unwrap();
        assert_eq!(start_fresh(&empty), Err(Refused::NotDead(empty.clone())));
        assert!(empty.is_dir());
    }

    #[test]
    fn a_folder_found_elsewhere_replaces_the_dead_link() {
        let tmp = Temp::new("adopt");
        let (root, _) = dead(&tmp.0);
        let found = tmp.0.join("restored");
        std::fs::create_dir_all(found.join("addons/mine")).unwrap();
        std::fs::write(
            found.join("addons/mine/swofty.json"),
            br#"{"id":"a.mine","name":"Mine"}"#,
        )
        .unwrap();
        std::fs::write(found.join("config.json"), b"{}").unwrap();
        let location = Location {
            default: root.clone(),
            env: None,
            install: None,
            games: Vec::new(),
        };
        adopt(&location, &found, &[], &[]).unwrap();
        recover(&root, &Ops::system()).unwrap().unwrap();
        assert_eq!(link::target(&root), Some(found));
        assert_eq!(find(&root), None);
    }
}
