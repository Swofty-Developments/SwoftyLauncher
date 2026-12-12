//! What Play keeps in the game folder between sessions: the files it placed in `F1Manager24/Content/Paks/~mods/`, a
//! folder only the launcher uses, so a start from Steam's library has the addons too.
//!
//! An apply writes down what it is about to put in and take out before it changes anything, writes each file under
//! a temporary name and renames it over the old one, and records what it placed once it is done. An apply cut
//! short is settled the next time: every file it named that holds bytes the launcher wrote is kept as the
//! launcher's, and the rest is the player's. A file is only replaced or taken out while it still holds what the
//! launcher put there, and nothing outside `~mods/` is ever touched.

use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};

use super::addons::Store;
use crate::game_folder::baseline::{sha256_file, sha256_opt};
use crate::{Error, Result, io_err};

/// The folder of the copy the files go in.
pub const MODS_DIR: &str = "F1Manager24/Content/Paks/~mods";
/// The folder of the copy with the game's own paks.
pub const PAKS_DIR: &str = "F1Manager24/Content/Paks";
/// What the last apply placed, in the game's data folder.
pub const APPLIED_FILE: &str = "applied.json";
/// The apply under way, in the game's data folder.
pub const APPLYING_FILE: &str = "applying.json";
/// The ending of a file being written, before it is renamed to its own name.
pub const PART: &str = ".swofty-part";

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct File {
    /// Its name in `~mods/`.
    pub name: String,
    pub sha256: String,
}

/// A file Play wants in `~mods/`, and the file it is copied from.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Wanted {
    pub name: String,
    pub src: PathBuf,
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize)]
pub struct Applied {
    pub game_dir: PathBuf,
    pub files: Vec<File>,
    /// What the files were made from ([`super::addons::inputs`]); empty when it isn't known.
    #[serde(default)]
    pub inputs: String,
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize)]
struct Applying {
    game_dir: PathBuf,
    put: Vec<File>,
    take: Vec<File>,
}

impl Applied {
    pub fn path(store: &Store) -> PathBuf {
        store.dir.join(APPLIED_FILE)
    }

    pub fn read(store: &Store) -> Option<Self> {
        crate::read_json(&Self::path(store)).ok()
    }

    fn write(&self, store: &Store) -> Result<()> {
        std::fs::create_dir_all(&store.dir).map_err(io_err(&store.dir))?;
        crate::write_json(&Self::path(store), self)
    }

    fn sha(&self, name: &str) -> Option<&str> {
        self.files
            .iter()
            .find(|f| f.name == name)
            .map(|f| f.sha256.as_str())
    }
}

fn applying_path(store: &Store) -> PathBuf {
    store.dir.join(APPLYING_FILE)
}

pub fn mods_dir(game_dir: &Path) -> PathBuf {
    MODS_DIR
        .split('/')
        .fold(game_dir.to_path_buf(), |p, part| p.join(part))
}

fn part_of(path: &Path) -> PathBuf {
    let mut name = path.file_name().unwrap_or_default().to_os_string();
    name.push(PART);
    path.with_file_name(name)
}

/// A name a file in `~mods/` can have: one plain file name.
fn plain(name: &str) -> bool {
    !name.is_empty()
        && name != "."
        && name != ".."
        && !name.contains(['/', '\\', ':'])
        && !name.ends_with(PART)
}

/// Settles an apply that was cut short: the files it named that hold bytes the launcher wrote are recorded as the
/// launcher's, its half-written files are deleted, and the record's inputs are cleared so the next apply finishes
/// the job. Gives a line for what it did.
pub fn settle(store: &Store) -> Vec<String> {
    let Some(applying) = crate::read_json::<Applying>(&applying_path(store)).ok() else {
        return Vec::new();
    };
    let before = Applied::read(store).filter(|a| a.game_dir == applying.game_dir);
    let mods = mods_dir(&applying.game_dir);
    let mut names: Vec<&str> = applying
        .put
        .iter()
        .chain(&applying.take)
        .map(|f| f.name.as_str())
        .chain(
            before
                .iter()
                .flat_map(|b| b.files.iter().map(|f| f.name.as_str())),
        )
        .collect();
    names.sort_unstable();
    names.dedup();
    let mut files = Vec::new();
    for name in names {
        let path = mods.join(name);
        std::fs::remove_file(part_of(&path)).ok();
        let Ok(Some(sha)) = sha256_opt(&path) else {
            continue;
        };
        let ours = applying
            .put
            .iter()
            .chain(&applying.take)
            .any(|f| f.name == name && f.sha256 == sha)
            || before.as_ref().and_then(|b| b.sha(name)) == Some(sha.as_str());
        if ours {
            files.push(File {
                name: name.to_owned(),
                sha256: sha,
            });
        }
    }
    let settled = Applied {
        game_dir: applying.game_dir.clone(),
        files,
        inputs: String::new(),
    };
    let mut lines = vec![format!(
        "settled an apply to {} that was cut short; {} file(s) in ~mods are the launcher's",
        applying.game_dir.display(),
        settled.files.len()
    )];
    match settled.write(store) {
        Ok(()) => {
            std::fs::remove_file(applying_path(store)).ok();
        }
        Err(e) => lines.push(format!("could not record the settled apply: {e}")),
    }
    lines
}

