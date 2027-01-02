//! Resource overlay archives: whether a resource keeps its stock layout, and which resources share an archive.

use std::collections::{BTreeMap, HashMap};
use std::path::{Path, PathBuf};

use swofty_formats::erp::{Erp, ErpFile, Resource};
use swofty_formats::texture::side_file;

use crate::erp::Resized;
use crate::{Error, Result};

const SWITCH: &str = "SWOFTY_RUNTIME_RESIZED";

/// Which sizes a resource an overlay archive replaces may have.
#[derive(Debug, Default, Clone, Copy, PartialEq, Eq)]
pub enum Sizes {
    #[default]
    Any,
    /// Only the size of the stock entry; the archive of any other is rewritten whole.
    Stock,
}

impl Sizes {
    /// Any size, unless `SWOFTY_RUNTIME_RESIZED` is `0` in the game's environment, where `launch.env` in config.json
    /// overrides the launcher's own environment.
    pub fn wanted(launch_env: &BTreeMap<String, String>) -> Self {
        Self::asked(launch_env, std::env::var(SWITCH).ok().as_deref())
    }

    pub(super) fn asked(launch_env: &BTreeMap<String, String>, own: Option<&str>) -> Self {
        match launch_env.get(SWITCH).map(String::as_str).or(own) {
            Some(v) if v.trim() == "0" => Self::Stock,
            _ => Self::Any,
        }
    }
}

/// What an overlay archive that loads as it is holds.
#[derive(Debug, PartialEq)]
pub struct Fits {
    /// How many resources it has.
    pub resources: usize,
    /// Its resources of another size than the target's stock entry, by target.
    pub resized: Vec<Resized>,
}

// Whether an overlay archive loads as it is over each target: no resource in it may
// change a target's stock layout. Ok with what it holds, or why not.
pub fn overlay_fits(
    path: &Path,
    targets: &[String],
    base: &dyn Fn(&str) -> PathBuf,
    sizes: Sizes,
) -> Result<std::result::Result<Fits, String>> {
    let open = |p: &Path| ErpFile::open(p).map_err(Error::Formats);
    let overlay = open(path)?;
    let mut resized = Vec::new();
    for target in targets {
        let stock = open(&base(target))?;
        for res in &overlay.erp.resources {
            if let Some(why) = layout_change(target, res, &stock.erp, sizes) {
                return Ok(Err(format!("{} in {target}: {why}", res.name)));
            }
        }
        resized.extend(Resized::of(target, &overlay.erp.resources, |r| {
            size_change(r, &stock.erp)
        }));
        let find = |name: &str| -> Result<Option<Resource>> {
            for file in [&overlay, &stock] {
                if let Some(r) = file.erp.resources.iter().find(|r| r.name == name) {
                    return Ok(Some(file.load(r)?));
                }
            }
            Ok(None)
        };
        for res in &overlay.erp.resources {
            let view = match res.name.strip_suffix(".image") {
                Some(v) if v.ends_with(".texarray") => v,
                _ if res.name.ends_with(".texarray") => res.name.as_str(),
                _ => continue,
            };
            let (Some(v), Some(i)) = (find(view)?, find(&format!("{view}.image"))?) else {
                continue;
            };
            if let Some((said, has)) = crate::erp::view_mismatch(&v, &i)? {
                return Ok(Err(format!(
                    "{view} in {target}: its view says {said} slices, the image has {has}"
                )));
            }
        }
    }
    Ok(Ok(Fits {
        resources: overlay.erp.resources.len(),
        resized,
    }))
}

pub(super) fn same_copy(a: &Resource, b: &Resource) -> bool {
    a.kind == b.kind
        && a.unk == b.unk
        && a.fragments.len() == b.fragments.len()
        && a.fragments.iter().zip(&b.fragments).all(|(x, y)| {
            x.name == y.name
                && x.flags == y.flags
                && x.size == y.size
                && x.compression == y.compression
                && x.raw() == y.raw()
                && x.pending() == y.pending()
        })
}

pub(super) type WrittenRes<'r> = (&'r str, &'r Resource, &'r Erp, &'r str);

