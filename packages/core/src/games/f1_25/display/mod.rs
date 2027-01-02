//! The steering wheel LCD: the `car.display` op's layout and picture written into the two archives that hold the
//! stock LCD. The op takes no car, since the LCD is one screen the stock template shares by every car.
//!
//! The stock scene grows a group of live text and bar nodes over the picture; the picture carries the background,
//! the boxes, the bar tracks and the static words. The stock LCD geometry is cleared and the stock texts hidden, so
//! the screen shows only what the layout says. Only the last `car.display` in load order is built.

mod art;
#[cfg(test)]
mod build_tests;
pub mod layout;
mod pages;
mod scene;

use std::collections::{BTreeMap, BTreeSet};
use std::path::PathBuf;

use swofty_addon::asset::{AssetOp, Op, Origin, Root, Source};
use swofty_addon::ops::ErpOp;

pub use self::layout::{Align, Display, Element, Kind, Read};
use crate::{Error, Result};

/// The archives that hold the stock LCD, each a copy of the same resources.
pub const ERPS: [&str; 2] = [
    "2025_asset_groups/ui_package/flow_race_assets_f1.erp",
    "2025_asset_groups/ui_package/flow_options.erp",
];

/// The cache folder under each addon's cache root the op writes its resources to.
pub const CACHE: &str = "display";

/// One `car.display` op as the build reads it: its origin, its layout, and its pictures. A version 1 op names one
/// picture; a version 2 op names its pictures by the names the layout gives its pages.
#[derive(Debug, Clone)]
pub struct Input {
    pub origin: Origin,
    pub layout: Source,
    pub picture: Option<Source>,
    pub pictures: Option<BTreeMap<String, Source>>,
}

/// The ERP ops that put the display in both archives, and the warnings of what was skipped. `load` gives an
/// op's source bytes; `base` gives the archive each op starts from, and `cache` the cache root of an addon.
pub fn ops(
    inputs: &[Input],
    load: &dyn Fn(&Origin, &Source) -> Result<Vec<u8>>,
    base: &dyn Fn(&str) -> PathBuf,
    cache: &dyn Fn(&str) -> PathBuf,
) -> Result<(Vec<Op>, Vec<String>)> {
    let mut warnings = Vec::new();
    let Some(last) = inputs.last() else {
        return Ok((Vec::new(), warnings));
    };
    for earlier in &inputs[..inputs.len() - 1] {
        warnings.push(format!(
            "{}: its car.display is replaced by a later car.display in load order",
            earlier.origin.addon
        ));
    }
    let origin = last.origin.clone();
    let text = load(&origin, &last.layout)?;
    let text = String::from_utf8(text).map_err(|e| Error::Other(format!("display layout: {e}")))?;
    let scene_archive = base(ERPS[0]);
    let stock = |resource: &str| -> Result<Vec<Vec<u8>>> { art::read_fragments(&scene_archive, resource) };
    let built = match layout::read_any(&text).map_err(|e| Error::Other(format!("display layout: {e}")))? {
        layout::Layout::One(parsed) => {
            warnings.extend(parsed.warnings.iter().map(|w| format!("{}: {w}", origin.addon)));
            if last.pictures.is_some() {
                return Err(Error::Other(
                    "display layout: a version 1 layout takes one picture, not pictures".to_owned(),
                ));
            }
            let picture = match &last.picture {
                Some(p) => Some(load(&origin, p)?),
                None => None,
            };
            scene::build(&parsed.display, picture.as_deref(), &stock, &mut warnings)?
        }
        layout::Layout::Screens(screens) => {
            warnings.extend(screens.warnings.iter().map(|w| format!("{}: {w}", origin.addon)));
            if last.picture.is_some() {
                return Err(Error::Other(
                    "display layout: a version 2 layout takes pictures, not one picture".to_owned(),
                ));
            }
            let Some(named) = &last.pictures else {
                return Err(Error::Other(
                    "display layout: a version 2 layout needs its pictures in the op's pictures".to_owned(),
                ));
            };
            let pictures = page_pictures(&screens, named, &origin, load, &mut warnings)?;
            pages::build(&screens, &pictures, &stock, &mut warnings)?
        }
    };
    let out = emit(&built, &origin, cache)?;
    Ok((out, warnings))
}

