//! The F1 Manager 2024 addon store: `<data>/games/f1_manager_24/addons/<id>/`, the ones on in `enabled.json`, each
//! addon's option values in `addon-data/<id>/options.json`, through the games' shared [`crate::games::store`].

use std::path::Path;

use serde_json::{Map, Value};
use swofty_addon::game::{F1_MANAGER_24, GameInfo};

use super::build;
use super::manifest::Manifest;
use crate::Result;
use crate::games::Conflict;
use crate::games::store::{self, Shelved};
use crate::manifest::AddonManifest;

pub use super::build::addons::{GAME_DIR, OPTIONS_FILE};

pub type Stored = store::Stored<Manifest>;

/// The F1 Manager 2024 folder of the data folder.
pub type Store = store::Store<Manifest>;

impl Shelved for Manifest {
    const GAME: &'static GameInfo = &F1_MANAGER_24;

    fn load(dir: &Path) -> Result<Self> {
        Manifest::load(dir)
    }

    fn id(&self) -> &str {
        &self.id
    }

    fn name(&self) -> &str {
        &self.name
    }

    fn version(&self) -> &semver::Version {
        &self.version
    }

    fn icon(&self) -> Option<&str> {
        self.icon.as_deref()
    }

    fn missing(&self, dir: &Path) -> Vec<&str> {
        Manifest::missing(self, dir)
    }

    fn listing(&self) -> AddonManifest {
        Manifest::listing(self)
    }

    fn conflicts(dir: &Path) -> Vec<Conflict> {
        conflicts(&dir.join(build::BUILD_DIR).join(build::SAVED_FILE))
    }

    fn native(&self) -> Vec<String> {
        self.native.clone()
    }
}

/// The conflicts the build summary at `built` reports: between records, and between `ui` addons with a file at the
/// same path (registry `ui.file`).
pub fn conflicts(built: &Path) -> Vec<Conflict> {
    #[derive(serde::Deserialize)]
    struct Summary {
        #[serde(default)]
        conflicts: Vec<Conflict>,
    }
    crate::read_json::<Summary>(built)
        .map(|s| s.conflicts)
        .unwrap_or_default()
}

/// Every option's value for the addon `a`: the player's where set, the manifest's default otherwise.
pub fn options(store: &Store, a: &Stored) -> Map<String, Value> {
    let mut values: Map<String, Value> = a
        .manifest
        .options
        .iter()
        .map(|o| (o.id.clone(), o.default.clone()))
        .collect();
    let set = store.addon_data_dir(&a.manifest.id).join(OPTIONS_FILE);
    if let Ok(Value::Object(player)) = crate::read_json::<Value>(&set) {
        values.extend(player);
    }
    values
}

/// What the files Play places are made from, as one line: the copy and the folder `dir` they go in, the player's
/// picks, the addons on in load order with their versions, the time their manifests and option values last changed,
/// and the launcher. Apply compares it with the
/// one it last applied to see whether the addons changed.
pub fn inputs(store: &Store, game_dir: &Path, dir: &Path, launcher: &str) -> String {
    let changed = |p: &Path| {
        std::fs::metadata(p)
            .and_then(|m| m.modified())
            .ok()
            .and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok())
            .map_or(0, |d| d.as_nanos())
    };
    let mut parts = vec![
        format!("launcher {launcher}"),
        format!("copy {}", game_dir.display()),
        format!("picks {}", changed(&store.picks_path())),
        format!("into {}", dir.display()),
    ];
    for a in store.on() {
        let id = &a.manifest.id;
        parts.push(format!(
            "{id} {} {} {}",
            a.manifest.version,
            changed(&a.dir.join(crate::manifest::MANIFEST_FILE)),
            changed(&store.addon_data_dir(id).join(OPTIONS_FILE)),
        ));
    }
    crate::game_folder::baseline::sha256_bytes(parts.join("\n").as_bytes())
}
