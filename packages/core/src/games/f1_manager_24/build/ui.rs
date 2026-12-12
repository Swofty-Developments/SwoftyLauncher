//! The files the generated pak holds under `/Game/UIGameface/`: the in-game core under `swofty/`, then every
//! addon's `ui/` files in load order. An addon's own files live in `swofty/addons/<id>/`; a file anywhere else
//! outside `swofty/` overrides the game's own, and when two addons override one file the later one wins and the
//! clash is reported.

use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

use super::addons::{Kind, OnAddon};

/// Where the generated pak's UI files go below its mount point.
pub const UI_ROOT: &str = "F1Manager24/Content/UIGameface";
/// The core's folder under the UI root, where nothing but the core and the addons' own folders goes.
pub const CORE: &str = "swofty";

/// Who put a file in the UI tree.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Owner {
    Core,
    Build,
    Addon(String),
}

/// Where a file's bytes come from.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Src {
    Path(PathBuf),
    Bytes(Vec<u8>),
}

impl Src {
    pub fn read(&self) -> crate::Result<Vec<u8>> {
        match self {
            Self::Path(p) => std::fs::read(p).map_err(crate::io_err(p)),
            Self::Bytes(b) => Ok(b.clone()),
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct UiFile {
    pub owner: Owner,
    pub src: Src,
}

/// Two or more addons that put the same file over the game's own; the last one in load order wins.
#[derive(Debug, Clone, PartialEq, Eq, serde::Serialize, serde::Deserialize)]
pub struct Clash {
    pub path: String,
    pub addons: Vec<String>,
}

impl Clash {
    pub fn text(&self) -> String {
        let (winner, rest) = self.addons.split_last().expect("a clash has addons");
        format!(
            "{} is replaced by {} and {winner}; {winner} wins as it loads later",
            self.path,
            rest.join(", ")
        )
    }
}

/// The UI tree of one build, by path below `/Game/UIGameface/`.
#[derive(Debug, Clone, Default)]
pub struct Tree {
    pub files: BTreeMap<String, UiFile>,
    pub clashes: Vec<Clash>,
    pub warnings: Vec<String>,
}

/// Every file under `dir`, as `/`-separated paths below it, skipping hidden files and folders.
pub fn files_under(dir: &Path) -> Vec<(String, PathBuf)> {
    let mut out = Vec::new();
    let mut stack = vec![(dir.to_path_buf(), String::new())];
    while let Some((at, rel)) = stack.pop() {
        let Ok(entries) = std::fs::read_dir(&at) else {
            continue;
        };
        for e in entries.flatten() {
            let name = e.file_name().to_string_lossy().into_owned();
            if name.starts_with('.') {
                continue;
            }
            let path = e.path();
            let child = match rel.is_empty() {
                true => name,
                false => format!("{rel}/{name}"),
            };
            if path.is_dir() {
                stack.push((path, child));
            } else if path.is_file() {
                out.push((child, path));
            }
        }
    }
    out.sort();
    out
}

/// Whether a core file goes in the game under `swofty/`: everything but its docs and its loader, which goes over
/// the game's own.
fn ships(rel: &str) -> bool {
    !rel.to_ascii_lowercase().ends_with(".md") && !rel.starts_with("hook/")
}

impl Tree {
    /// The core's files from `core_dir`, under `swofty/`, and its loader over the game's `RequireConfig.js`.
    pub fn core(&mut self, core_dir: &Path) {
        for (rel, src) in files_under(core_dir).into_iter().filter(|(r, _)| ships(r)) {
            self.files.insert(
                format!("{CORE}/{rel}"),
                UiFile {
                    owner: Owner::Core,
                    src: Src::Path(src),
                },
            );
        }
        let hook = crate::games::core_dir::under(core_dir, super::hook::SOURCE);
        match hook.is_file() {
            true => {
                self.files.insert(
                    super::hook::TARGET.to_owned(),
                    UiFile {
                        owner: Owner::Core,
                        src: Src::Path(hook),
                    },
                );
            }
            false => self.warnings.push(format!(
                "the core has no {}, so the game won't load it",
                super::hook::SOURCE
            )),
        }
    }

    /// The `ui/` files of each addon, in load order.
    pub fn addons(&mut self, on: &[OnAddon]) {
        let mut overrides: BTreeMap<String, Vec<String>> = BTreeMap::new();
        for addon in on.iter().filter(|a| a.carries(Kind::Ui)) {
            let own = format!("{CORE}/addons/{}/", addon.id);
            for (rel, src) in files_under(&addon.dir.join("ui")) {
                if rel == super::hook::TARGET && self.files.contains_key(&rel) {
                    self.warnings.push(format!(
                        "{}: ui/{rel} is left out: the core loads through that file",
                        addon.id
                    ));
                    continue;
                }
                if rel.starts_with(&format!("{CORE}/")) && !rel.starts_with(&own) {
                    self.warnings.push(format!(
                        "{}: ui/{rel} is left out: an addon's files under swofty/ go in {own}",
                        addon.id
                    ));
                    continue;
                }
                if !rel.starts_with(&own) {
                    overrides.entry(rel.clone()).or_default().push(addon.id.clone());
                }
                self.files.insert(
                    rel,
                    UiFile {
                        owner: Owner::Addon(addon.id.clone()),
                        src: Src::Path(src),
                    },
                );
            }
        }
        self.clashes.extend(
            overrides
                .into_iter()
                .filter(|(_, ids)| ids.len() > 1)
                .map(|(path, addons)| Clash { path, addons }),
        );
    }

    /// Puts the build's own `bytes` at `rel`, over whatever was there.
    pub fn put(&mut self, rel: &str, bytes: Vec<u8>) {
        self.files.insert(
            rel.to_owned(),
            UiFile {
                owner: Owner::Build,
                src: Src::Bytes(bytes),
            },
        );
    }

    /// How many files replace the game's own: every file outside `swofty/`.
    pub fn overrides(&self) -> usize {
        self.files
            .keys()
            .filter(|k| !k.starts_with(&format!("{CORE}/")))
            .count()
    }
}
