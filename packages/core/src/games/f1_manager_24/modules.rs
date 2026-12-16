//! The modules loaded in the running F1 Manager 2024, kept in the session folder as `modules.log` for Send Logs: which
//! `version.dll` the game loaded (the copy the launcher placed in Win64, or the system's), whether the core is mapped,
//! and the modules that belong to neither the game nor Windows (overlays, injectors, antivirus hooks). Read-only and
//! local; it is how a game that never loaded the loader is told apart from one that loaded something else.

use std::path::Path;
use std::time::Duration;

use super::native::{CORE, LOADER};
use crate::games::f1_25::loader_check::{manager_evidence, process_modules};

/// How long after the game process appears its modules are listed.
pub const AFTER: Duration = Duration::from_secs(45);
pub const FILE: &str = "modules.log";
/// What [`report`] says of a `version.dll` Windows loaded from its own folder instead of the game's.
pub const SYSTEM_PROXY: &str = "(the system's)";
const MAX_OTHERS: usize = 40;

fn name(path: &str) -> &str {
    path.rsplit(['\\', '/']).next().unwrap_or(path)
}

fn under(path: &str, dir: &str) -> bool {
    let dir = dir
        .trim_end_matches(['\\', '/'])
        .to_ascii_lowercase()
        .replace('/', "\\");
    let path = path.to_ascii_lowercase().replace('/', "\\");
    !dir.is_empty() && path.starts_with(&format!("{dir}\\"))
}

/// The report for the module `paths` of a game whose exe folder is `win64`, with `windows` the system folder.
pub fn report(paths: &[String], win64: &str, windows: Option<&str>) -> String {
    let mut out = format!("{} modules loaded\n", paths.len());
    let versions: Vec<&String> = paths
        .iter()
        .filter(|p| name(p).eq_ignore_ascii_case(LOADER))
        .collect();
    if versions.is_empty() {
        out.push_str("version.dll: not loaded\n");
    }
    for v in versions {
        let from = if under(v, win64) {
            "the game's Win64 folder"
        } else if windows.is_some_and(|w| under(v, w)) {
            "the system's"
        } else {
            "somewhere else"
        };
        out.push_str(&format!("version.dll: {v} ({from})\n"));
    }
    match paths.iter().find(|p| name(p).eq_ignore_ascii_case(CORE)) {
        Some(core) => out.push_str(&format!("{CORE}: mapped, {core}\n")),
        None => out.push_str(&format!("{CORE}: not mapped\n")),
    }
    let mut others: Vec<&String> = paths
        .iter()
        .filter(|p| !under(p, win64) && !windows.is_some_and(|w| under(p, w)))
        .collect();
    others.sort_by_key(|p| p.to_ascii_lowercase());
    others.dedup_by(|a, b| a.eq_ignore_ascii_case(b));
    out.push_str(&format!(
        "{} modules from neither the game folder nor Windows\n",
        others.len()
    ));
    for p in others.iter().take(MAX_OTHERS) {
        out.push_str(&format!("  {p}\n"));
    }
    out
}

/// Writes `modules.log` into `session` once the game `pid` has run [`AFTER`], off the caller's thread.
pub fn watch(win64: &Path, session: &Path, pid: u32) {
    let win64 = win64.to_string_lossy().into_owned();
    let file = session.join(FILE);
    std::thread::spawn(move || {
        std::thread::sleep(AFTER);
        let mut text = match process_modules(pid) {
            Ok(paths) => report(&paths, &win64, std::env::var("SystemRoot").ok().as_deref()),
            Err(why) => format!("modules not listed: {why}\n"),
        };
        for line in manager_evidence(pid) {
            text.push_str(&line);
            text.push('\n');
        }
        std::fs::write(file, text).ok();
    });
}

#[cfg(test)]
mod tests {
    use super::*;

    const WIN64: &str = r"S:\steamapps\common\F1 Manager 2024\F1Manager24\Binaries\Win64";

    fn p(rest: &str) -> String {
        format!("{WIN64}\\{rest}")
    }

    #[test]
    fn the_proxy_in_win64_and_the_core_are_named() {
        let paths = vec![
            p("F1Manager24.exe"),
            p("version.dll"),
            p(r"swofty\native\swofty_std.dll"),
            r"C:\Windows\System32\kernel32.dll".to_owned(),
        ];
        let text = report(&paths, WIN64, Some(r"C:\Windows"));
        assert!(text.contains("(the game's Win64 folder)"), "{text}");
        assert!(text.contains("swofty_std.dll: mapped"), "{text}");
        assert!(text.contains("0 modules from neither"), "{text}");
    }

    #[test]
    fn a_system_proxy_and_an_overlay_are_told_apart() {
        let paths = vec![
            p("F1Manager24.exe"),
            r"C:\Windows\System32\version.dll".to_owned(),
            r"C:\Program Files\RivaTuner\RTSSHooks64.dll".to_owned(),
        ];
        let text = report(&paths, WIN64, Some(r"C:\Windows"));
        assert!(text.contains("(the system's)"), "{text}");
        assert!(text.contains("swofty_std.dll: not mapped"), "{text}");
        assert!(text.contains("1 modules from neither"), "{text}");
        assert!(text.contains("RTSSHooks64.dll"), "{text}");
    }

    #[test]
    fn no_version_dll_is_said_so() {
        let text = report(&[p("F1Manager24.exe")], WIN64, None);
        assert!(text.contains("version.dll: not loaded"), "{text}");
    }
}
