//! The loader's other way in, for a copy where Windows keeps the staged `version.dll` out: Swofty Std native's
//! stand-in takes the name of the game's `KeplerAPI.dll` and forwards every call to the game's own, kept beside it as
//! `KeplerAPI_real.dll` (`native/f1m/loader/keplerapi.c`). It is used only after a session on this computer has shown
//! `version.dll` kept out, only over a `KeplerAPI.dll` of [`KNOWN`], and `version.dll` is not staged beside it.
//!
//! The game's file is copied and verified before anything takes its name, every change is one rename over a verified
//! file, and what is in the two names alone says where an interrupted change stopped, so no record is needed to put
//! the original back.

use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};

use super::addons::Store;
use super::applied::{PART, Wanted};
use super::native::{self, LOADER, LOADER_MARK};
use super::play::{SESSION_FILE, Session};
use crate::game_folder::baseline::{sha256_bytes, sha256_opt};
use crate::{Error, Result, io_err};

/// The game's DLL whose name the stand-in takes.
pub const GAME_DLL: &str = "KeplerAPI.dll";
/// Where the game's own DLL is while the stand-in has its name.
pub const REAL_DLL: &str = "KeplerAPI_real.dll";
/// The stand-in in the launcher's native files, beside `version.dll`.
pub const CARRIER: &str = "carrier/KeplerAPI.dll";
/// The SHA-256 of every `KeplerAPI.dll` whose exports the stand-in forwards (Steam 1.11.0).
pub const KNOWN: &[&str] = &[
    "80ab0fc81c601f7235831890cb57279fcb70ddf4fc18bbf0019f653c7b7bf4cc",
    #[cfg(test)]
    "c27bf17b516347c2d292a627a7e532a41fdb5d82b5760b8110f76c1c5b21e2a7",
];
const RECORD_FILE: &str = "stand_in.json";

#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize)]
struct Record {
    game_dir: PathBuf,
    kept_out: bool,
    /// The SHA-256 of the stand-in that has the game's name.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    placed: Option<String>,
    /// The stand-in that was removed from the game folder after it was placed, as an antivirus does; it isn't placed
    /// again.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    refused: Option<String>,
}

#[derive(Debug, PartialEq, Eq)]
enum Dll {
    Missing,
    StandIn(String),
    Known(String),
    Other(String),
}

fn look(path: &Path, known: &[&str]) -> Result<Dll> {
    let bytes = match std::fs::read(path) {
        Ok(bytes) => bytes,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => return Ok(Dll::Missing),
        Err(e) => return Err(io_err(path)(e)),
    };
    let sha = sha256_bytes(&bytes);
    Ok(if bytes.windows(LOADER_MARK.len()).any(|w| w == LOADER_MARK) {
        Dll::StandIn(sha)
    } else if known.contains(&sha.as_str()) {
        Dll::Known(sha)
    } else {
        Dll::Other(sha)
    })
}

fn names(game_dir: &Path) -> (PathBuf, PathBuf) {
    let win64 = native::win64_dir(game_dir);
    (win64.join(GAME_DLL), win64.join(REAL_DLL))
}

fn part_of(path: &Path) -> PathBuf {
    let mut name = path.file_name().unwrap_or_default().to_os_string();
    name.push(PART);
    path.with_file_name(name)
}

fn clear_parts(game_dir: &Path) {
    let (game, real) = names(game_dir);
    for path in [game, real] {
        std::fs::remove_file(part_of(&path)).ok();
    }
}

fn write_part(src: &Path, part: &Path, sha: &str) -> Result<()> {
    std::fs::copy(src, part).map_err(io_err(part))?;
    std::fs::OpenOptions::new()
        .write(true)
        .open(part)
        .and_then(|f| f.sync_all())
        .map_err(io_err(part))?;
    if sha256_opt(part)?.as_deref() != Some(sha) {
        return Err(Error::Other(format!(
            "the copy of {} doesn't hold its bytes",
            src.display()
        )));
    }
    Ok(())
}

