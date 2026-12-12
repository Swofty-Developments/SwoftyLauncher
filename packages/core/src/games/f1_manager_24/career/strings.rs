//! Text the News desk writes that a save can't hold: a literal ends at the first `|`, `[` or `]`, and a save holds
//! one language. Such text goes into the save as a key, `[SWOFTY_NEWS_<career>_<mail>_...]`, and the text itself
//! into the data folder, one file per career. Play adds every career's texts to the build as records of the std
//! lib's `string` registry; a key names its career and mail, so no other mail shows it. A career whose saves are all
//! gone loses its file at the next Play.

use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};
use serde_json::Value;

use crate::games::f1_manager_24::addons::GAME_DIR;
use crate::games::f1_manager_24::build::records::Record;
use crate::games::f1_manager_24::saves;
use crate::{Result, io_err};

/// The folder the texts live in, in the game's data folder.
pub const FOLDER: &str = "career-strings";
/// The owner the build gives the records.
pub const OWNER: &str = "swofty.db-editor";
/// Every key starts with this.
pub const PREFIX: &str = "SWOFTY_NEWS_";

/// One text in each language it has, by language code; `en` is always there.
pub type Texts = BTreeMap<String, String>;

/// A career's texts by key.
#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize)]
pub struct Strings {
    pub career: String,
    pub texts: BTreeMap<String, Texts>,
}

/// The career id as it goes into file names and keys: its letters and digits.
fn tag(career: &str) -> String {
    career
        .chars()
        .filter(char::is_ascii_alphanumeric)
        .collect::<String>()
        .to_ascii_uppercase()
}

fn dir(root: &Path) -> PathBuf {
    root.join(GAME_DIR).join(FOLDER)
}

pub fn path(root: &Path, career: &str) -> PathBuf {
    dir(root).join(format!("{}.json", tag(career)))
}

/// A new key for a text of `career`'s mail `mail`; `n` tells the texts of one mail apart.
pub fn key(career: &str, mail: i64, n: usize) -> String {
    let short: String = tag(career).chars().take(8).collect();
    let stamp = crate::time::now_secs();
    format!("{PREFIX}{short}_{mail}_{stamp:x}_{n}")
}

/// The texts of `career`, none when it has no file.
pub fn load(root: &Path, career: &str) -> Strings {
    let mut s: Strings = crate::read_json(&path(root, career)).unwrap_or_default();
    s.career = career.to_owned();
    s
}

/// Adds `texts` to `career`'s file.
pub fn put(root: &Path, career: &str, texts: &[(String, Texts)]) -> Result<()> {
    if texts.is_empty() {
        return Ok(());
    }
    let mut s = load(root, career);
    for (key, t) in texts {
        s.texts.insert(key.clone(), t.clone());
    }
    crate::write_json_shared(&path(root, career), &s)
}

/// Takes `keys` out of `career`'s file, and the file away when nothing is left.
pub fn remove(root: &Path, career: &str, keys: &[String]) -> Result<()> {
    let mut s = load(root, career);
    let before = s.texts.len();
    s.texts.retain(|k, _| !keys.contains(k));
    match (s.texts.is_empty(), s.texts.len() == before) {
        (true, _) => forget(root, career),
        (false, true) => Ok(()),
        (false, false) => crate::write_json_shared(&path(root, career), &s),
    }
}

/// Removes `career`'s texts; its mail shows the bare keys afterwards.
pub fn forget(root: &Path, career: &str) -> Result<()> {
    let p = path(root, career);
    match std::fs::remove_file(&p) {
        Err(e) if e.kind() != std::io::ErrorKind::NotFound => Err(io_err(&p)(e)),
        _ => Ok(()),
    }
}

/// Every file of texts in the game's data folder `game_dir`.
fn files(game_dir: &Path) -> Vec<(PathBuf, Strings)> {
    let Ok(entries) = std::fs::read_dir(game_dir.join(FOLDER)) else {
        return Vec::new();
    };
    let mut out: Vec<(PathBuf, Strings)> = entries
        .flatten()
        .map(|e| e.path())
        .filter(|p| p.extension().is_some_and(|x| x == "json"))
        .filter_map(|p| crate::read_json::<Strings>(&p).ok().map(|s| (p, s)))
        .collect();
    out.sort_by(|a, b| a.0.cmp(&b.0));
    out
}

