//! Where Swofty Std for F1 Manager 2024 is: `games/f1_manager_24/std/` (or the older `core/`) in a source checkout,
//! copied to `cores/f1_manager_24/` in the release bundle. Its files go in the game under `/Game/UIGameface/swofty/`;
//! its `schemas/` folder holds the registries' schemas the build checks records against.

use std::path::{Path, PathBuf};

use serde::Deserialize;

use crate::games::core_dir::under;
use crate::{Error, Result};

pub const ENV: &str = "SWOFTY_F1M_CORE_DIR";
/// Beside the launcher's `bin/` folder in the release bundle.
pub const BUNDLED: &str = "cores/f1_manager_24";
/// In a source checkout, found walking up from the running exe.
pub const CHECKOUT: &str = "games/f1_manager_24/std";
/// The checkout folder before the std lib.
pub const OLD_CHECKOUT: &str = "games/f1_manager_24/core";
/// The registries' schemas, in the std lib's folder.
pub const SCHEMAS: &str = "schemas";
/// The module the stock pages require, `swofty/core`.
pub const ENTRY: &str = "core.js";

/// The versions in the core's `core.json`.
#[derive(Debug, Clone, Default, PartialEq, Eq, Deserialize)]
pub struct Versions {
    #[serde(default)]
    pub core: Option<String>,
    #[serde(default)]
    pub std: Option<String>,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct CoreDir(pub PathBuf);

impl CoreDir {
    pub fn versions(&self) -> Versions {
        crate::read_json(&self.0.join("core.json")).unwrap_or_default()
    }

    /// A folder holds the core when it has the entry module.
    pub fn holds_core(dir: &Path) -> bool {
        under(dir, ENTRY).is_file()
    }
}

/// The core for the launcher whose exe is `exe`, first match wins: [`ENV`], [`BUNDLED`] beside the exe's `bin/`
/// folder, then [`CHECKOUT`] or [`OLD_CHECKOUT`] in a folder above the exe.
pub fn find_for(env: Option<PathBuf>, exe: Option<&Path>) -> Option<CoreDir> {
    let find =
        |checkout| crate::games::core_dir::find_for(BUNDLED, checkout, env.clone(), exe, CoreDir::holds_core);
    find(CHECKOUT).or_else(|| find(OLD_CHECKOUT)).map(CoreDir)
}

/// The registries' schemas for the launcher whose exe is `exe`: the core's `schemas/` folder, else the checkout's
/// [`CHECKOUT`]`/schemas` above the exe.
pub fn schemas_for(core: Option<&CoreDir>, exe: Option<&Path>) -> Option<PathBuf> {
    core.map(|c| c.0.join(SCHEMAS))
        .filter(|d| d.is_dir())
        .or_else(|| {
            let bundled = format!("{BUNDLED}/{SCHEMAS}");
            let checkout = format!("{CHECKOUT}/{SCHEMAS}");
            crate::games::core_dir::find_for(&bundled, &checkout, None, exe, Path::is_dir)
        })
}

/// The core for this launcher.
pub fn find() -> Option<CoreDir> {
    let exe = std::env::current_exe().ok();
    find_for(std::env::var_os(ENV).map(PathBuf::from), exe.as_deref())
}

/// [`find`], or why a build can't put the core in the game.
pub fn require() -> Result<CoreDir> {
    let core = find().ok_or_else(|| {
        Error::Other(format!(
            "the Swofty Core for F1 Manager 2024 is not installed with this launcher ({BUNDLED} is missing); set {ENV} to its folder"
        ))
    })?;
    if !CoreDir::holds_core(&core.0) {
        return Err(Error::Other(format!(
            "{} has no {ENTRY}; it is not a Swofty Core for F1 Manager 2024 folder",
            core.0.display()
        )));
    }
    Ok(core)
}