/// Copies `src` over `dst` through a temporary file that holds `sha` before it takes the name.
fn copy_checked(src: &Path, dst: &Path, sha: &str) -> Result<()> {
    let part = part_of(dst);
    let done = write_part(src, &part, sha).and_then(|()| std::fs::rename(&part, dst).map_err(io_err(dst)));
    if done.is_err() {
        std::fs::remove_file(&part).ok();
    }
    done
}

/// Whether the stand-in has the game's name in the copy in `game_dir`, with the game's own DLL beside it.
pub fn in_place(game_dir: &Path) -> bool {
    in_place_with(game_dir, KNOWN)
}

fn in_place_with(game_dir: &Path, known: &[&str]) -> bool {
    let (game, real) = names(game_dir);
    matches!(look(&game, known), Ok(Dll::StandIn(_))) && matches!(look(&real, known), Ok(Dll::Known(_)))
}

/// Puts the game's own DLL back under its name in the copy in `game_dir`, and takes out a copy of it that has become
/// a second one. Changes nothing while the game runs. Gives a line for what it did or could not do.
pub fn restore(game_dir: &Path, running: bool) -> Vec<String> {
    restore_with(game_dir, running, KNOWN)
}

fn restore_with(game_dir: &Path, running: bool, known: &[&str]) -> Vec<String> {
    let (game, real) = names(game_dir);
    let (at_game, at_real) = match (look(&game, known), look(&real, known)) {
        (Ok(g), Ok(r)) => (g, r),
        (Err(e), _) | (_, Err(e)) => return vec![format!("native: left {GAME_DLL} as it is: {e}")],
    };
    let changes = matches!(
        (&at_game, &at_real),
        (Dll::StandIn(_) | Dll::Missing | Dll::Known(_), Dll::Known(_))
    );
    if running {
        return match at_game {
            Dll::StandIn(_) => vec![format!(
                "native: left the stand-in at {}: the game is running",
                game.display()
            )],
            _ => Vec::new(),
        };
    }
    clear_parts(game_dir);
    if !changes {
        return match at_game {
            Dll::StandIn(_) => vec![format!(
                "warning: native: {} is the launcher's stand-in and the game's own {REAL_DLL} beside it is missing or \
                 changed; verify the game's files in Steam or Epic",
                game.display()
            )],
            _ => Vec::new(),
        };
    }
    let done = match at_game {
        Dll::Known(_) => std::fs::remove_file(&real).map(|()| {
            format!(
                "native: took {} out, the game has its own {GAME_DLL}",
                real.display()
            )
        }),
        _ => std::fs::rename(&real, &game)
            .map(|()| format!("native: put the game's own {GAME_DLL} back at {}", game.display())),
    };
    vec![done.unwrap_or_else(|e| format!("warning: native: left {} as it is: {e}", game.display()))]
}

/// Gives the game's name to the stand-in `carrier` in the copy in `game_dir`, when the game's DLL is one of `known`.
/// Whether the stand-in is in place after it, and a line for what it did or could not do.
fn place(game_dir: &Path, carrier: &Path, running: bool, known: &[&str], lines: &mut Vec<String>) -> bool {
    try_place(game_dir, carrier, running, known, lines).unwrap_or_else(|e| {
        lines.push(format!(
            "warning: native: the stand-in was not placed, nothing changed: {e}"
        ));
        false
    })
}

