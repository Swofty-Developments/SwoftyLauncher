//! The material bindings of addons' cars. The game looks for a `body` slot in a car's binding, and a car
//! whose binding has none may never get ready.
//!
//! A scan of the addons' files finds every such binding. A build records which of them it really used, and
//! for an addon whose files are still those that build saw, its record decides.

use std::collections::{BTreeMap, BTreeSet};
use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};
use swofty_formats::emb;
use swofty_formats::erp::{ErpFile, Resource};

use crate::games::CarBindings;
use crate::store::Store;

const BUILT: &str = "built-car-bindings.json";
pub const KIND: &str = "GfxMatBindRes";
/// The stock car bindings are a few hundred bytes.
pub const MAX: u64 = 1 << 20;

/// The team of a car's own binding, `.../teams/<team>/idf/<team>.emb?context=N`.
pub fn car_of(resource: &str) -> Option<&str> {
    let (path, _) = resource.split_once("?context=")?;
    let mut parts = path.strip_suffix(".emb")?.rsplit('/');
    let (file, idf, team, teams) = (parts.next()?, parts.next()?, parts.next()?, parts.next()?);
    (idf == "idf" && teams == "teams" && file == team).then_some(team)
}

/// Whether the binding has no `body` slot; `None` where it is over [`MAX`] or is not a binding.
pub fn lacks_body(data: swofty_formats::Result<Vec<u8>>) -> Option<bool> {
    data.ok()
        .and_then(|data| emb::has_slot(&data, "body").ok())
        .map(|has| !has)
}

pub fn read(file: &ErpFile, data: &mut std::fs::File, res: &Resource) -> Option<bool> {
    lacks_body(file.fragment_data_within(data, res, 0, MAX))
}

/// An addon's archives by number, bytes and newest change.
pub type Stamp = (u64, u64, u128);

#[derive(Default, Serialize, Deserialize)]
struct Built {
    addons: BTreeMap<String, Stamp>,
    /// The addon and car of each binding in the build without a `body` slot.
    bare: BTreeSet<(String, String)>,
}

/// The car bindings a build takes from addons, the later of two for one resource of an archive winning.
#[derive(Default)]
pub struct Used(BTreeMap<(String, String), (String, bool)>);

impl Used {
    pub fn set(&mut self, erp: &str, resource: &str, addon: &str, lacks: bool) {
        self.0
            .insert((erp.to_owned(), resource.to_owned()), (addon.to_owned(), lacks));
    }

    /// The car bindings of the file at `path`, which the build takes into each of `erps`.
    pub fn file(&mut self, erps: &[String], addon: &str, path: &Path) {
        let (Ok(file), Ok(mut data)) = (ErpFile::open(path), std::fs::File::open(path)) else {
            return;
        };
        for res in &file.erp.resources {
            if res.kind() != KIND || car_of(&res.name).is_none() {
                continue;
            }
            let lacks = read(&file, &mut data, res) == Some(true);
            for erp in erps {
                self.set(erp, &res.name, addon, lacks);
            }
        }
    }

    fn bare(self) -> BTreeSet<(String, String)> {
        self.0
            .into_iter()
            .filter(|(_, (_, lacks))| *lacks)
            .filter_map(|((_, resource), (addon, _))| Some((addon, car_of(&resource)?.to_owned())))
            .collect()
    }
}

pub fn save(overlay: &Path, addons: BTreeMap<String, Stamp>, used: Used) {
    let built = Built {
        addons,
        bare: used.bare(),
    };
    if std::fs::create_dir_all(overlay).is_ok()
        && let Ok(bytes) = serde_json::to_vec(&built)
    {
        std::fs::write(overlay.join(BUILT), bytes).ok();
    }
}

/// `scanned`, the findings in the addons' files, as the last build of `profile` decides them. Without a
/// build, or for an addon that build did not see as it is now, they stay.
pub fn with_built(
    store: &Store,
    profile: &str,
    addons: &[String],
    stamp: &dyn Fn(&str) -> Stamp,
    mut scanned: Vec<CarBindings>,
) -> Vec<CarBindings> {
    let Some(built) = crate::cache::latest_plan(&store.overlays_dir(profile))
        .and_then(|plan| plan.parent().map(PathBuf::from))
        .and_then(|overlay| std::fs::read(overlay.join(BUILT)).ok())
        .and_then(|bytes| serde_json::from_slice::<Built>(&bytes).ok())
    else {
        return scanned;
    };
    for id in addons {
        if built.addons.get(id) != Some(&stamp(id)) {
            continue;
        }
        let cars: Vec<String> = built
            .bare
            .iter()
            .filter(|(addon, _)| addon == id)
            .map(|(_, car)| car.clone())
            .collect();
        match scanned.iter_mut().find(|b| &b.addon == id) {
            Some(found) => found.cars = cars,
            None if !cars.is_empty() => scanned.push(CarBindings {
                addon: id.clone(),
                cars,
                unread: 0,
            }),
            None => {}
        }
    }
    scanned.retain(|b| !b.cars.is_empty() || b.unread > 0);
    scanned
}
