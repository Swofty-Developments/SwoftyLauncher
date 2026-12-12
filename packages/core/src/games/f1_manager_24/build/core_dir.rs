//! Where the Swofty Core for F1 Manager 2024 is: `games/f1_manager_24/core/` in a source checkout, copied to
//! `cores/f1_manager_24/` in the release bundle. Its files go in the game under `/Game/UIGameface/swofty/`.

use std::path::{Path, PathBuf};

use serde::Deserialize;

use crate::games::core_dir::under;
use crate::{Error, Result};

pub const ENV: &str = "SWOFTY_F1M_CORE_DIR";
/// Beside the launcher's `bin/` folder in the release bundle.
pub const BUNDLED: &str = "cores/f1_manager_24";
/// In a source checkout, found walking up from the running exe.
pub const CHECKOUT: &str = "games/f1_manager_24/core";
/// The module the stock pages require, `swofty/core`.
pub const ENTRY: &str = "core.js";

/// The versions in the core's `core.json`.
#[derive(Debug, Clone, Default, PartialEq, Eq, Deserialize)]
pub struct Versions {
    #[serde(default)]
    pub core: Option<String>,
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
/// folder, then [`CHECKOUT`] in a folder above the exe.
pub fn find_for(env: Option<PathBuf>, exe: Option<&Path>) -> Option<CoreDir> {
    crate::games::core_dir::find_for(BUNDLED, CHECKOUT, env, exe, CoreDir::holds_core).map(CoreDir)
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
