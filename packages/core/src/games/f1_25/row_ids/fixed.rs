//! The ids installed addons set on the rows they add, on or off. A new id passes over them, so a row does
//! not take one an addon writes itself; an id already kept for a row stays.

use std::collections::{BTreeMap, BTreeSet};

use serde_json::Value;

use crate::asset::AssetOp;
use crate::dbedit::package::Package;
use crate::ops::{DbOps, explicit_stat_ids};
use crate::store::Store as DataStore;

use super::{Store, addon_of};

/// By `<table>.<row>` and id, the addons that set the id on a row they add.
pub type FixedIds = BTreeMap<(String, i64), BTreeSet<String>>;

/// An id kept for one addon's row that another addon sets on its own.
pub(super) struct Clash {
    table: String,
    id: i64,
    key: String,
    by: String,
}

/// Adds the ids the database ops in the op file `doc` set, whatever their `when` asks. An id filled from an option
/// is not one until the option has a value, so it is left out.
pub(super) fn add_fixed_ids(addon: &str, doc: &Value, into: &mut FixedIds) {
    let ops = doc.get("ops").and_then(Value::as_array).into_iter().flatten();
    let ops = ops.filter_map(|op| {
        let mut op = op.clone();
        op.as_object_mut()?.remove("when");
        match serde_json::from_value::<AssetOp>(op).ok()? {
            AssetOp::Db(op) => Some(op),
            _ => None,
        }
    });
    add_db_ops(addon, ops.collect(), into);
}

fn add_db_ops(addon: &str, ops: Vec<crate::ops::DbOp>, into: &mut FixedIds) {
    let ops = DbOps {
        schema_version: 1,
        fields: Default::default(),
        strict: false,
        side_data: Default::default(),
        ops,
    };
    for (table, id) in explicit_stat_ids(&ops) {
        into.entry((table, id)).or_default().insert(addon.to_owned());
    }
}

/// The fixed ids of every installed addon. A file that does not read gives none: the build reports it when the
/// addon is on.
pub fn installed_fixed_ids(store: &DataStore) -> FixedIds {
    let mut out = FixedIds::new();
    for (id, m) in store.addons().unwrap_or_default() {
        let dir = store.addon_dir(&id);
        for (_, rel) in m.operations.op_files() {
            let doc = std::fs::read(dir.join(rel)).ok();
            if let Some(doc) = doc.and_then(|b| serde_json::from_slice(&b).ok()) {
                add_fixed_ids(&id, &doc, &mut out);
            }
        }
        let inline = m.operations.file_ops().filter_map(|op| match op {
            AssetOp::Db(op) => Some(op),
            _ => None,
        });
        add_db_ops(&id, inline.collect(), &mut out);
        if let Ok(package) = Package::open(store, &id) {
            add_db_ops(&id, package.edits.to_ops().ops, &mut out);
        }
    }
    out
}

impl Store {
    /// Keeps the installed addons' fixed ids for this build, and notes the ids kept for another addon's row.
    pub fn reserve_installed(&mut self, fixed: FixedIds) {
        self.clashes = fixed
            .iter()
            .filter_map(|((table, id), by)| {
                let key = self.by_id.get(table)?.get(id)?;
                Some(by.iter().filter(|a| *a != addon_of(key)).map(|by| Clash {
                    table: table.clone(),
                    id: *id,
                    key: key.clone(),
                    by: by.clone(),
                }))
            })
            .flatten()
            .collect();
        self.installed = fixed;
    }

    /// One line per id that was already kept for one addon's row while another sets it, saying which row this build
    /// of the addons `on` moved.
    pub fn clash_lines(&self, on: &[String]) -> Vec<String> {
        let off = |addon: &str| !on.iter().any(|a| a == addon);
        self.clashes
            .iter()
            .map(|c| {
                let Clash { table, id, key, by } = c;
                let owner = addon_of(key);
                let outcome = match self.get(key) {
                    Some(new) if new != *id => format!("the row of {owner} moved to {new}"),
                    _ if off(by) => format!("no row moved, {by} is off"),
                    _ if off(owner) => format!("no row moved, {owner} is off"),
                    _ => "no row moved".to_owned(),
                };
                format!("database: id clash: {table} {id} is set by {by} and kept for {key}; {outcome}")
            })
            .collect()
    }
}