fn try_place(
    game_dir: &Path,
    carrier: &Path,
    running: bool,
    known: &[&str],
    lines: &mut Vec<String>,
) -> Result<bool> {
    let (game, real) = names(game_dir);
    let Dll::StandIn(ours) = look(carrier, known)? else {
        return Ok(false);
    };
    let at_real = look(&real, known)?;
    if !running {
        clear_parts(game_dir);
    }
    match look(&game, known)? {
        Dll::StandIn(sha) if matches!(at_real, Dll::Known(_)) => {
            if sha != ours && !running {
                copy_checked(carrier, &game, &ours)?;
            }
            Ok(true)
        }
        Dll::Known(sha) if !running => {
            let made = match &at_real {
                Dll::Known(held) if *held == sha => false,
                Dll::Missing | Dll::Known(_) => {
                    copy_checked(&game, &real, &sha)?;
                    at_real == Dll::Missing
                }
                Dll::StandIn(_) | Dll::Other(_) => {
                    lines.push(format!(
                            "warning: native: {} isn't a file the launcher knows, so it is left and the stand-in is \
                             not placed",
                            real.display()
                        ));
                    return Ok(false);
                }
            };
            if let Err(e) = copy_checked(carrier, &game, &ours) {
                if made {
                    std::fs::remove_file(&real).ok();
                }
                return Err(e);
            }
            lines.push(format!(
                "native: placed the stand-in at {}, with the game's own as {REAL_DLL}",
                game.display()
            ));
            Ok(true)
        }
        Dll::Other(sha) => {
            lines.push(format!(
                    "native: the game's {GAME_DLL} ({}) is not one the launcher knows; the stand-in is not placed",
                    &sha[..12]
                ));
            Ok(false)
        }
        _ => {
            lines.extend(restore_with(game_dir, running, known));
            Ok(false)
        }
    }
}

fn read(store: &Store) -> Record {
    crate::read_json(&store.dir.join(RECORD_FILE)).unwrap_or_default()
}

fn write(store: &Store, record: &Record, lines: &mut Vec<String>) {
    let path = store.dir.join(RECORD_FILE);
    let done = std::fs::create_dir_all(&store.dir)
        .map_err(io_err(&store.dir))
        .and_then(|()| crate::write_json(&path, record));
    if let Err(e) = done {
        lines.push(format!(
            "warning: native: could not write {}: {e}",
            path.display()
        ));
    }
}

/// Whether the session in `session` ran with `version.dll` staged in the game's own folder while Windows loaded only
/// its own, so the loader never started.
fn kept_out_in(session: &Path) -> bool {
    let Ok(modules) = std::fs::read_to_string(session.join(super::modules::FILE)) else {
        return false;
    };
    let staged = modules
        .lines()
        .any(|l| l.starts_with("staged version.dll: ") && !l.starts_with("staged version.dll: 0 bytes"));
    staged
        && !modules.contains("is NOT in the folder where version.dll was staged")
        && !session.join("native.log").is_file()
        && native::kept_out(&modules)
}

fn newest_session(store: &Store, game_dir: &Path) -> Option<PathBuf> {
    let mut dirs: Vec<PathBuf> = std::fs::read_dir(store.sessions_dir())
        .ok()?
        .flatten()
        .map(|e| e.path())
        .collect();
    dirs.sort();
    dirs.into_iter().rev().find(|d| {
        d.join(super::modules::FILE).is_file()
            && crate::read_json::<Session>(&d.join(SESSION_FILE)).is_ok_and(|s| s.game_dir == game_dir)
    })
}

/// Settles which loader the files `wanted` for the copy in `game_dir` use. With the stand-in in place `version.dll` is
/// left out of `wanted`; otherwise the game has its own DLL back and `wanted` is unchanged.
pub fn select(store: &Store, game_dir: &Path, wanted: &mut Vec<Wanted>, running: bool) -> Vec<String> {
    select_with(store, game_dir, wanted, running, cfg!(windows), KNOWN)
}