// The part of its origin's overlay each archive reads, by origin and archive. An
// archive joins the first part where every resource the origin wrote in it is the
// same copy the part already holds under that name, and starts a part otherwise:
// an overlay archive holds one copy of a resource for all its targets.
pub(super) fn parts_of<'r>(written: &[WrittenRes<'r>]) -> HashMap<(&'r str, &'r str), usize> {
    let mut groups: BTreeMap<(&str, &str), Vec<&Resource>> = BTreeMap::new();
    for &(erp, res, _, origin) in written {
        groups.entry((origin, erp)).or_default().push(res);
    }
    let mut held: HashMap<&str, Vec<HashMap<&str, &Resource>>> = HashMap::new();
    let mut parts = HashMap::new();
    for ((origin, erp), copies) in groups {
        let bins = held.entry(origin).or_default();
        let at = bins
            .iter()
            .position(|bin| {
                copies
                    .iter()
                    .all(|r| bin.get(r.name.as_str()).is_none_or(|held| same_copy(held, r)))
            })
            .unwrap_or(bins.len());
        if at == bins.len() {
            bins.push(HashMap::new());
        }
        for r in copies {
            bins[at].insert(r.name.as_str(), r);
        }
        parts.insert((origin, erp), at);
    }
    parts
}

pub(super) fn argument_len(erp: &Erp) -> usize {
    if erp.version >= 4 { 6 } else { 4 }
}

pub(crate) fn foreign_argument(res: &Resource, erp: &Erp) -> bool {
    res.unk.len() != argument_len(erp)
}

/// Whether a resource of another size in the archive `rel` still has the archive rewritten whole. Resources an overlay
/// archive added to a pit stop scene's archive once left every team's crew off the wheels, and the cause is not known,
/// so an edited scene there stays in the game file.
fn sizes_stay(rel: &str) -> bool {
    rel.to_ascii_lowercase().contains("scenes/pitstops/")
}

/// Whether `res` is a texture with mip levels in a loose `.mipmaps` file, which goes in the game folder whichever way
/// the texture reaches the game.
fn has_loose_mips(res: &Resource) -> bool {
    let side = || side_file(res).ok().flatten();
    res.kind() == "GfxSurfaceRes" && side().is_some_and(|s| !s.levels.is_empty())
}

/// Why `res` cannot replace the entry of its name in the stock archive `rel`, `erp`, from an overlay archive. Its size
/// may differ unless `sizes` is [`Sizes::Stock`]: the game takes a resource's fragments from the first archive that has its name, finds it by that name
/// in the archives after it, and steps over their copies. A texture with loose mips stays in the game file: if the
/// loader can't register the overlay, the game would read the new `.mipmaps` file by the stock header.
pub(crate) fn layout_change(rel: &str, res: &Resource, erp: &Erp, sizes: Sizes) -> Option<String> {
    let arg = argument_len(erp);
    if res.unk.len() != arg {
        return Some(format!(
            "it has {} argument byte(s), a version {} archive uses {arg}",
            res.unk.len(),
            erp.version
        ));
    }
    let stock = erp.resources.iter().find(|s| s.name == res.name)?;
    if stock.kind != res.kind {
        return Some(format!(
            "type {} differs from the stock {}",
            res.kind(),
            stock.kind()
        ));
    }
    if stock.unk != res.unk {
        return Some("its create argument differs from the stock one".into());
    }
    if stock.fragments.len() != res.fragments.len() {
        return Some(format!(
            "it has {} fragment(s), the stock entry {}",
            res.fragments.len(),
            stock.fragments.len()
        ));
    }
    for (i, (f, s)) in res.fragments.iter().zip(&stock.fragments).enumerate() {
        if f.name != s.name || f.flags != s.flags {
            return Some(format!(
                "fragment {i} is '{}' flags {:#x}, the stock one '{}' flags {:#x}",
                f.name(),
                f.flags,
                s.name(),
                s.flags
            ));
        }
    }
    let why = size_change(res, erp)?;
    let rule = match sizes {
        _ if sizes_stay(rel) => "a pit stop scene keeps its stock sizes in game",
        Sizes::Stock => "SWOFTY_RUNTIME_RESIZED=0 builds resized resources into the game files",
        Sizes::Any if has_loose_mips(res) => "a texture with a .mipmaps file keeps its stock sizes in game",
        Sizes::Any => return None,
    };
    Some(format!("{why}; {rule}"))
}

/// The first fragment of `res` that has another size than in the entry of its name in the stock archive `erp`.
pub(crate) fn size_change(res: &Resource, erp: &Erp) -> Option<String> {
    let stock = erp.resources.iter().find(|s| s.name == res.name)?;
    let mut pairs = res.fragments.iter().zip(&stock.fragments).enumerate();
    pairs
        .find(|(_, (f, s))| f.size != s.size)
        .map(|(i, (f, s))| format!("fragment {i} is {} bytes, the stock one {}", f.size, s.size))
}
