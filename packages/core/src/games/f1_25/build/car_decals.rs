//! The car texture of each decal set the addons add, laid out as the game's own sets have theirs: an archive
//! holding that texture alone, in an asset group named after it. The game asks for the group when it bakes a
//! sticker on a car, and without it the screen that waits for the car never finishes loading. An addon's car
//! textures are merged into the decal shader archives, which gives them no group.

use std::collections::{BTreeMap, BTreeSet};
use std::path::PathBuf;

use swofty_formats::erp::{Erp, ErpFile, Resource};
use swofty_formats::gvdb::Gvdb;

use super::Built;
use crate::content::runtime_assets::{Group, Runtime};
use crate::{Result, io_err};

const SETS: &str = "customisation.custom_decal_sets.decal_sets";
const GROUPS: &str = "asset_groups/ego_package/decals";
const ARCHIVES: &str = "2025_asset_groups/ego_package/decals";
const TEXTURES: &str = "eaid://ego_package/decals/textures";
const TEMPLATE: &str = "asset_groups/ego_package/decals/avolo_p_da.assetgroup";
const SHADERS: [&str; 2] = [
    "shader_package_2025/customisation_decals.nefx2.sm51.erp",
    "shader_package_2025/customisation_decals.nefx2.sm51_amd.erp",
];

/// A car texture the game has no group for, and the addon whose decal set names it.
#[derive(Debug, Clone, PartialEq, Eq)]
pub(super) struct CarDecal {
    pub texture: String,
    pub addon: String,
}

/// The textures decal sets name that no set of the game's own database does.
pub(super) fn added(db: &Gvdb, shipped: &Gvdb, copies: &[crate::dbedit::deps::Copy]) -> Vec<CarDecal> {
    let sets = |d: &Gvdb| -> Vec<(String, String)> {
        (0..d.instance_count(SETS, "DecalSet").unwrap_or(0))
            .filter_map(|i| {
                let row = format!("{SETS}.DecalSet_{i}");
                let texture = d
                    .get_text(&format!("{row}.texture_name"))?
                    .trim()
                    .to_ascii_lowercase();
                let named = !texture.is_empty()
                    && texture
                        .bytes()
                        .all(|b| b.is_ascii_alphanumeric() || b == b'_' || b == b'-');
                named.then_some((row, texture))
            })
            .collect()
    };
    let stock: BTreeSet<String> = sets(shipped).into_iter().map(|(_, t)| t).collect();
    let mut out = BTreeMap::new();
    for (row, texture) in sets(db) {
        if !stock.contains(&texture) {
            let addon = copies
                .iter()
                .find(|c| c.row == row)
                .map_or("an addon", |c| c.addon.as_str());
            out.entry(texture).or_insert_with(|| addon.to_owned());
        }
    }
    out.into_iter()
        .map(|(texture, addon)| CarDecal { texture, addon })
        .collect()
}

fn planned(built: &Built, rel: &str) -> Option<PathBuf> {
    built
        .plan
        .data
        .iter()
        .chain(&built.plan.added)
        .find(|(k, _)| k.eq_ignore_ascii_case(rel))
        .map(|(_, src)| src.clone())
}

fn pair<'a>(file: &'a ErpFile, texture: &str) -> Option<[&'a Resource; 2]> {
    let uri = format!("{TEXTURES}/{texture}.tif");
    let find = |name: &str| {
        file.erp
            .resources
            .iter()
            .find(|r| r.name.eq_ignore_ascii_case(name))
    };
    Some([find(&uri)?, find(&format!("{uri}.image"))?])
}

