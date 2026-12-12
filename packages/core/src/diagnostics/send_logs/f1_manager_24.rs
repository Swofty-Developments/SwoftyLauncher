//! F1 Manager 2024 in a bundle: under `f1_manager_24/`, its addons, the record of the addon files Play keeps in the
//! game folder, the newest sessions, the game's own Unreal logs and its newest crash report, and the summary's
//! F1 Manager 2024 line and section, read from them.

use std::path::{Path, PathBuf};
use std::time::SystemTime;

use serde_json::{Value, json};

use super::SESSIONS;
use super::collect::{Collector, files_under, newest_in};
use super::files::{file_name, read_ends};
use super::overcooked_2::{copy_text, started};
use super::redact::redact_json;
use crate::games::Found;
use crate::games::f1_manager_24::{self as game, addons, applied, play};
use crate::store::Store;

/// The folder of the bundle that holds what it sends for F1 Manager 2024.
pub(super) const DIR: &str = "f1_manager_24";
/// An Unreal log too big to send whole keeps this much of its start (the engine, the GPU and the paks it mounted)
/// and the rest of [`UE_LOG_CAP`] from its end.
pub(super) const UE_LOG_HEAD: u64 = 64 << 10;
pub(super) const UE_LOG_CAP: u64 = 2 << 20;
/// How many of the game's Unreal logs are sent, the newest first: the game renames the last one to
/// `F1Manager24-backup-<time>.log` when it starts, so the second is the session before.
const UE_LOGS: usize = 2;
/// A text file of the newest crash report is cut to this.
const CRASH_CAP: u64 = 256 << 10;
/// How much of the end of the newest Unreal log the summary reads.
const LOG_READ: u64 = 4 << 20;
const ERROR_LINES: usize = 40;
/// The words that mark an Unreal log line as a problem.
const ERROR_WORDS: [&str; 4] = [
    ": Error: ",
    ": Fatal error",
    "Assertion failed",
    "Unhandled Exception",
];

/// The newest `n` F1 Manager 2024 session folders of the data folder `root`, newest first.
pub fn newest_sessions(root: &Path, n: usize) -> Vec<PathBuf> {
    newest_in(&addons::Store::new(root).sessions_dir(), n)
}

/// The F1 Manager 2024 copy Play uses.
pub fn f1_manager_24_copy(store: &Store) -> Option<Found> {
    game::DEF.play_copy(&store.config())
}

/// What the data folder keeps for F1 Manager 2024, and the copy Play uses.
pub(super) struct F1Manager24 {
    store: addons::Store,
    sessions: Vec<PathBuf>,
    copy: Option<Found>,
}

impl F1Manager24 {
    pub(super) fn new(root: &Path, copy: Option<&Found>) -> Self {
        Self {
            store: addons::Store::new(root),
            sessions: newest_sessions(root, SESSIONS),
            copy: copy.cloned(),
        }
    }

    /// Whether the launcher kept anything for F1 Manager 2024: a session, or its folder in the data folder.
    pub(super) fn used(&self) -> bool {
        !self.sessions.is_empty() || self.store.dir.is_dir()
    }

    /// The copy Play uses, else the one the launcher last placed files in.
    fn game_dir(&self) -> Option<PathBuf> {
        self.copy
            .as_ref()
            .map(|c| c.dir.clone())
            .or_else(|| applied::Applied::read(&self.store).map(|a| a.game_dir))
    }

    fn saved_dir(&self) -> Option<PathBuf> {
        self.game_dir().and_then(|d| game::saved_dir(&d))
    }

    /// The game's Unreal logs, the newest first.
    fn ue_logs(&self) -> Vec<PathBuf> {
        let Some(dir) = self.saved_dir().map(|d| d.join("Logs")) else {
            return Vec::new();
        };
        let mut logs: Vec<(SystemTime, PathBuf)> = std::fs::read_dir(dir)
            .into_iter()
            .flatten()
            .flatten()
            .map(|e| e.path())
            .filter(|p| p.is_file() && p.extension().is_some_and(|x| x == "log"))
            .map(|p| (modified(&p), p))
            .collect();
        logs.sort_by(|a, b| b.cmp(a));
        logs.into_iter().take(UE_LOGS).map(|(_, p)| p).collect()
    }

