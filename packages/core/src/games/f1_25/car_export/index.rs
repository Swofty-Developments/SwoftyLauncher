//! The pictures of the game's kit archives, indexed by name, so that a kit can say in which archives each copy of one of
//! its pictures lives.

use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

use swofty_formats::erp::ErpFile;

use crate::Result;

/// The folders of the game that hold kit pictures, in the order the index reads them.
const ROOTS: [&str; 4] = [
    "character_package",
    "animation_package/scenes/pitstops",
    "animation_package/scenes/garagecrew",
    "livery_package",
];

/// One picture surface of the game: the archive that holds it, relative to `2025_asset_groups`, and its resource name.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Entry {
    pub archive: String,
    pub name: String,
}

/// Every picture surface of the kit folders, in the order the game lists them: folder by folder, archive by path.
pub struct Index {
    entries: Vec<Entry>,
    by_base: BTreeMap<String, Vec<usize>>,
}

impl Index {
    /// Reads the directory of every archive under the kit folders of `game`. An archive that cannot be opened is left
    /// out, as the pictures it holds are not in the game's kits.
    pub fn build(game: &Path) -> Result<Self> {
        let groups = game.join("2025_asset_groups");
        let mut entries = Vec::new();
        for root in ROOTS {
            let mut paths = Vec::new();
            erp_files(&groups.join(root), &mut paths)?;
            paths.sort_by_key(|p| p.to_string_lossy().replace('\\', "/"));
            for path in paths {
                let Ok(file) = ErpFile::open(&path) else {
                    continue;
                };
                let archive = relative(&groups, &path);
                for r in &file.erp.resources {
                    if r.kind() == "GfxSurfaceRes" {
                        entries.push(Entry {
                            archive: archive.clone(),
                            name: r.name.clone(),
                        });
                    }
                }
            }
        }
        Ok(Self::from_entries(entries))
    }

    pub fn from_entries(entries: Vec<Entry>) -> Self {
        let mut by_base: BTreeMap<String, Vec<usize>> = BTreeMap::new();
        for (i, e) in entries.iter().enumerate() {
            by_base.entry(base(&e.name)).or_default().push(i);
        }
        Self { entries, by_base }
    }

    pub fn entries(&self) -> &[Entry] {
        &self.entries
    }

    /// The pictures whose base name is `base`, in the order of the index.
    pub fn named<'a>(&'a self, base: &str) -> impl Iterator<Item = &'a Entry> + 'a {
        self.by_base
            .get(base)
            .into_iter()
            .flatten()
            .map(move |&i| &self.entries[i])
    }

    /// Whether any picture has the base name `base`.
    pub fn has(&self, base: &str) -> bool {
        self.by_base.contains_key(base)
    }

    /// Every base name the index holds, in order.
    pub fn bases(&self) -> impl Iterator<Item = &str> {
        self.by_base.keys().map(String::as_str)
    }
}

/// A resource name's base: its last folder, without the query and the `.tif.image` suffix.
pub fn base(name: &str) -> String {
    let last = name.rsplit('/').next().unwrap_or(name);
    last.split('?').next().unwrap_or(last).replace(".tif.image", "")
}

fn erp_files(dir: &Path, out: &mut Vec<PathBuf>) -> Result<()> {
    let Ok(read) = std::fs::read_dir(dir) else {
        return Ok(());
    };
    for entry in read {
        let entry = entry.map_err(crate::io_err(dir))?;
        let path = entry.path();
        let hidden = entry.file_name().to_string_lossy().starts_with('.');
        if hidden {
            continue;
        }
        if path.is_dir() {
            erp_files(&path, out)?;
        } else if path.extension().is_some_and(|e| e == "erp") {
            out.push(path);
        }
    }
    Ok(())
}

fn relative(groups: &Path, path: &Path) -> String {
    path.strip_prefix(groups)
        .unwrap_or(path)
        .components()
        .map(|c| c.as_os_str().to_string_lossy().into_owned())
        .collect::<Vec<_>>()
        .join("/")
}
