//! The build a Play places: ONE generated container set `zzzz_swofty_P.{pak,utoc,ucas}` in
//! `<data>/games/f1_manager_24/build/` holding the in-game core with the loader that replaces the game's
//! `RequireConfig.js`, every `ui` addon's files, `swofty/registry.json` and the packages the build changes, such as
//! the merged game database; and each `pak` addon's own containers under names that keep the load order. Nothing
//! here touches the game folder: Play places [`Built::files`] in `Content/Paks/~mods/`.

pub mod addons;
pub mod cache;
pub mod container;
pub mod core_dir;
pub mod database;
pub mod hook;
pub mod pak;
pub mod paks;
pub mod registry;
pub mod stock;
pub mod ui;

#[cfg(test)]
mod tests;

use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};

use self::addons::{Folder, Kind, OnAddon, Source};
use self::core_dir::CoreDir;
use self::pak::PakWriter;
use self::stock::{Paks, Stock};
use self::ui::{Clash, Tree, UI_ROOT};
use crate::{Result, io_err};

pub const BUILD_DIR: &str = "build";
pub const SAVED_FILE: &str = "built.json";
/// The generated set's name, without its extension.
pub const GENERATED: &str = "zzzz_swofty_P";
/// What every generated pak's paths hang off: the game's root, three folders above the pak folder.
pub const MOUNT: &str = "../../../";

/// One file Play puts in `Content/Paks/~mods/`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct Placed {
    /// Its name in `~mods/`.
    pub name: String,
    pub src: PathBuf,
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize)]
pub struct Built {
    /// The inputs' hash; a build with the same one is placed again without building.
    pub hash: String,
    pub files: Vec<Placed>,
    /// What the build holds, for the log.
    pub lines: Vec<String>,
    /// What was left out, and why.
    pub warnings: Vec<String>,
    pub clashes: Vec<Clash>,
    /// The build placed the last one again instead of building.
    #[serde(skip)]
    pub reused: bool,
}

pub fn build_dir(root: &Path) -> PathBuf {
    root.join(addons::GAME_DIR).join(BUILD_DIR)
}

/// The copy of the game a build is for: what tells its base files apart, and its Steam build when known.
#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct Game {
    pub stamp: String,
    pub build: Option<String>,
}

impl Game {
    pub fn of(game_dir: &Path) -> Self {
        Self {
            stamp: Paks::new(game_dir).stamp(),
            build: stock::game_build(game_dir),
        }
    }
}

/// The build for the copy in `game_dir` with the addons on in the data folder `root`.
pub fn run(root: &Path, game_dir: &Path) -> Result<Built> {
    let core = core_dir::find().filter(|c| CoreDir::holds_core(&c.0));
    run_with(root, game_dir, &Folder::new(root), core.as_ref())
}

/// [`run`] with where the addons and the core come from.
pub fn run_with(root: &Path, game_dir: &Path, source: &dyn Source, core: Option<&CoreDir>) -> Result<Built> {
    build(
        &build_dir(root),
        source,
        &Paks::new(game_dir),
        &Game::of(game_dir),
        core,
    )
}