    /// The game's newest crash report folder.
    fn newest_crash(&self) -> Option<PathBuf> {
        let dir = self.saved_dir()?.join("Crashes");
        std::fs::read_dir(dir)
            .into_iter()
            .flatten()
            .flatten()
            .map(|e| e.path())
            .filter(|p| p.is_dir())
            .max_by_key(|p| modified(p))
    }

    /// The header's F1 Manager 2024 line: where the copy Play uses is, and when the newest session started.
    pub(super) fn line(&self) -> String {
        let played = match self.sessions.first() {
            Some(dir) => format!("newest session {}", started(dir)),
            None => "never started from the launcher".to_owned(),
        };
        format!("{}, {played}", copy_text(self.copy.as_ref()))
    }

    /// `f1_manager_24/addons.json`: the addons installed, the ones on in load order and each one's options.
    fn addons_json(&self) -> Value {
        let (installed, unreadable) = self.store.read();
        let enabled = self.store.enabled();
        let mut out = json!({
            "enabled": enabled,
            "installed": installed
                .iter()
                .map(|a| json!({
                    "id": a.manifest.id,
                    "name": a.manifest.name,
                    "version": a.manifest.version.to_string(),
                    "author": a.manifest.author,
                    "enabled": a.enabled,
                    "kinds": a.manifest.kinds().0.iter().map(|k| k.name()).collect::<Vec<_>>(),
                    "missing": a.manifest.missing(&a.dir),
                    "options": addons::options(&self.store, a),
                }))
                .collect::<Vec<_>>(),
        });
        if !unreadable.is_empty() {
            out["unreadable"] = unreadable
                .iter()
                .map(|u| json!({ "id": u.id, "reason": u.reason }))
                .collect();
        }
        redact_json(&mut out);
        out
    }

    /// The summary's F1 Manager 2024 section, one line each.
    pub(super) fn section(&self) -> Vec<String> {
        let mut out = Vec::new();
        let at = |out: &mut Vec<String>, k: &str, v: &str| out.push(format!("  {k:16} {v}"));
        at(&mut out, "Copy Play uses", &copy_text(self.copy.as_ref()));
        match self.sessions.first() {
            Some(newest) => {
                at(
                    &mut out,
                    "Sessions",
                    &format!(
                        "{} kept, newest {}: started {}",
                        self.sessions.len(),
                        file_name(newest),
                        started(newest)
                    ),
                );
                match crate::read_json::<play::Session>(&newest.join(play::SESSION_FILE)) {
                    Ok(s) => {
                        at(&mut out, "Launcher", &format!("{} (session.json)", s.launcher));
                        at(
                            &mut out,
                            "Game folder",
                            &format!("{} (session.json)", s.game_dir.display()),
                        );
                        at(&mut out, "Addons on", &listed(&s.addons));
                    }
                    Err(e) => at(&mut out, "session.json", &format!("could not be read: {e}")),
                }
            }
            None => at(&mut out, "Sessions", "none: never started from the launcher"),
        }
        let kept = match applied::Applied::read(&self.store) {
            Some(a) if a.files.is_empty() => "none: restored, or nothing to place (applied.json)".to_owned(),
            Some(a) => {
                let names: Vec<String> = a.files.iter().map(|f| f.name.clone()).collect();
                format!(
                    "{} in {} (applied.json): {}",
                    a.files.len(),
                    kept_in(&a),
                    names.join(", ")
                )
            }
            None => "none: Play never placed anything (no applied.json)".to_owned(),
        };
        at(&mut out, "Files kept", &kept);
        if self.store.dir.join(applied::APPLYING_FILE).is_file() {
            at(
                &mut out,
                "Cut short",
                "applying.json is there: the next Play, addon change or restore finishes or undoes it",
            );
        }
        if let Some(dir) = self.game_dir() {
            let ours = applied::Applied::read(&self.store);
            at(
                &mut out,
                "Player's paks",
                &listed(&applied::players_paks(&dir, ours.as_ref())),
            );
        }
        self.store_lines(&mut out);
        let logs = self.ue_logs();
        match logs.first() {
            Some(log) => {
                at(
                    &mut out,
                    "Unreal log",
                    &format!("{} ({DIR}/logs/)", file_name(log)),
                );
                let text = read_ends(log, 0, LOG_READ)
                    .map(|d| String::from_utf8_lossy(&d).into_owned())
                    .unwrap_or_default();
                let errors: Vec<&str> = text
                    .lines()
                    .filter(|l| ERROR_WORDS.iter().any(|w| l.contains(w)))
                    .map(str::trim_end)
                    .collect();
                match errors.is_empty() {
                    true => out.push("  Unreal log errors: none".to_owned()),
                    false => {
                        out.push(format!("  Unreal log errors ({})", errors.len()));
                        let skip = errors.len().saturating_sub(ERROR_LINES);
                        if skip > 0 {
                            out.push(format!("    [{skip} earlier line(s) left out here]"));
                        }
                        out.extend(errors[skip..].iter().map(|l| format!("    {l}")));
                    }
                }
            }
            None => at(&mut out, "Unreal log", "none found"),
        }
        if let Some(crash) = self.newest_crash() {
            at(
                &mut out,
                "Newest crash",
                &format!("{} ({DIR}/crash/)", file_name(&crash)),
            );
        }
        out
    }