/// Writes each car texture the build merged into the decal shader archives to an archive of its own and
/// registers its group, where no addon registers one. `name` gives an addon's name.
pub(super) fn add(
    decals: &[CarDecal],
    built: &mut Built,
    runtime: &mut Runtime,
    name: &dyn Fn(&str) -> String,
) -> Result<()> {
    let registered: BTreeSet<String> = runtime
        .assets
        .asset_groups
        .iter()
        .map(|g| g.group.to_ascii_lowercase())
        .collect();
    let wanted: Vec<(&CarDecal, String)> = decals
        .iter()
        .map(|d| (d, format!("{GROUPS}/{}.assetgroup", d.texture)))
        .filter(|(_, group)| !registered.contains(group))
        .collect();
    if wanted.is_empty() {
        return Ok(());
    }
    let shaders = SHADERS
        .iter()
        .filter_map(|rel| planned(built, rel))
        .map(|path| ErpFile::open(&path))
        .collect::<std::result::Result<Vec<_>, _>>()?;
    let mut made = 0;
    for (decal, group) in wanted {
        let rel = format!("{ARCHIVES}/{}.erp", decal.texture);
        if planned(built, &rel).is_none() {
            let Some((file, found)) = shaders.iter().find_map(|f| Some((f, pair(f, &decal.texture)?))) else {
                built.warnings.push(format!(
                    "{}: the sticker {} has no car texture, so F1 25 can stop at a loading screen with it on a car",
                    name(&decal.addon),
                    decal.texture
                ));
                continue;
            };
            let mut erp = Erp {
                header: file.erp.header,
                version: file.erp.version,
                resources: vec![file.load(found[0])?, file.load(found[1])?],
            };
            let path = built.overlay.join(&rel);
            let dir = path.parent().expect("has parent");
            std::fs::create_dir_all(dir).map_err(io_err(dir))?;
            std::fs::write(&path, erp.to_bytes()?).map_err(io_err(&path))?;
            built.plan.added.insert(rel.clone(), path);
        }
        runtime.assets.asset_groups.push(Group {
            group,
            erps: vec![rel],
            deps: Vec::new(),
            template: Some(TEMPLATE.to_owned()),
            origin: decal.addon.clone(),
        });
        made += 1;
    }
    if made > 0 {
        built.lines.push(format!(
            "decals: {made} sticker(s) addons add got a car asset group"
        ));
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    use swofty_formats::erp::{Fragment, HEADER_LEN, MAGIC, STORED};
    use swofty_formats::gvdb::Record;

    fn database(textures: &[&str]) -> Gvdb {
        let mut records = vec![Record::new(
            &format!("{SETS}._DecalSet_instancecount_"),
            2,
            textures.len().to_string(),
        )];
        for (i, t) in textures.iter().enumerate() {
            records.push(Record::new(&format!("{SETS}.DecalSet_{i}.texture_name"), 2, *t));
        }
        Gvdb::new(records)
    }

    fn shader(textures: &[&str]) -> Vec<u8> {
        let mut header = [0u8; HEADER_LEN];
        header[..4].copy_from_slice(MAGIC);
        header[4..8].copy_from_slice(&3u32.to_le_bytes());
        let names = textures.iter().flat_map(|t| {
            let uri = format!("{TEXTURES}/{t}.tif");
            [format!("{uri}.image"), uri]
        });
        Erp {
            header,
            version: 3,
            resources: names
                .enumerate()
                .map(|(i, name)| Resource {
                    name,
                    kind: swofty_formats::erp::kind("GfxSurfaceRes").unwrap(),
                    unk: vec![0; 4],
                    fragments: vec![Fragment::new(*b"temp", 1, 0x10, STORED, vec![i as u8; 4])],
                    hash: [0; 16],
                })
                .collect(),
        }
        .to_bytes()
        .unwrap()
    }

    #[test]
    fn a_texture_only_an_addons_set_names_is_listed_once_with_the_addon() {
        let shipped = database(&["avolo_p_da"]);
        let db = database(&["avolo_p_da", "Acme_P_da", "acme_p_da", "", "../x"]);
        let copy = crate::dbedit::deps::Copy {
            addon: "a.sponsors".into(),
            row: format!("{SETS}.DecalSet_1"),
            ..Default::default()
        };
        assert_eq!(
            added(&db, &shipped, &[copy]),
            [CarDecal {
                texture: "acme_p_da".into(),
                addon: "a.sponsors".into()
            }]
        );
    }

    #[test]
    fn a_merged_car_texture_gets_its_own_archive_and_group() {
        let root = std::env::temp_dir().join(format!("swofty-car-decals-{}", std::process::id()));
        std::fs::remove_dir_all(&root).ok();
        std::fs::create_dir_all(&root).unwrap();
        let merged = root.join("merged.erp");
        std::fs::write(&merged, shader(&["acme_p_da", "other_p_da"])).unwrap();
        let mut built = Built {
            overlay: root.join("overlay"),
            ..Built::default()
        };
        built.plan.data.insert(SHADERS[0].into(), merged);
        let mut runtime = Runtime::new(Vec::new());
        let decal = |t: &str| CarDecal {
            texture: t.into(),
            addon: "a.sponsors".into(),
        };
        let decals = [decal("acme_p_da"), decal("menu_only_da")];
        add(&decals, &mut built, &mut runtime, &|id| id.to_owned()).unwrap();

        let rel = format!("{ARCHIVES}/acme_p_da.erp");
        let file = ErpFile::open(&built.plan.added[&rel]).unwrap();
        let names: Vec<&str> = file.erp.resources.iter().map(|r| r.name.as_str()).collect();
        assert_eq!(
            names,
            [
                format!("{TEXTURES}/acme_p_da.tif"),
                format!("{TEXTURES}/acme_p_da.tif.image")
            ]
        );
        assert_eq!(
            runtime.assets.asset_groups,
            [Group {
                group: format!("{GROUPS}/acme_p_da.assetgroup"),
                erps: vec![rel],
                deps: Vec::new(),
                template: Some(TEMPLATE.into()),
                origin: "a.sponsors".into(),
            }]
        );
        assert_eq!(built.plan.added.len(), 1);
        assert_eq!(built.warnings.len(), 1, "{:?}", built.warnings);
        assert!(built.warnings[0].contains("menu_only_da"));

        add(&decals[..1], &mut built, &mut runtime, &|id| id.to_owned()).unwrap();
        assert_eq!(runtime.assets.asset_groups.len(), 1);
        std::fs::remove_dir_all(&root).ok();
    }
}