/// Every career's texts in the game's data folder `game_dir` as `string` records, each key once, in key order.
pub fn records(game_dir: &Path) -> Vec<Record> {
    let mut by_key: BTreeMap<String, (String, Texts)> = BTreeMap::new();
    for (p, s) in files(game_dir) {
        let file = format!("{FOLDER}/{}", p.file_name().unwrap_or_default().to_string_lossy());
        for (key, t) in s.texts {
            let ok = key.starts_with(PREFIX)
                && key.chars().all(|c| c.is_ascii_alphanumeric() || c == '_')
                && t.get("en").is_some_and(|en| !en.is_empty());
            if ok {
                by_key.insert(key, (file.clone(), t));
            }
        }
    }
    by_key
        .into_iter()
        .enumerate()
        .map(|(n, (key, (file, t)))| Record {
            registry: "string".into(),
            id: format!("{OWNER}/{key}"),
            addon: OWNER.into(),
            data: Value::Object(t.into_iter().map(|(l, s)| (l, Value::String(s))).collect()),
            key,
            priority: 0,
            file,
            layers: Vec::new(),
            order: (usize::MAX, n),
        })
        .collect()
}

/// The careers the saves in `saves` belong to, or None when there is no such folder.
pub fn careers_in(saves: &Path) -> Option<Vec<String>> {
    saves.is_dir().then(|| {
        saves::list(saves)
            .into_iter()
            .filter_map(|s| s.meta.map(|m| tag(&m.career_id)))
            .filter(|c| !c.is_empty())
            .collect()
    })
}

/// Removes the texts and the deleted mail of every career with no save left in the saves folder `saves`; nothing
/// when the folder isn't there.
pub fn prune(root: &Path, saves: Option<&Path>) {
    let Some(live) = saves.and_then(careers_in) else {
        return;
    };
    for dir in [dir(root), super::inbox::bin_dir(root)] {
        let Ok(entries) = std::fs::read_dir(&dir) else {
            continue;
        };
        for p in entries.flatten().map(|e| e.path()) {
            let career = crate::read_json::<Value>(&p)
                .ok()
                .and_then(|v| v.get("career").and_then(Value::as_str).map(tag));
            if career.is_some_and(|c| !live.contains(&c)) {
                std::fs::remove_file(&p).ok();
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn texts(en: &str) -> Texts {
        BTreeMap::from([("en".to_owned(), en.to_owned())])
    }

    #[test]
    fn keys_name_their_career_and_mail() {
        let k = key("6D4B21aa-90", 457, 2);
        assert!(k.starts_with("SWOFTY_NEWS_6D4B21AA_457_"), "{k}");
        assert!(k.ends_with("_2"));
        assert!(k.chars().all(|c| c.is_ascii_alphanumeric() || c == '_'));
    }

    #[test]
    fn every_careers_texts_become_records_and_a_career_without_saves_loses_them() {
        let root = std::env::temp_dir().join(format!("swofty-f1m-strings-{}", std::process::id()));
        std::fs::remove_dir_all(&root).ok();
        let game = root.join(GAME_DIR);
        put(
            &root,
            "aaaa-1111",
            &[("SWOFTY_NEWS_AAAA1111_1_0_0".into(), texts("one [x]"))],
        )
        .unwrap();
        put(
            &root,
            "aaaa-1111",
            &[("SWOFTY_NEWS_AAAA1111_2_0_0".into(), texts("two"))],
        )
        .unwrap();
        put(
            &root,
            "BBBB2222",
            &[("SWOFTY_NEWS_BBBB2222_1_0_0".into(), texts("three"))],
        )
        .unwrap();
        put(&root, "BBBB2222", &[("NOT_OURS".into(), texts("four"))]).unwrap();
        let every = records(&game);
        assert_eq!(every.len(), 3);
        assert_eq!(every[0].registry, "string");
        assert_eq!(every[0].addon, OWNER);
        assert_eq!(every[0].key, "SWOFTY_NEWS_AAAA1111_1_0_0");
        assert_eq!(every[0].id, "swofty.db-editor/SWOFTY_NEWS_AAAA1111_1_0_0");
        assert_eq!(every[0].data["en"], "one [x]");
        assert_eq!(every[0].file, "career-strings/AAAA1111.json");

        remove(&root, "AAAA1111", &["SWOFTY_NEWS_AAAA1111_1_0_0".into()]).unwrap();
        assert_eq!(records(&game).len(), 2);

        let saves = root.join("saves");
        prune(&root, Some(&saves));
        assert_eq!(records(&game).len(), 2, "no saves folder, nothing goes");
        std::fs::create_dir_all(&saves).unwrap();
        prune(&root, Some(&saves));
        assert!(records(&game).is_empty());
        assert!(!path(&root, "AAAA1111").exists());

        put(&root, "CCCC", &[("SWOFTY_NEWS_CCCC_1_0_0".into(), texts("five"))]).unwrap();
        remove(&root, "CCCC", &["SWOFTY_NEWS_CCCC_1_0_0".into()]).unwrap();
        assert!(!path(&root, "CCCC").exists());
        forget(&root, "CCCC").unwrap();
        std::fs::remove_dir_all(&root).ok();
    }
}
