//! The prebuilt containers of `pak` addons, placed as they are under names that keep the load order:
//! `zzzz_swofty_<n>_<id>_P.*`, with the set's place in the addon after the id when it has more than one.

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

/// Each `pak` addon's container sets from its `paks/` folder, named for `~mods/`, in load order.
pub fn placed(on: &[OnAddon]) -> (Vec<Placed>, Vec<String>) {
    let mut out = Vec::new();
    let mut lines = Vec::new();
    for (n, addon) in on.iter().enumerate().filter(|(_, a)| a.carries(Kind::Pak)) {
        let mut sets: BTreeMap<String, Vec<(String, PathBuf)>> = BTreeMap::new();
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
