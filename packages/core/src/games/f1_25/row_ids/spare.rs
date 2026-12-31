//! The vehicle package ids `row-ids.json` keeps for rows of add-ons a build leaves out. A full pool may
//! give one to a package of the core's registry: saves name packages by label, so a career never reads
//! another package under the add-on's own id.

use std::collections::{BTreeMap, BTreeSet};

use super::{Store, addon_of, table_of};

pub const SPARE_FILE: &str = "spare_ids.json";
pub(super) const PACKAGE_TABLE: &str = "entrants.vehicles.vehicle_packages.vehicle_package";
const PACKAGE_REGISTRY: &str = "vehicle.package";
const PACKAGE_ID_MAX: i64 = 254;

impl Store {
    /// The ids to give away, first first: those of add-ons that are not installed, then of installed
    /// ones this build leaves out, lowest first as the older id. An id is never listed while an add-on
    /// that keeps it is in the build or in `in_use`, the add-ons a career of the profile needs.
    pub fn spare_package_ids(&self, installed: &BTreeSet<String>, in_use: &BTreeSet<String>) -> Vec<i64> {
        let mut owners: BTreeMap<i64, BTreeSet<&str>> = BTreeMap::new();
        let others = self.others.values().flat_map(|p| p.rows.iter());
        let kept = self
            .rows
            .iter()
            .map(|(key, id)| (key, *id))
            .chain(self.base.iter().chain(others).map(|(key, e)| (key, e.id)));
        for (key, id) in kept {
            if table_of(key) == PACKAGE_TABLE && (0..=PACKAGE_ID_MAX).contains(&id) {
                owners.entry(id).or_default().insert(addon_of(key));
            }
        }
        let mut spare: Vec<(bool, i64)> = owners
            .into_iter()
            .filter(|(_, addons)| {
                !addons
                    .iter()
                    .any(|a| self.building.contains(*a) || in_use.contains(*a))
            })
            .map(|(id, addons)| (addons.iter().any(|a| installed.contains(*a)), id))
            .collect();
        spare.sort_unstable();
        spare.into_iter().map(|(_, id)| id).collect()
    }

    /// The file the core reads the ids from.
    pub fn spare_file(ids: &[i64]) -> serde_json::Value {
        serde_json::json!({ PACKAGE_REGISTRY: ids })
    }

    /// A kept package row takes its id back from the registry record it was lent to: the core moves
    /// the record.
    pub(super) fn unpin_lent_packages(&mut self) {
        if let (Some(pinned), Some(kept)) =
            (self.pinned.get_mut(PACKAGE_TABLE), self.by_id.get(PACKAGE_TABLE))
        {
            pinned.retain(|id, _| !kept.contains_key(id));
        }
    }
}
