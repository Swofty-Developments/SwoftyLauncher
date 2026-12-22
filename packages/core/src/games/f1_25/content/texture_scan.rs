use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use std::time::UNIX_EPOCH;

use serde::{Deserialize, Serialize};
use swofty_formats::erp::ErpFile;

use super::texture_check::shortfall;
use crate::games::ShortTexture;
use crate::store::Store;

const CACHE: &str = "texture-sizes.json";
const RULE: u32 = 1;

#[derive(Default, Serialize, Deserialize)]
struct Cache {
    rule: u32,
    files: BTreeMap<String, Seen>,
}

#[derive(Clone, Serialize, Deserialize)]
struct Seen {
    len: u64,
    modified: u128,
    short: Vec<(String, u64, u64)>,
}

/// The textures in the archives `addons` supply that hold fewer bytes than their headers need. An archive is
/// read again only once its size or time changes. A file that cannot be read is skipped: the build reports it.
pub fn short_textures(store: &Store, addons: &[String]) -> Vec<ShortTexture> {
    let at = store.root.join("cache").join(CACHE);
    let mut cache: Cache = std::fs::read(&at)
        .ok()
        .and_then(|bytes| serde_json::from_slice(&bytes).ok())
        .filter(|cache: &Cache| cache.rule == RULE)
        .unwrap_or_default();
    cache.rule = RULE;
    let mut changed = false;
    let mut out = Vec::new();
    for id in addons {
        let roots = [
            store.addon_dir(id),
            store.addon_data_dir(id),
            store.root.join("addon-storage").join(id),
            store.addon_cache_dir(id),
        ];
        for root in &roots {
            let mut archives = Vec::new();
            find(root, &mut archives);
            archives.sort();
            for (path, len, modified) in archives {
                let key = path.to_string_lossy().into_owned();
                let seen = match cache.files.get(&key) {
                    Some(seen) if seen.len == len && seen.modified == modified => seen.clone(),
                    _ => {
                        let seen = Seen {
                            len,
                            modified,
                            short: read(&path, root),
                        };
                        changed = true;
                        cache.files.insert(key, seen.clone());
                        seen
                    }
                };
                let file = path.strip_prefix(root).unwrap_or(&path);
                let file = file.to_string_lossy().replace('\\', "/");
                out.extend(seen.short.into_iter().map(|(texture, have, need)| ShortTexture {
                    addon: id.clone(),
                    file: file.clone(),
                    texture,
                    have,
                    need,
                }));
            }
        }
    }
    if changed
        && let Ok(bytes) = serde_json::to_vec(&cache)
        && std::fs::create_dir_all(store.root.join("cache")).is_ok()
    {
        std::fs::write(&at, bytes).ok();
    }
    out
}

fn find(dir: &Path, out: &mut Vec<(PathBuf, u64, u128)>) {
    let Ok(entries) = std::fs::read_dir(dir) else {
        return;
    };
    for entry in entries.flatten() {
        let Ok(kind) = entry.file_type() else {
            continue;
        };
        let path = entry.path();
        if kind.is_dir() {
            find(&path, out);
        } else if path.extension().is_some_and(|x| x.eq_ignore_ascii_case("erp"))
            && let Ok(meta) = entry.metadata()
        {
            let modified = meta
                .modified()
                .ok()
                .and_then(|t| t.duration_since(UNIX_EPOCH).ok())
                .map_or(0, |d| d.as_nanos());
            out.push((path, meta.len(), modified));
        }
    }
}

fn read(path: &Path, root: &Path) -> Vec<(String, u64, u64)> {
    let Ok(file) = ErpFile::open(path) else {
        return Vec::new();
    };
    let Ok(mut data) = std::fs::File::open(path) else {
        return Vec::new();
    };
    let len = data.metadata().map_or(0, |m| m.len());
    let beside = path.parent().unwrap_or(root);
    let side_len = |rel: &str| {
        [root, beside]
            .iter()
            .find_map(|dir| std::fs::metadata(dir.join(rel)).ok().map(|m| m.len()))
    };
    let mut out = Vec::new();
    for res in file.erp.resources.iter().filter(|r| r.kind() == "GfxSurfaceRes") {
        let (Ok(head), Some(pixels)) = (file.fragment_data(&mut data, res, 0), res.fragments.get(1)) else {
            continue;
        };
        let stored = pixels.packed().unwrap_or(0);
        let left = len.saturating_sub(file.data_off.saturating_add(pixels.offset));
        if left < stored {
            out.push((res.name.clone(), left, stored));
            continue;
        }
        let descriptor = file.fragment_data(&mut data, res, 2).ok();
        if let Some((have, need)) = shortfall(&head, pixels.size, descriptor.as_deref(), &side_len) {
            out.push((res.name.clone(), have, need));
        }
    }
    out
}

#[cfg(test)]
mod tests;
