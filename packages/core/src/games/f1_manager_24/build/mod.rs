//! The build a Play places, made by the build lane's pipeline; until it lands, each `pak` addon's own containers
//! under names that keep the load order.

use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};

use crate::Result;

/// One file Play puts in `Content/Paks/~mods/`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct Placed {
    /// Its name in `~mods/`.
    pub name: String,
    pub src: PathBuf,
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize)]
pub struct Built {
    /// The inputs' hash.
    pub hash: String,
    pub files: Vec<Placed>,
    /// What the build holds, for the log.
    pub lines: Vec<String>,
    /// What was left out, and why.
    pub warnings: Vec<String>,
}

/// The build for the copy in `game_dir` with the addons on in the data folder `root`.
pub fn run(root: &Path, _game_dir: &Path) -> Result<Built> {
    let store = super::addons::Store::new(root);
    let mut built = Built::default();
    for (n, a) in store.on().iter().enumerate() {
        if !a.manifest.kinds().0.contains(&super::manifest::Kind::Pak) {
            continue;
        }
        let mut files: Vec<PathBuf> = std::fs::read_dir(a.dir.join("paks"))
            .into_iter()
            .flatten()
            .flatten()
            .map(|e| e.path())
            .filter(|p| p.is_file())
            .collect();
        files.sort();
        for src in files {
            let name = src.file_name().unwrap_or_default().to_string_lossy();
            built.files.push(Placed {
                name: format!("zzzz_swofty_{}_{}_{name}", n + 1, a.manifest.id),
                src: src.clone(),
            });
        }
        built
            .lines
            .push(format!("{} {}: its paks", a.manifest.id, a.manifest.version));
    }
    Ok(built)
}

pub mod core_dir {
    //! Where the Swofty Core for F1 Manager 2024 is: the folder [`ENV`] names, `cores/f1_manager_24/` beside the
    //! launcher's `bin/` folder in the release bundle, or `games/f1_manager_24/core/` above the exe in a checkout.

    use std::path::{Path, PathBuf};

    pub const ENV: &str = "SWOFTY_F1M_CORE_DIR";
    pub const BUNDLED: &str = "cores/f1_manager_24";
    pub const CHECKOUT: &str = "games/f1_manager_24/core";
    pub const ENTRY: &str = "core.js";

    #[derive(Debug, Clone, PartialEq, Eq)]
    pub struct CoreDir(pub PathBuf);

    impl CoreDir {
        pub fn holds_core(dir: &Path) -> bool {
            dir.join(ENTRY).is_file()
        }
    }

    /// The core for this launcher.
    pub fn find() -> Option<CoreDir> {
        if let Some(dir) = std::env::var_os(ENV).filter(|d| !d.is_empty()) {
            return Some(CoreDir(PathBuf::from(dir)));
        }
        let exe = std::env::current_exe().ok()?;
        let exe_dir = exe.parent()?;
        let bundle = exe_dir
            .ancestors()
            .find(|d| d.file_name().is_some_and(|n| n == "bin"))
            .and_then(Path::parent)
            .unwrap_or(exe_dir);
        std::iter::once(bundle.join(BUNDLED))
            .chain(exe_dir.ancestors().map(|d| d.join(CHECKOUT)))
            .find(|d| CoreDir::holds_core(d))
            .map(CoreDir)
    }
}
