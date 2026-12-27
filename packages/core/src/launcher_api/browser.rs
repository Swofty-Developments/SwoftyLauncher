//! Which installed add-ons may use friends: only the Addon Browser's own downloads, as they were installed.

use std::path::Path;

use crate::addons::files::{SinceInstall, since_install};
use crate::catalog::{self, Feed};
use crate::game::GameId;
use crate::games::f1_manager_24::addons::Store as ManagerStore;
use crate::manifest::AddonManifest;
use crate::online::multiplayer::matching::is_listed;
use crate::store::{Store, replaced};

/// Whether every installed copy of `id` is a download the Addon Browser lists, with the files it came with. The listing
/// is the one the launcher last saved, so this needs no network. It reads the add-on's files: keep it off the UI thread.
pub fn from_browser(root: &Path, id: &str) -> bool {
    if !crate::games::store::valid_id(id) {
        return false;
    }
    let copies: Vec<bool> = [f1_25(root, id), manager(root, id)]
        .into_iter()
        .flatten()
        .collect();
    !copies.is_empty() && copies.iter().all(|listed| *listed)
}

/// None when F1 25 has no such add-on.
fn f1_25(root: &Path, id: &str) -> Option<bool> {
    let store = Store::new(root);
    let dir = store.addon_dir(id);
    if !dir.is_dir() {
        return None;
    }
    let listed = AddonManifest::load(&dir).is_ok_and(|m| {
        m.id == id
            && catalog::cached(root)
                .is_some_and(|all| is_listed(&all, &m, catalog::installed_from(&store, &m).as_deref()))
    });
    Some(listed && since_install(&dir) == SinceInstall::Unchanged)
}

/// None when F1 Manager 2024 has no such add-on.
fn manager(root: &Path, id: &str) -> Option<bool> {
    let store = ManagerStore::new(root);
    let dir = store.addons_dir().join(id);
    let game = GameId::F1Manager24.id();
    let feed = Feed::game(game, store.catalog_path());
    dir.is_dir()
        .then(|| replaced::listed_again(root, game, id, &dir, &feed))
}