/// Brings `~mods/` of the copy in `game_dir` to `wanted`, made from `inputs`: writes the files that are new or
/// changed, takes out the ones the launcher placed that aren't wanted any more, and leaves alone the ones that
/// already hold the wanted bytes. Files the launcher placed in another copy come out of it first. Refuses, before
/// changing anything, to replace a file in `~mods/` the launcher didn't place. Gives a line for each change.
pub fn apply(store: &Store, game_dir: &Path, wanted: &[Wanted], inputs: &str) -> Result<Vec<String>> {
    let mut lines = settle(store);
    if let Some(bad) = wanted.iter().find(|w| !plain(&w.name)) {
        return Err(Error::Other(format!(
            "{:?} is not a file name for ~mods",
            bad.name
        )));
    }
    let mut before = Applied::read(store).unwrap_or_default();
    if !before.files.is_empty() && before.game_dir != game_dir {
        lines.extend(take_out(store, &before)?);
        before = Applied::default();
    }
    let mods = mods_dir(game_dir);
    let mut keep = Vec::new();
    let mut put = Vec::new();
    for w in wanted {
        let sha = sha256_file(&w.src)?;
        let path = mods.join(&w.name);
        let on_disk = sha256_opt(&path)?;
        let ours = before.sha(&w.name);
        match on_disk {
            Some(d) if Some(d.as_str()) == ours && d == sha => keep.push(File {
                name: w.name.clone(),
                sha256: sha,
            }),
            Some(d) if Some(d.as_str()) != ours => {
                return Err(Error::Other(format!(
                    "{} is in the game folder and isn't a file the launcher placed; move it out of ~mods and press \
                     Play again",
                    path.display()
                )));
            }
            _ => put.push((
                w,
                File {
                    name: w.name.clone(),
                    sha256: sha,
                },
            )),
        }
    }
    let mut take = Vec::new();
    for f in &before.files {
        if wanted.iter().any(|w| w.name == f.name) {
            continue;
        }
        let path = mods.join(&f.name);
        match sha256_opt(&path)? {
            Some(d) if d == f.sha256 => take.push(f.clone()),
            Some(_) => lines.push(format!(
                "left {} in the game folder: it changed since the launcher placed it",
                path.display()
            )),
            None => {}
        }
    }
    let placed: Vec<&File> = keep.iter().chain(put.iter().map(|(_, f)| f)).collect();
    let after = Applied {
        game_dir: game_dir.to_path_buf(),
        files: wanted
            .iter()
            .filter_map(|w| placed.iter().find(|f| f.name == w.name).map(|f| (*f).clone()))
            .collect(),
        inputs: inputs.to_owned(),
    };
    if put.is_empty() && take.is_empty() {
        if before != after {
            after.write(store)?;
        }
        return Ok(lines);
    }
    let applying = Applying {
        game_dir: game_dir.to_path_buf(),
        put: put.iter().map(|(_, f)| f.clone()).collect(),
        take: take.clone(),
    };
    std::fs::create_dir_all(&store.dir).map_err(io_err(&store.dir))?;
    crate::write_json(&applying_path(store), &applying)?;
    if !put.is_empty() {
        std::fs::create_dir_all(&mods).map_err(io_err(&mods))?;
    }
    for (w, f) in &put {
        let path = mods.join(&w.name);
        let part = part_of(&path);
        let replaced = path.exists();
        std::fs::copy(&w.src, &part).map_err(io_err(&part))?;
        std::fs::rename(&part, &path).map_err(io_err(&path))?;
        lines.push(format!(
            "{} {} ({})",
            if replaced { "replaced" } else { "placed" },
            path.display(),
            &f.sha256[..12]
        ));
    }
    for f in &take {
        let path = mods.join(&f.name);
        std::fs::remove_file(&path).map_err(io_err(&path))?;
        lines.push(format!("took {} out", path.display()));
    }
    after.write(store)?;
    std::fs::remove_file(applying_path(store)).ok();
    Ok(lines)
}

