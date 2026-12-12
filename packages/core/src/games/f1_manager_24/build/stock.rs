//! The player's own copy of the game's files, read from its paks and containers at build time: the index entry of
//! the stock file the core's loader replaces and the packages a build changes. Nothing read here is shipped with
//! the launcher.

use std::path::{Path, PathBuf};

use crate::{Error, Result};

/// The key of the game's base paks and containers (zero key GUID), AES-256 in file byte order. Public: the same
/// key opens F1 Manager 2022, 2023 and 2024.
pub const AES_KEY_HEX: &str = "43A5CEC244E89A3E109E14EDE787569E79C9CDECBB09857C6FEF080F14898EF9";

/// The game's pak folder below its install folder.
pub const PAKS_DIR: &str = "F1Manager24/Content/Paks";
/// Where mod paks go below the pak folder; mounted after the base ones.
pub const MODS_DIR: &str = "~mods";

pub fn aes_key() -> [u8; 32] {
    let mut key = [0; 32];
    for (i, b) in key.iter_mut().enumerate() {
        *b = u8::from_str_radix(&AES_KEY_HEX[2 * i..2 * i + 2], 16).expect("the key is hex");
    }
    key
}

/// The Steam build of the copy in `game_dir`, from the `appmanifest` of the Steam library it is installed in.
pub fn game_build(game_dir: &Path) -> Option<String> {
    let app = swofty_addon::game::F1_MANAGER_24.steam_app_id()?;
    let library = game_dir.parent()?.parent()?;
    let text = std::fs::read_to_string(library.join(format!("appmanifest_{app}.acf"))).ok()?;
    text.lines().find_map(|l| {
        let mut parts = l.split('"').filter(|p| !p.trim().is_empty());
        match (parts.next(), parts.next()) {
            (Some(k), Some(v)) if k.eq_ignore_ascii_case("buildid") => Some(v.to_owned()),
            _ => None,
        }
    })
}

pub fn paks_dir(game_dir: &Path) -> PathBuf {
    PAKS_DIR
        .split('/')
        .fold(game_dir.to_path_buf(), |p, part| p.join(part))
}

/// The game's own files a build reads.
pub trait Stock {
    /// The size of the stock file at `rel` below the mount root, such as
    /// `F1Manager24/Content/UIGameface/js/config/RequireConfig.js`, from the pak index alone.
    fn size(&self, rel: &str) -> Result<u64>;
    /// The stock package at `rel` below the mount root, such as `F1Manager24/Content/Database/Volta.uasset`.
    fn package(&self, rel: &str) -> Result<Vec<u8>>;
}

/// The base paks and containers of the copy in `game_dir`, never the mod folders.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Paks {
    pub dir: PathBuf,
}

impl Paks {
    pub fn new(game_dir: &Path) -> Self {
        Self {
            dir: paks_dir(game_dir),
        }
    }

    /// The base containers, by name: `.pak` and `.utoc` files right in the pak folder.
    pub fn containers(&self, ext: &str) -> Vec<PathBuf> {
        let mut found: Vec<PathBuf> = std::fs::read_dir(&self.dir)
            .into_iter()
            .flatten()
            .flatten()
            .map(|e| e.path())
            .filter(|p| p.is_file() && p.extension().is_some_and(|e| e.eq_ignore_ascii_case(ext)))
            .collect();
        found.sort();
        found
    }

    /// What tells one copy of the base files from another: each base container's name, size and change time.
    pub fn stamp(&self) -> String {
        let mut out = String::new();
        for p in self.containers("pak").into_iter().chain(self.containers("utoc")) {
            let meta = std::fs::metadata(&p).ok();
            let size = meta.as_ref().map_or(0, |m| m.len());
            let modified = meta
                .and_then(|m| m.modified().ok())
                .and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok())
                .map_or(0, |d| d.as_secs());
            let name = p.file_name().unwrap_or_default().to_string_lossy();
            out.push_str(&format!("{name}:{size}:{modified};"));
        }
        out
    }
}

impl Stock for Paks {
    fn size(&self, rel: &str) -> Result<u64> {
        Err(Error::Other(format!(
            "{rel}: reading the game's own pak index needs swofty_formats::unreal::pak"
        )))
    }

    fn package(&self, rel: &str) -> Result<Vec<u8>> {
        Err(Error::Other(format!(
            "{rel}: reading the game's own containers needs swofty_formats::unreal::iostore"
        )))
    }
}