fn select_with(
    store: &Store,
    game_dir: &Path,
    wanted: &mut Vec<Wanted>,
    running: bool,
    windows: bool,
    known: &[&str],
) -> Vec<String> {
    let mut lines = Vec::new();
    let before = read(store);
    let mut record = before.clone();
    if record.game_dir != game_dir {
        if record.placed.is_some() {
            lines.extend(restore_with(&record.game_dir, running, known));
        }
        record = Record {
            game_dir: game_dir.to_path_buf(),
            ..Record::default()
        };
    }
    if windows && !record.kept_out && newest_session(store, game_dir).is_some_and(|s| kept_out_in(&s)) {
        record.kept_out = true;
    }
    let version = native::win64_name(LOADER);
    let carrier = wanted
        .iter()
        .find(|w| w.name == version)
        .and_then(|w| w.src.parent())
        .map(|d| d.join(CARRIER))
        .filter(|c| c.is_file());
    let sha = carrier.as_deref().and_then(|c| sha256_opt(c).ok().flatten());
    refuse_if_gone(&mut record, known, &mut lines);
    let used = carrier
        .filter(|_| record.kept_out && record.refused != sha)
        .is_some_and(|c| place(game_dir, &c, running, known, &mut lines));
    if used {
        wanted.retain(|w| w.name != version);
        lines.push(format!(
            "native: this start loads through the {GAME_DLL} stand-in, without {LOADER}"
        ));
    } else {
        lines.extend(restore_with(game_dir, running, known));
    }
    record.placed = if used {
        sha
    } else {
        record.placed.filter(|_| in_place_with(game_dir, known))
    };
    if record != before && (record.kept_out || before != Record::default()) {
        write(store, &record, &mut lines);
    }
    lines
}

/// Marks the placed stand-in refused when it is gone from the game's name, which only something else does: every
/// restore of the launcher's puts the game's own file there in one rename.
fn refuse_if_gone(record: &mut Record, known: &[&str], lines: &mut Vec<String>) {
    if record.placed.is_some() && matches!(look(&names(&record.game_dir).0, known), Ok(Dll::Missing)) {
        lines.push(format!(
            "warning: native: the stand-in was removed from {}, as an antivirus does; it isn't placed again",
            native::win64_dir(&record.game_dir).display()
        ));
        record.refused = record.placed.take();
    }
}

/// Puts the game's DLL back in the copy the stand-in was placed in, as Vanilla and a restore do.
pub fn take_out(store: &Store, running: bool) -> Vec<String> {
    let mut record = read(store);
    if record.game_dir.as_os_str().is_empty() {
        return Vec::new();
    }
    let lines = restore(&record.game_dir, running);
    if record.placed.is_some() && !in_place(&record.game_dir) {
        record.placed = None;
        let mut failed = Vec::new();
        write(store, &record, &mut failed);
        return lines.into_iter().chain(failed).collect();
    }
    lines
}

/// Finishes or undoes a change that was cut short in the copy in `game_dir`: half-written files go, and a game left
/// without its DLL gets it back.
pub fn repair(store: &Store, game_dir: &Path, running: bool) -> Vec<String> {
    repair_recorded(store, game_dir, running, KNOWN)
}

fn repair_recorded(store: &Store, game_dir: &Path, running: bool, known: &[&str]) -> Vec<String> {
    let mut lines = Vec::new();
    if running {
        return lines;
    }
    let before = read(store);
    let mut record = before.clone();
    if record.game_dir == game_dir {
        refuse_if_gone(&mut record, known, &mut lines);
    }
    lines.extend(repair_with(game_dir, running, known));
    if record != before {
        write(store, &record, &mut lines);
    }
    lines
}

fn repair_with(game_dir: &Path, running: bool, known: &[&str]) -> Vec<String> {
    if running {
        return Vec::new();
    }
    clear_parts(game_dir);
    match look(&names(game_dir).0, known) {
        Ok(Dll::Missing) => restore_with(game_dir, running, known),
        _ => Vec::new(),
    }
}

