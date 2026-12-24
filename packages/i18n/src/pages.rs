//! The F1 Manager 2024 room and career pages and the F1 25 co-op pages are translated in full: a text added
//! there needs a translation in every language.

use std::collections::{BTreeMap, BTreeSet};
use std::path::Path;

use crate::scan::{LAUNCHER_SRC, rust_files, used_keys};

const FOLDER: &str = "features/multiplayer";

/// The files of the pages; every `manager*.rs` is one too.
const PAGES: [&str; 10] = [
    "career_dialog.rs",
    "career_edits.rs",
    "career_set.rs",
    "coop.rs",
    "copy_check.rs",
    "deal_cards.rs",
    "live_room.rs",
    "room.rs",
    "room_dialog.rs",
    "trade_dialog.rs",
];

/// The person popover the pages open, which every page with people shares.
const PEOPLE: &str = "features/social/people.rs";

/// What the pages show from `model.rs`, which they share with the F1 25 pages.
const SHARED: [&str; 3] = ["downloading", "newer_line", "older_line"];

fn body<'a>(source: &'a str, name: &str) -> &'a str {
    let head = format!("fn {name}");
    let at = source
        .match_indices(&head)
        .map(|(at, _)| at)
        .find(|at| source[at + head.len()..].starts_with(['(', '<']))
        .unwrap_or_else(|| panic!("model.rs has no {name}"));
    let end = source[at..].find("\n}").map_or(source.len(), |e| at + e);
    &source[at..end]
}

fn page_keys() -> BTreeSet<String> {
    let folder = Path::new(LAUNCHER_SRC).join(FOLDER);
    let mut keys = BTreeSet::new();
    for path in rust_files(&folder) {
        let name = path.file_name().unwrap().to_string_lossy();
        if PAGES.contains(&&*name) || name.starts_with("manager") {
            let source = std::fs::read_to_string(&path).unwrap();
            keys.extend(used_keys(source.split("#[cfg(test)]").next().unwrap()));
        }
    }
    let model = std::fs::read_to_string(folder.join("model.rs"))
        .unwrap()
        .replace("\r\n", "\n");
    let people = std::fs::read_to_string(Path::new(LAUNCHER_SRC).join(PEOPLE)).unwrap();
    keys.extend(used_keys(people.split("#[cfg(test)]").next().unwrap()));
    for name in SHARED {
        keys.extend(used_keys(body(&model, name)));
    }
    keys
}

#[test]
fn every_text_of_the_room_and_career_pages_is_translated() {
    let keys = page_keys();
    for known in [
        "Next stop: {stop}",
        "Fee per race",
        "Add friend",
        "Extra addons",
        "Left out",
        "Two Player Career",
        "WHEN YOU JOIN",
        "{count} CHANGE TO SEND",
        "Newer room software is out. Restart the launcher to get it.",
    ] {
        assert!(keys.contains(known), "{known:?} was not found on the pages");
    }
    let mut missing = Vec::new();
    for (code, text) in crate::FILES.iter().filter(|(code, _)| *code != crate::ENGLISH) {
        let table: BTreeMap<String, serde_json::Value> = serde_json::from_str(text).unwrap();
        missing.extend(
            keys.iter()
                .filter(|k| !table.contains_key(k.as_str()))
                .map(|k| format!("{code}.json: {k:?}")),
        );
    }
    assert!(
        missing.is_empty(),
        "add these texts to the locale files:\n{}",
        missing.join("\n")
    );
}
