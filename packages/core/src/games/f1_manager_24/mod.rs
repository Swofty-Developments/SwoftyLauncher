//! F1 Manager 2024: found on Steam and the Epic Games Launcher. Its addons, build, Play and restore arrive in
//! the modules under this one.

pub mod career;
pub mod saves;
#[cfg(test)]
mod tests;

use super::GameDef;
use super::detect::ByStores;

pub static DEF: GameDef = GameDef {
    info: &swofty_addon::game::F1_MANAGER_24,
    addon_kinds: &[],
    online: false,
    time_trial: false,
    levels: false,
    detect: &ByStores,
    build: None,
    loader: None,
    launch: None,
    addons: None,
};