/// What to add to the notice of a session Windows kept `version.dll` out of, when the next start uses the stand-in.
pub fn next_start_note(game_dir: &Path, session: &Path) -> Option<&'static str> {
    let dist = native::find_dist()?;
    let carrier = dist.join(CARRIER);
    let refused: Option<String> = session
        .ancestors()
        .nth(2)
        .and_then(|data| crate::read_json::<Record>(&data.join(RECORD_FILE)).ok())
        .and_then(|r| r.refused);
    (cfg!(windows)
        && kept_out_in(session)
        && carrier.is_file()
        && refused != sha256_opt(&carrier).ok().flatten()
        && matches!(look(&names(game_dir).0, KNOWN), Ok(Dll::Known(_))))
    .then_some("The launcher will try another way on the next start.")
}

/// Which loader ran in a session of `ran` seconds, from the `loader.log` in the game's `Saved` folder `saved`.
pub fn ran_line(saved: &Path, ran: i64) -> String {
    let log = saved.join("Swofty").join("loader.log");
    let fresh = std::fs::metadata(&log)
        .and_then(|m| m.modified())
        .ok()
        .and_then(|t| t.elapsed().ok())
        .is_some_and(|age| age.as_secs() as i64 <= ran + 60);
    let text = if fresh {
        std::fs::read_to_string(&log).unwrap_or_default()
    } else {
        String::new()
    };
    let which = if text.contains(&format!("native loader ({GAME_DLL} proxy)")) {
        "the KeplerAPI.dll stand-in"
    } else if text.contains("native loader (") {
        "version.dll"
    } else {
        "none"
    };
    format!("native: loader that ran this session: {which}")
}

#[cfg(test)]
mod tests {
    use super::*;

    const OLD: &[u8] = b"the game's KeplerAPI";
    const NEW: &[u8] = b"the game's updated KeplerAPI";
    const OURS: &[u8] = b"MZ swofty std native loader (%s proxy) stand-in";

    struct Install {
        dir: PathBuf,
        known: Vec<String>,
    }

    impl Drop for Install {
        fn drop(&mut self) {
            std::fs::remove_dir_all(&self.dir).ok();
        }
    }

    impl Install {
        fn new(tag: &str) -> Self {
            let dir = std::env::temp_dir().join(format!("swofty-f1m-stand-in-{tag}-{}", std::process::id()));
            std::fs::remove_dir_all(&dir).ok();
            std::fs::create_dir_all(native::win64_dir(&dir)).unwrap();
            std::fs::create_dir_all(dir.join("dist/carrier")).unwrap();
            std::fs::write(dir.join("dist").join(CARRIER), OURS).unwrap();
            std::fs::write(native::win64_dir(&dir).join(GAME_DLL), OLD).unwrap();
            Install {
                dir,
                known: vec![sha256_bytes(OLD), sha256_bytes(NEW)],
            }
        }

        fn known(&self) -> Vec<&str> {
            self.known.iter().map(String::as_str).collect()
        }

        fn game(&self) -> PathBuf {
            names(&self.dir).0
        }

        fn real(&self) -> PathBuf {
            names(&self.dir).1
        }

        fn holds(&self, game: &[u8], real: Option<&[u8]>) {
            assert_eq!(std::fs::read(self.game()).unwrap(), game);
            assert_eq!(std::fs::read(self.real()).ok().as_deref(), real);
        }

        fn place(&self, running: bool) -> (bool, Vec<String>) {
            let mut lines = Vec::new();
            let carrier = self.dir.join("dist").join(CARRIER);
            let placed = place(&self.dir, &carrier, running, &self.known(), &mut lines);
            (placed, lines)
        }

        fn wanted(&self) -> Vec<Wanted> {
            vec![Wanted {
                name: native::win64_name(LOADER),
                src: self.dir.join("dist").join(LOADER),
            }]
        }

        fn select(&self, store: &Store, wanted: &mut Vec<Wanted>) -> Vec<String> {
            select_with(store, &self.dir, wanted, false, true, &self.known())
        }