    /// The addons installed now.
    fn store_lines(&self, out: &mut Vec<String>) {
        let (installed, unreadable) = self.store.read();
        let on: Vec<String> = self
            .store
            .enabled()
            .iter()
            .map(|id| match installed.iter().find(|a| &a.manifest.id == id) {
                Some(a) => format!("{} {} ({})", a.manifest.name, a.manifest.version, a.manifest.id),
                None => format!("{id} (not installed)"),
            })
            .collect();
        out.push(format!(
            "  {:16} {} addon(s), {} on (enabled.json){}",
            "Installed",
            installed.len(),
            on.len(),
            match on.is_empty() {
                true => String::new(),
                false => format!(": {}", on.join(", ")),
            }
        ));
        for u in &unreadable {
            out.push(format!("  {:16} {}: {}", "Can't be used", u.id, u.reason));
        }
    }
}

impl Collector {
    /// The `f1_manager_24/` part: the addons, the record of the files kept in the game folder, every file of the
    /// newest sessions, the game's newest Unreal logs cut to their start and end, and the newest crash report's
    /// text files.
    pub(super) fn f1_manager_24(&mut self, f1m: &F1Manager24) {
        if !f1m.used() {
            return;
        }
        let addons = serde_json::to_string_pretty(&f1m.addons_json()).unwrap_or_default();
        self.push(format!("{DIR}/addons.json"), addons.into_bytes(), None);
        for name in [applied::APPLIED_FILE, applied::APPLYING_FILE] {
            let path = f1m.store.dir.join(name);
            if path.is_file() {
                self.file(format!("{DIR}/{name}"), &path, None);
            }
        }
        for dir in &f1m.sessions {
            let name = file_name(dir);
            for (rel, file) in files_under(dir, 2) {
                self.file(format!("{DIR}/sessions/{name}/{rel}"), &file, None);
            }
        }
        for log in f1m.ue_logs() {
            self.file_with_head(
                format!("{DIR}/logs/{}", file_name(&log)),
                &log,
                UE_LOG_CAP,
                UE_LOG_HEAD,
            );
        }
        if let Some(crash) = f1m.newest_crash() {
            let name = file_name(&crash);
            for (rel, file) in files_under(&crash, 1) {
                if rel.ends_with(".dmp") {
                    self.skipped
                        .push(format!("{DIR}/crash/{name}/{rel}: a minidump, left out"));
                    continue;
                }
                self.file_capped(format!("{DIR}/crash/{name}/{rel}"), &file, None, CRASH_CAP);
            }
        }
    }
}

fn modified(path: &Path) -> SystemTime {
    std::fs::metadata(path)
        .and_then(|m| m.modified())
        .unwrap_or(SystemTime::UNIX_EPOCH)
}

/// Where the files of `a` are, short: `F1Manager24/Content/Paks/~mods` or `Saved/Paks` for the places Play uses.
fn kept_in(a: &applied::Applied) -> String {
    let dir = a.files_dir();
    if dir == applied::mods_dir(&a.game_dir) {
        applied::MODS_DIR.to_owned()
    } else if game::saved_dir(&a.game_dir).is_some_and(|s| s.join(game::SAVED_PAKS) == dir) {
        "Saved/Paks".to_owned()
    } else {
        dir.display().to_string()
    }
}

fn listed(items: &[String]) -> String {
    match items.is_empty() {
        true => "none".to_owned(),
        false => format!("{}: {}", items.len(), items.join(", ")),
    }
}
