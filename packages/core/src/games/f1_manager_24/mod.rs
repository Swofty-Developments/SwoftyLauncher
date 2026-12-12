//! F1 Manager 2024: found on Steam and the Epic Games Launcher, its own addon store under
//! `<data>/games/f1_manager_24/`, and Play that builds the addons on into the copy's `Content/Paks/~mods/`, where
//! they stay between sessions until a restore takes them out, then starts the game through Steam for a Steam copy.

pub mod addons;
pub mod applied;
pub mod build;
pub mod career;
pub mod manifest;
pub mod play;
pub mod saves;
pub mod tracks;
pub mod volta;

#[cfg(test)]
mod tests;

use std::path::{Path, PathBuf};

use super::detect::ByStores;
use super::store::Shelf;
use super::{Build, GameDef, How, Launch, Loader, Note, Setup, Started};
use crate::Result;

pub static DEF: GameDef = GameDef {
    info: &swofty_addon::game::F1_MANAGER_24,
    addon_kinds: &[],
    online: false,
    time_trial: false,
    levels: false,
    detect: &ByStores,
    build: Some(&Pipeline),
    loader: Some(&Gameface),
    launch: Some(&Play),
    addons: Some(&SHELF),
};

/// The game's own folder under the player's local app data, which holds its Unreal logs, crash reports and saves.
pub const SAVED_DIR: &str = "F1Manager24/Saved";

/// The game's own `Saved` folder for the copy in `game_dir`: under `%LOCALAPPDATA%` on Windows, and in the Proton
/// prefix of the copy's Steam library elsewhere.
pub fn saved_dir(game_dir: &Path) -> Option<PathBuf> {
    if cfg!(windows) {
        return std::env::var_os("LOCALAPPDATA").map(|d| PathBuf::from(d).join(SAVED_DIR));
    }
    let steamapps = game_dir.parent()?.parent()?;
    Some(
        steamapps
            .join("compatdata")
            .join(play::APP_ID.to_string())
            .join("pfx/drive_c/users/steamuser/AppData/Local")
            .join(SAVED_DIR),
    )
}

/// The F1 Manager 2024 addon store as the games seam offers it.
pub static SHELF: Shelf<manifest::Manifest> = Shelf::new();

/// The build of the addons on, in the data folder.
pub struct Pipeline;

impl Build for Pipeline {
    fn build(&self, root: &Path, game_dir: &Path) -> Result<Vec<String>> {
        let built = build::run(root, game_dir)?;
        let mut lines = built.lines;
        lines.extend(built.warnings.into_iter().map(|w| format!("warning: {w}")));
        lines.extend(
            built
                .files
                .iter()
                .map(|p| format!("built {} ({})", p.name, p.src.display())),
        );
        Ok(lines)
    }
}

/// The Swofty Core, a Coherent Gameface module the patched stock pages load.
pub struct Gameface;

impl Loader for Gameface {
    fn core_dir(&self) -> Option<PathBuf> {
        build::core_dir::find().map(|c| c.0)
    }
}

/// Applies the addons to the copy, where they stay, and starts the game through Steam for a Steam copy.
pub struct Play;

impl Launch for Play {
    fn start(&self, root: &Path, game_dir: &Path, how: How, note: Note<'_>) -> Result<Started> {
        play::start(root, game_dir, how, note)
    }

    fn tidy(&self, root: &Path) -> Vec<String> {
        play::tidy(root)
    }

    fn restore(&self, root: &Path) -> Result<Vec<String>> {
        play::restore(root)
    }

    fn made_setup(&self, root: &Path, game_dir: &Path) -> Option<Setup> {
        applied::Applied::read(&addons::Store::new(root))
            .filter(|a| a.game_dir == game_dir && !a.files.is_empty())
            .map(|a| Setup::KeptFiles { files: a.files.len() })
    }

    fn undo_setup(&self, root: &Path, _game_dir: &Path, note: Note<'_>) -> Result<()> {
        for line in play::restore(root)? {
            note(crate::platform::ClientNote::Log(line));
        }
        Ok(())
    }
}