        fn session(&self, store: &Store, modules: &str) {
            let session = store.sessions_dir().join("20260101-000000");
            std::fs::create_dir_all(&session).unwrap();
            let record = Session {
                launcher: String::new(),
                game_dir: self.dir.clone(),
                started: 0,
                addons: Vec::new(),
                applied: Vec::new(),
            };
            crate::write_json(&session.join(SESSION_FILE), &record).unwrap();
            std::fs::write(session.join(super::super::modules::FILE), modules).unwrap();
        }
    }

    const KEPT_OUT: &str = "version.dll: C:\\Windows\\System32\\version.dll (the system's)\n\
                            staged version.dll: 127488 bytes, sha256 25e9f05a18af; loader.log: none\n";

    #[test]
    fn the_games_file_is_kept_beside_the_stand_in_and_comes_back() {
        let c = Install::new("swap");
        assert!(c.place(false).0);
        c.holds(OURS, Some(OLD));
        assert!(in_place_with(&c.dir, &c.known()));
        assert!(c.place(false).0);
        c.holds(OURS, Some(OLD));
        restore_with(&c.dir, false, &c.known());
        c.holds(OLD, None);
    }

    #[test]
    fn vanilla_restore_and_uninstall_put_the_games_file_back() {
        let c = Install::new("undo");
        let store = Store::new(&c.dir.join("data"));
        c.session(&store, KEPT_OUT);
        c.select(&store, &mut c.wanted());
        c.holds(OURS, Some(OLD));
        crate::games::f1_manager_24::applied::restore(&store, "").unwrap();
        c.holds(OLD, None);
        c.select(&store, &mut c.wanted());
        c.holds(OURS, Some(OLD));
        crate::games::f1_manager_24::applied::sweep_in(&c.dir, None);
        assert_eq!(std::fs::read(c.game()).unwrap(), OLD);
        assert!(!c.real().exists());
    }

    #[test]
    fn a_real_copy_the_launcher_does_not_know_is_never_overwritten() {
        for other in [OURS, b"someone's own".as_slice()] {
            let c = Install::new("foreign-real");
            std::fs::write(c.real(), other).unwrap();
            let (placed, lines) = c.place(false);
            assert!(
                !placed && lines.iter().any(|l| l.contains("is left")),
                "{lines:?}"
            );
            c.holds(OLD, Some(other));
        }
    }

    #[test]
    fn a_change_cut_short_at_any_step_is_repaired() {
        let c = Install::new("cut");
        std::fs::write(part_of(&c.real()), b"half").unwrap();
        repair_with(&c.dir, false, &c.known());
        assert!(!part_of(&c.real()).exists());
        c.holds(OLD, None);
        std::fs::write(c.real(), OLD).unwrap();
        std::fs::write(part_of(&c.game()), b"half").unwrap();
        repair_with(&c.dir, false, &c.known());
        assert!(!part_of(&c.game()).exists());
        assert!(c.place(false).0);
        c.holds(OURS, Some(OLD));
        std::fs::remove_file(c.game()).unwrap();
        repair_with(&c.dir, false, &c.known());
        c.holds(OLD, None);
    }

    #[test]
    fn an_update_or_a_file_check_is_never_paired_with_an_old_copy() {
        let c = Install::new("update");
        assert!(c.place(false).0);
        std::fs::write(c.game(), NEW).unwrap();
        assert!(c.place(false).0);
        c.holds(OURS, Some(NEW));
        std::fs::write(c.game(), b"a version nobody knows").unwrap();
        let (placed, lines) = c.place(false);
        assert!(
            !placed && lines.iter().any(|l| l.contains("not one the launcher knows")),
            "{lines:?}"
        );
        restore_with(&c.dir, false, &c.known());
        c.holds(b"a version nobody knows", Some(NEW));
    }

    #[test]
    fn a_stand_in_without_the_games_copy_says_to_verify() {
        let c = Install::new("lost");
        std::fs::write(c.game(), OURS).unwrap();
        let lines = restore_with(&c.dir, false, &c.known());
        assert!(
            lines.iter().any(|l| l.contains("verify the game's files")),
            "{lines:?}"
        );
        c.holds(OURS, None);
    }

