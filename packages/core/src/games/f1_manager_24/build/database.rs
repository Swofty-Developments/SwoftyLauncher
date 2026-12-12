//! The merged game database: the player's own Volta with every `database` addon's changes in load order, as the
//! Volta package the generated container holds. An addon whose change fails is left out with a warning; the rest
//! still apply.

use std::path::Path;

use super::addons::{Kind, OnAddon};
use super::stock::Stock;
use crate::games::f1_manager_24::volta::{self, Ops};

/// What the database stage made.
#[derive(Debug, Default)]
pub struct Merged {
    /// The new Volta package, when an addon changed the database.
    pub package: Option<Vec<u8>>,
    pub lines: Vec<String>,
    pub warnings: Vec<String>,
}

/// The changes of each addon on that carries a `database/` folder, in load order.
pub fn ops(on: &[OnAddon]) -> (Vec<Ops>, Vec<String>) {
    let mut out = Vec::new();
    let mut warnings = Vec::new();
    for addon in on.iter().filter(|a| a.carries(Kind::Database)) {
        let dir = addon.dir.join("database");
        if !dir.is_dir() {
            continue;
        }
        match volta::read_ops(&addon.id, &dir) {
            Ok(ops) if ops.steps.is_empty() => {}
            Ok(ops) => out.push(ops),
            Err(e) => warnings.push(format!("{}: its database changes are left out: {e}", addon.id)),
        }
    }
    (out, warnings)
}

/// The player's own Volta with `ops` run on it in order, packaged again when any of them changed it.
pub fn merge(stock: &dyn Stock, ops: Vec<Ops>, work: &Path) -> Merged {
    let mut merged = Merged::default();
    if ops.is_empty() {
        return merged;
    }
    let names = || {
        ops.iter()
            .map(|o| o.addon.as_str())
            .collect::<Vec<_>>()
            .join(", ")
    };
    let package = match stock.package(volta::PACKAGE) {
        Ok(p) => p,
        Err(e) => {
            merged
                .warnings
                .push(format!("the database changes of {} are left out: {e}", names()));
            return merged;
        }
    };
    let made = volta::sqlite_range(&package)
        .and_then(|range| volta::apply(&package[range], &ops, work))
        .and_then(|applied| {
            let new = match applied.applied.is_empty() {
                true => None,
                false => Some(volta::package(&package, &applied.db)?),
            };
            Ok((applied, new))
        });
    match made {
        Ok((applied, new)) => {
            merged.warnings.extend(
                applied
                    .failed
                    .iter()
                    .map(|f| format!("{}: its database changes are left out: {}", f.addon, f.error)),
            );
            if !applied.applied.is_empty() {
                merged
                    .lines
                    .push(format!("database: changed by {}", applied.applied.join(", ")));
            }
            merged.package = new;
        }
        Err(e) => merged
            .warnings
            .push(format!("the database changes of {} are left out: {e}", names())),
    }
    merged
}