/// Takes every file of `applied` that still holds what the launcher put there out of its copy, then `~mods/`
/// itself once it is empty.
fn take_out(store: &Store, applied: &Applied) -> Result<Vec<String>> {
    let mods = mods_dir(&applied.game_dir);
    let applying = Applying {
        game_dir: applied.game_dir.clone(),
        put: Vec::new(),
        take: applied.files.clone(),
    };
    if !applied.files.is_empty() {
        std::fs::create_dir_all(&store.dir).map_err(io_err(&store.dir))?;
        crate::write_json(&applying_path(store), &applying)?;
    }
    let mut lines = Vec::new();
    for f in &applied.files {
        let path = mods.join(&f.name);
        std::fs::remove_file(part_of(&path)).ok();
        match sha256_opt(&path)? {
            Some(d) if d == f.sha256 => {
                std::fs::remove_file(&path).map_err(io_err(&path))?;
                lines.push(format!("took {} out", path.display()));
            }
            Some(_) => lines.push(format!(
                "left {} in the game folder: it changed since the launcher placed it",
                path.display()
            )),
            None => {}
        }
    }
    if std::fs::remove_dir(&mods).is_ok() {
        lines.push(format!("removed the empty {}", mods.display()));
    }
    Ok(lines)
}

/// Takes every file the launcher placed back out of the copy it placed them in, and `~mods/` once it is empty, so
/// the copy holds only the game's own files and the player's. The record keeps `inputs` (the addons on now), so
/// the files go back in at the next Play or addon change, not before. Gives a line for each thing done or left.
pub fn restore(store: &Store, inputs: &str) -> Result<Vec<String>> {
    let mut lines = settle(store);
    let Some(applied) = Applied::read(store) else {
        lines.push("the launcher has placed nothing in a copy of F1 Manager 2024".into());
        return Ok(lines);
    };
    lines.extend(take_out(store, &applied)?);
    Applied {
        game_dir: applied.game_dir.clone(),
        files: Vec::new(),
        inputs: inputs.to_owned(),
    }
    .write(store)?;
    std::fs::remove_file(applying_path(store)).ok();
    if lines.is_empty() {
        lines.push(format!(
            "nothing of the launcher's is left in {}",
            applied.game_dir.display()
        ));
    }
    Ok(lines)
}

/// Whether `name` is one of the game's own pak files: `global.*` or `pakchunk*-Windows.*`.
fn stock_pak(name: &str) -> bool {
    let lower = name.to_ascii_lowercase();
    lower.starts_with("global.") || (lower.starts_with("pakchunk") && lower.contains("-windows."))
}

/// The files in the copy's pak folder that are neither the game's own nor ones the launcher placed in `~mods/`
/// (`ours`): mods the player put there by hand, which the launcher leaves alone. Paths relative to the pak folder,
/// sorted.
pub fn players_paks(game_dir: &Path, ours: &[File]) -> Vec<String> {
    fn walk(dir: &Path, rel: &str, ours: &[File], out: &mut Vec<String>) {
        for entry in std::fs::read_dir(dir).into_iter().flatten().flatten() {
            let name = entry.file_name().to_string_lossy().into_owned();
            let path = if rel.is_empty() {
                name.clone()
            } else {
                format!("{rel}/{name}")
            };
            let Ok(kind) = entry.file_type() else { continue };
            let placed = rel == "~mods" && (ours.iter().any(|f| f.name == name) || name.ends_with(PART));
            if kind.is_dir() {
                walk(&entry.path(), &path, ours, out);
            } else if !(placed || (rel.is_empty() && stock_pak(&name))) {
                out.push(path);
            }
        }
    }
    let mut out = Vec::new();
    let paks = PAKS_DIR
        .split('/')
        .fold(game_dir.to_path_buf(), |p, part| p.join(part));
    walk(&paks, "", ours, &mut out);
    out.sort();
    out
}