    #[test]
    fn a_running_game_or_a_file_that_cannot_be_written_changes_nothing() {
        let c = Install::new("busy");
        assert!(!c.place(true).0);
        c.holds(OLD, None);
        std::fs::create_dir_all(part_of(&c.game()).join("held")).unwrap();
        let (placed, lines) = c.place(false);
        assert!(
            !placed && lines.iter().any(|l| l.contains("nothing changed")),
            "{lines:?}"
        );
        c.holds(OLD, None);
        std::fs::remove_dir_all(part_of(&c.game())).unwrap();
        assert!(c.place(false).0);
        let lines = restore_with(&c.dir, true, &c.known());
        assert!(lines.iter().any(|l| l.contains("game is running")), "{lines:?}");
        c.holds(OURS, Some(OLD));
    }

    #[test]
    fn one_loader_is_staged_and_only_after_version_dll_was_kept_out() {
        let c = Install::new("select");
        let store = Store::new(&c.dir.join("data"));
        let mut wanted = c.wanted();
        c.select(&store, &mut wanted);
        assert_eq!(wanted, c.wanted());
        c.holds(OLD, None);
        assert!(!store.dir.join(RECORD_FILE).exists());
        c.session(&store, KEPT_OUT);
        let mut elsewhere = c.wanted();
        select_with(&store, &c.dir, &mut elsewhere, false, false, &c.known());
        assert_eq!(elsewhere, c.wanted());
        c.select(&store, &mut wanted);
        assert!(wanted.is_empty());
        c.holds(OURS, Some(OLD));
        std::fs::remove_dir_all(store.sessions_dir()).unwrap();
        let mut again = c.wanted();
        c.select(&store, &mut again);
        assert!(again.is_empty());
        c.select(&store, &mut Vec::new());
        c.holds(OLD, None);
    }

    #[test]
    fn a_stand_in_something_removed_is_not_placed_again() {
        let c = Install::new("quarantine");
        let store = Store::new(&c.dir.join("data"));
        c.session(&store, KEPT_OUT);
        c.select(&store, &mut c.wanted());
        std::fs::remove_file(c.game()).unwrap();
        repair_recorded(&store, &c.dir, false, &c.known());
        c.holds(OLD, None);
        for _ in 0..2 {
            let mut wanted = c.wanted();
            c.select(&store, &mut wanted);
            assert_eq!(wanted, c.wanted());
            c.holds(OLD, None);
        }
    }

    #[test]
    fn only_a_staged_loader_that_windows_left_out_counts() {
        let c = Install::new("observe");
        let store = Store::new(&c.dir.join("data"));
        for modules in [
            KEPT_OUT.replace("127488 bytes", "0 bytes"),
            format!("{KEPT_OUT}version.dll: D:\\g\\version.dll (the game's Win64 folder)\n"),
            format!("{KEPT_OUT}the running exe is NOT in the folder where version.dll was staged (x): y\n"),
        ] {
            c.session(&store, &modules);
            let mut wanted = c.wanted();
            c.select(&store, &mut wanted);
            assert_eq!(wanted, c.wanted(), "{modules}");
        }
    }

    #[test]
    fn the_session_line_names_the_loader_that_ran() {
        let c = Install::new("ran");
        assert!(ran_line(&c.dir, 100).ends_with(": none"));
        std::fs::create_dir_all(c.dir.join("Swofty")).unwrap();
        let log = c.dir.join("Swofty").join("loader.log");
        std::fs::write(&log, "swofty std native loader (KeplerAPI.dll proxy), pid 1").unwrap();
        assert!(ran_line(&c.dir, 100).ends_with("the KeplerAPI.dll stand-in"));
        std::fs::write(&log, "swofty std native loader (version.dll proxy), pid 1").unwrap();
        assert!(ran_line(&c.dir, 100).ends_with(": version.dll"));
    }
}