/// Builds into `dir` unless its last build had the same inputs.
pub fn build(
    dir: &Path,
    source: &dyn Source,
    stock: &dyn Stock,
    game: &Game,
    core: Option<&CoreDir>,
) -> Result<Built> {
    let (on, left) = source.on();
    let stamp = format!("{} build {}", game.stamp, game.build.as_deref().unwrap_or("-"));
    let hash = cache::inputs(&stamp, core.map(|c| c.0.as_path()), &on);
    if let Some(mut saved) = saved(dir).filter(|s| s.hash == hash) {
        saved.reused = true;
        return Ok(saved);
    }
    std::fs::create_dir_all(dir).map_err(io_err(dir))?;
    let mut built = Built {
        hash,
        warnings: left,
        ..Built::default()
    };

    let mut tree = Tree::default();
    match core {
        Some(c) => {
            tree.core(&c.0);
            built.lines.push(format!(
                "core {}",
                c.versions().core.unwrap_or_else(|| "(no version)".into())
            ));
        }
        None => built.warnings.push(
            "the Swofty Core for F1 Manager 2024 is not installed with this launcher; addons' scripts won't start".into(),
        ),
    }
    tree.addons(&on);
    built.warnings.append(&mut tree.warnings);
    built.warnings.extend(tree.clashes.iter().map(Clash::text));
    built.clashes = std::mem::take(&mut tree.clashes);

    let registry = registry::Registry::new(
        env!("CARGO_PKG_VERSION"),
        core.and_then(|c| c.versions().core),
        game.build.clone(),
        &on,
        tracks(&on),
    );
    tree.put(registry::PATH, registry.to_bytes());
    if core.is_some() {
        built.warnings.extend(hook::check(stock));
    }
    built.lines.push(format!(
        "{} addons on: {}",
        on.len(),
        on.iter()
            .map(|a| format!("{} {}", a.id, a.version))
            .collect::<Vec<_>>()
            .join(", ")
    ));
    built.lines.push(format!(
        "ui: {} files, {} over the game's own",
        tree.files.len(),
        tree.overrides()
    ));

    let (ops, warnings) = database::ops(&on);
    built.warnings.extend(warnings);
    let merged = database::merge(stock, ops, &dir.join("work"));
    built.lines.extend(merged.lines);
    built.warnings.extend(merged.warnings);
    let mut packages = Vec::new();
    if let Some(volta) = merged.package {
        packages.push((crate::games::f1_manager_24::volta::PACKAGE.to_owned(), volta));
    }

    clear(dir)?;
    let mut writer = PakWriter::new(MOUNT);
    for (rel, file) in &tree.files {
        writer.add(&format!("{UI_ROOT}/{rel}"), file.src.read()?);
    }
    let pak = dir.join(format!("{GENERATED}.pak"));
    writer.write(&pak)?;
    built.files.push(Placed {
        name: format!("{GENERATED}.pak"),
        src: pak,
    });
    if !packages.is_empty() {
        match container::write(&dir.join(GENERATED), &packages) {
            Ok(written) => built.files.extend(written.into_iter().map(|src| Placed {
                name: src.file_name().unwrap_or_default().to_string_lossy().into_owned(),
                src,
            })),
            Err(e) => built
                .warnings
                .push(format!("the changed packages are left out: {e}")),
        }
    }

    let (placed, lines) = paks::placed(&on);
    built.files.extend(placed);
    built.lines.extend(lines);
    crate::write_json(&dir.join(SAVED_FILE), &built)?;
    Ok(built)
}

/// The last build in `dir`, when all its files are still there.
pub fn saved(dir: &Path) -> Option<Built> {
    let built: Built = crate::read_json(&dir.join(SAVED_FILE)).ok()?;
    built.files.iter().all(|f| f.src.is_file()).then_some(built)
}

/// Takes the last build's generated files out of `dir`.
fn clear(dir: &Path) -> Result<()> {
    for ext in paks::EXTENSIONS {
        let path = dir.join(format!("{GENERATED}.{ext}"));
        if path.exists() {
            std::fs::remove_file(&path).map_err(io_err(&path))?;
        }
    }
    let saved = dir.join(SAVED_FILE);
    if saved.exists() {
        std::fs::remove_file(&saved).map_err(io_err(&saved))?;
    }
    Ok(())
}

/// The custom tracks for the SWOFTY menu, from each track addon's `track.json`.
fn tracks(on: &[OnAddon]) -> Vec<registry::Track> {
    #[derive(Deserialize)]
    struct TrackJson {
        slot: String,
        #[serde(default)]
        name: Option<String>,
        #[serde(default)]
        country: Option<String>,
    }
    on.iter()
        .filter(|a| a.has(Kind::Track))
        .filter_map(|a| {
            let t: TrackJson = crate::read_json(&a.dir.join("track.json")).ok()?;
            Some(registry::Track {
                addon: a.id.clone(),
                name: t.name.unwrap_or_else(|| a.name.clone()),
                country: t.country,
                slot: t.slot,
            })
        })
        .collect()
}