/// Each page's picture bytes, in page order: a page names its picture, and the op's `pictures` gives the file.
fn page_pictures(
    screens: &layout::Screens,
    named: &BTreeMap<String, Source>,
    origin: &Origin,
    load: &dyn Fn(&Origin, &Source) -> Result<Vec<u8>>,
    warnings: &mut Vec<String>,
) -> Result<Vec<Option<Vec<u8>>>> {
    let mut used = BTreeSet::new();
    let mut out = Vec::with_capacity(screens.pages.len());
    for page in &screens.pages {
        let Some(name) = &page.picture else {
            out.push(None);
            continue;
        };
        let src = named.get(name).ok_or_else(|| {
            Error::Other(format!(
                "{}: its picture {name:?} is not in the op's pictures",
                page.label
            ))
        })?;
        used.insert(name.clone());
        out.push(Some(load(origin, src)?));
    }
    for name in named.keys().filter(|n| !used.contains(*n)) {
        warnings.push(format!(
            "{}: picture {name:?} is on no page, skipped",
            origin.addon
        ));
    }
    Ok(out)
}

/// Writes the built files into the addon's cache and returns the ERP ops that put them in both archives.
fn emit(built: &scene::Built, origin: &Origin, cache: &dyn Fn(&str) -> PathBuf) -> Result<Vec<Op>> {
    let dir = cache(&origin.addon).join(CACHE);
    std::fs::create_dir_all(&dir).map_err(|e| Error::Io {
        path: dir.clone(),
        source: e,
    })?;
    for (file, bytes) in &built.files {
        let p = dir.join(file);
        std::fs::write(&p, bytes).map_err(|e| Error::Io { path: p, source: e })?;
    }
    let src = |name: &str| Source {
        root: Root::Cache,
        path: format!("{CACHE}/{name}"),
    };
    let mut out = Vec::new();
    for erp in ERPS {
        for (resource, file) in &built.replaces {
            out.push(Op {
                op: AssetOp::Erp(ErpOp::ReplaceResource {
                    erp: erp.to_owned(),
                    resource: resource.clone(),
                    fragment: 0,
                    source: src(file),
                }),
                origin: origin.clone(),
            });
        }
        for (resource, kind, files) in &built.adds {
            out.push(Op {
                op: AssetOp::Erp(ErpOp::AddResource {
                    erp: erp.to_owned(),
                    resource: resource.clone(),
                    kind: (*kind).to_owned(),
                    sources: files.iter().map(|f| src(f)).collect(),
                }),
                origin: origin.clone(),
            });
        }
    }
    Ok(out)
}

/// Whether `op` changes one of the resources the display is built from, in either archive. The display takes them from
/// the game, so an earlier change to them is lost; a later one that puts a whole resource there takes the display away.
pub fn clash(op: &ErpOp, later: bool) -> bool {
    let (erp, resource) = match op {
        ErpOp::ReplaceResource { erp, resource, .. } | ErpOp::RemoveResource { erp, resource } => {
            (erp, resource)
        }
        ErpOp::PutResource {
            erp,
            resource,
            rename,
            ..
        }
        | ErpOp::CopyResource {
            erp,
            resource,
            rename,
            ..
        } => (erp, rename.as_ref().unwrap_or(resource)),
        ErpOp::PatchPkg { erp, resource, .. } if !later => (erp, resource),
        _ => return false,
    };
    ERPS.iter().any(|e| e.eq_ignore_ascii_case(erp))
        && [art::SCENE, art::ACST, scene::TEMPLATE].contains(&resource.as_str())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_change_to_the_screens_own_resources_clashes() {
        let replace = |erp: &str, resource: &str| ErpOp::ReplaceResource {
            erp: erp.to_owned(),
            resource: resource.to_owned(),
            fragment: 0,
            source: Source::addon("x.bin"),
        };
        assert!(clash(&replace(ERPS[1], scene::TEMPLATE), false));
        assert!(clash(&replace(ERPS[0], art::SCENE), true));
        assert!(!clash(
            &replace(ERPS[0], "eaid://ui_package/templates/other.ui"),
            false
        ));
        assert!(!clash(
            &replace("2025_asset_groups/ui_package/other.erp", art::SCENE),
            false
        ));
        let patch = ErpOp::PatchPkg {
            erp: ERPS[0].to_owned(),
            resource: scene::TEMPLATE.to_owned(),
            fragment: 0,
            edits: Vec::new(),
        };
        assert!(clash(&patch, false) && !clash(&patch, true));
    }
}
