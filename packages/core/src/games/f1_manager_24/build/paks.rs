//! The prebuilt containers of `pak` addons, placed as they are under names that keep the load order:
//! `zzzz_swofty_<n>_<id>_P.*`, with the set's place in the addon after the id when it has more than one. An addon
//! whose manifest lists `paks` mounts only the listed sets whose option values hold ([`OnAddon::mounted_sets`]).

use std::collections::BTreeMap;
use std::path::PathBuf;

use super::Placed;
use super::addons::{Kind, OnAddon};

/// The files of one container set.
pub const EXTENSIONS: &[&str] = &["pak", "utoc", "ucas"];

/// The id as a file name part: `_` would read as a chunk version before `_P` and move the set up the mount order.
fn name_part(id: &str) -> String {
    id.replace('_', "-")
}

type Sets = BTreeMap<String, Vec<(String, PathBuf)>>;

/// The container sets in `addon`'s `paks/` folder that it mounts, by name, with each file's extension and path.
fn sets_of(addon: &OnAddon) -> (Sets, Vec<String>) {
    let mut sets: Sets = BTreeMap::new();
    for (rel, src) in super::ui::files_under(&addon.dir.join("paks")) {
        if rel.contains('/') {
            continue;
        }
        let Some((stem, ext)) = rel.rsplit_once('.') else {
            continue;
        };
        let ext = ext.to_ascii_lowercase();
        if EXTENSIONS.contains(&ext.as_str()) {
            sets.entry(stem.to_owned()).or_default().push((ext, src));
        }
    }
    let mut lines = Vec::new();
    if let Some(chosen) = addon.mounted_sets() {
        sets.retain(|stem, _| chosen.contains(&stem.as_str()));
        for want in chosen.iter().filter(|c| !sets.contains_key(**c)) {
            lines.push(format!("{}: paks/{want} is not in the addon's folder", addon.id));
        }
    }
    (sets, lines)
}

/// The `.utoc` of each container set the addons in `on` mount, in load order.
pub fn containers(on: &[OnAddon]) -> Vec<PathBuf> {
    on.iter()
        .filter(|a| a.carries(Kind::Pak))
        .flat_map(|a| {
            sets_of(a)
                .0
                .into_values()
                .flatten()
                .filter(|(ext, _)| ext == "utoc")
                .map(|(_, src)| src)
        })
        .collect()
}

/// Each `pak` addon's container sets from its `paks/` folder, named for `~mods/`, in load order.
pub fn placed(on: &[OnAddon]) -> (Vec<Placed>, Vec<String>) {
    let mut out = Vec::new();
    let mut lines = Vec::new();
    for (n, addon) in on.iter().enumerate().filter(|(_, a)| a.carries(Kind::Pak)) {
        let (sets, missing) = sets_of(addon);
        lines.extend(missing);
        if sets.is_empty() {
            continue;
        }
        let several = sets.len() > 1;
        for (m, (stem, files)) in sets.into_iter().enumerate() {
            let base = match several {
                true => format!("zzzz_swofty_{}_{}_{}_P", n + 1, name_part(&addon.id), m + 1),
                false => format!("zzzz_swofty_{}_{}_P", n + 1, name_part(&addon.id)),
            };
            lines.push(format!("{}: paks/{stem} as {base}", addon.id));
            out.extend(files.into_iter().map(|(ext, src)| Placed {
                name: format!("{base}.{ext}"),
                src,
            }));
        }
    }
    (out, lines)
}
