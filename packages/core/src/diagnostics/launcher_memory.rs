//! The private memory of the launcher's own processes, for a log line while the game runs. On Linux the game
//! runs under Proton and cannot see them; on Windows the game logs them itself.

#[cfg(any(target_os = "linux", test))]
use std::collections::BTreeMap;
use std::path::Path;

/// What one process is, from its arguments: an add-on's helper program by the add-on's id, which is the folder
/// under `addons` it runs from, the launcher or its command line.
#[cfg(any(target_os = "linux", test))]
fn label(args: &[&str], addons: &Path) -> Option<String> {
    let helper = args.iter().take(2).find_map(|a| {
        let inside = Path::new(a).strip_prefix(addons).ok()?;
        let mut parts = inside.components();
        let id = parts.next()?.as_os_str().to_str()?;
        parts.next().map(|_| format!("helper {id}"))
    });
    if helper.is_some() {
        return helper;
    }
    let exe = Path::new(args.first()?).file_name()?.to_str()?;
    match exe.trim_start_matches('.').trim_end_matches("-wrapped") {
        "swofty-launcher" => Some("launcher".to_owned()),
        "swofty" => Some("cli".to_owned()),
        _ => None,
    }
}

#[cfg(any(target_os = "linux", test))]
fn text(groups: &BTreeMap<String, (u64, u32)>) -> Option<String> {
    let mut all: Vec<_> = groups.iter().collect();
    all.sort_by_key(|(_, (kb, _))| std::cmp::Reverse(*kb));
    let total: u64 = all.iter().map(|(_, (kb, _))| kb).sum();
    let named: Vec<String> = all
        .iter()
        .map(|(name, (kb, count))| match count {
            1 => format!("{name} {}", kb >> 10),
            _ => format!("{name} {} in {count}", kb >> 10),
        })
        .collect();
    (!named.is_empty()).then(|| {
        format!(
            "launcher processes, MiB private: {} in all; {}",
            total >> 10,
            named.join(", ")
        )
    })
}

/// The line, or nothing where the processes can't be read.
#[cfg(target_os = "linux")]
pub fn line(addons: &Path) -> Option<String> {
    let mut groups = BTreeMap::new();
    for entry in std::fs::read_dir("/proc").ok()?.flatten() {
        let Ok(cmdline) = std::fs::read(entry.path().join("cmdline")) else {
            continue;
        };
        let args: Vec<&str> = cmdline
            .split(|&b| b == 0)
            .take(2)
            .filter_map(|a| std::str::from_utf8(a).ok())
            .collect();
        let Some(name) = label(&args, addons) else {
            continue;
        };
        let Ok(status) = std::fs::read_to_string(entry.path().join("status")) else {
            continue;
        };
        let kb = |key: &str| {
            status
                .lines()
                .find_map(|l| l.strip_prefix(key))
                .and_then(|v| v.split_whitespace().next()?.parse::<u64>().ok())
                .unwrap_or(0)
        };
        let group: &mut (u64, u32) = groups.entry(name).or_default();
        group.0 += kb("RssAnon:") + kb("VmSwap:");
        group.1 += 1;
    }
    text(&groups)
}

#[cfg(not(target_os = "linux"))]
pub fn line(_: &Path) -> Option<String> {
    None
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_helper_is_named_by_its_addon_and_other_programs_are_not() {
        let addons = Path::new("/data/addons");
        let label = |args: &[&str]| label(args, addons);
        assert_eq!(
            label(&["/data/addons/t.helper/bin/helper"]),
            Some("helper t.helper".to_owned())
        );
        assert_eq!(
            label(&["/bin/sh", "/data/addons/t.helper/helper.sh"]),
            Some("helper t.helper".to_owned())
        );
        assert_eq!(label(&["/usr/bin/swofty"]), Some("cli".to_owned()));
        assert_eq!(
            label(&["/usr/bin/.swofty-launcher-wrapped"]),
            Some("launcher".to_owned())
        );
        assert_eq!(label(&["/usr/bin/bash"]), None);
        assert_eq!(label(&[]), None);
    }

    #[test]
    fn the_line_names_the_largest_first() {
        let groups = BTreeMap::from([
            ("cli".to_owned(), (30 << 10, 1)),
            ("helper t.helper".to_owned(), (300 << 10, 2)),
        ]);
        assert_eq!(
            text(&groups).as_deref(),
            Some("launcher processes, MiB private: 330 in all; helper t.helper 300 in 2, cli 30")
        );
        assert_eq!(text(&BTreeMap::new()), None);
    }
}
