use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

use swofty_formats::bxml::{Document, Element, Kind};
use swofty_formats::erp::{ErpFile, Packer, Resource};

use super::{AddonTargets, HandlingMap, Plan, Step, Target, edit_resource};
use crate::Result;
use crate::erp::{ErpBuild, addon_of};

/// The handling changes an archive carries before the ERP ops, and the copy of it they were made to: the
/// game's own, or the one an addon puts.
pub struct Carried<'a> {
    reference: PathBuf,
    maps: Vec<&'a HandlingMap>,
}

/// What every archive with handling changes carries, by game path. `staged` holds the archives already made
/// from the game's copy, which the build reads over the ones in `puts`.
pub fn carried<'a>(
    maps: &'a [HandlingMap],
    puts: &[(&str, &Path)],
    staged: &BTreeMap<String, PathBuf>,
    original: &dyn Fn(&str) -> PathBuf,
    addon_dir: &dyn Fn(&str) -> PathBuf,
) -> BTreeMap<String, Carried<'a>> {
    let mut out: BTreeMap<String, Carried<'a>> = BTreeMap::new();
    if maps.is_empty() {
        return out;
    }
    for m in maps {
        if let Target::Stock(rel) = &m.target {
            out.entry(rel.clone())
                .or_insert_with(|| Carried {
                    reference: original(rel),
                    maps: Vec::new(),
                })
                .maps
                .push(m);
        }
    }
    let targets = AddonTargets::new(maps, addon_dir);
    for (rel, path) in puts {
        if staged.contains_key(*rel) {
            continue;
        }
        out.remove(*rel);
        let group = targets.for_source(path);
        if !group.is_empty() {
            let carried = Carried {
                reference: path.to_path_buf(),
                maps: group,
            };
            out.insert((*rel).to_owned(), carried);
        }
    }
    out
}

/// Gives each handling file an addon replaced with a file of its own the changes other addons make to it,
/// which that file does not have. `later` says whether the first addon loads after the second.
pub fn reapply(
    erps: &mut ErpBuild,
    carried: &BTreeMap<String, Carried>,
    later: &dyn Fn(&str, &str) -> bool,
    lines: &mut Vec<String>,
    packer: &Packer,
) -> Result<()> {
    if carried.is_empty() {
        return Ok(());
    }
    let mut references: BTreeMap<PathBuf, ErpFile> = BTreeMap::new();
    erps.edit_replaced(|rel, origin, res| {
        let Some(at) = carried.get(rel).filter(|_| res.kind() == "VTF") else {
            return Ok(None);
        };
        let replacer = addon_of(origin);
        let maps: Vec<&HandlingMap> = at
            .maps
            .iter()
            .copied()
            .filter(|m| owner(m) != replacer)
            .filter(|m| {
                m.resources
                    .as_ref()
                    .is_none_or(|names| names.iter().any(|n| res.name.ends_with(n.as_str())))
            })
            .collect();
        if maps.is_empty() {
            return Ok(None);
        }
        if !references.contains_key(&at.reference) {
            references.insert(at.reference.clone(), ErpFile::open(&at.reference)?);
        }
        let reference = &references[&at.reference];
        let Some(stock) = reference.erp.resources.iter().find(|r| r.name == res.name) else {
            return Ok(None);
        };
        let stock = reference.load(stock)?;
        let vehicle = res.name.rsplit('/').next().unwrap_or(&res.name);
        let (Ok(stock), Ok(file)) = (
            Document::parse(&stock.fragments[0].data()?),
            Document::parse(&res.fragments[0].data()?),
        ) else {
            lines.push(format!(
                "handling {vehicle}: the file {origin} replaced it with can't be read; left as it is"
            ));
            return Ok(None);
        };
        let mut out: Option<Resource> = None;
        for m in maps {
            let (plan, left) = match later(replacer, owner(m)) {
                true => yielding(&m.plan, &file.root, &stock.root),
                false => (m.plan.clone(), 0),
            };
            if left > 0 {
                lines.push(format!(
                    "handling {} {vehicle}: {left} change(s) left to {origin}, which loads later and sets the same value",
                    m.id
                ));
            }
            if let Some((new, applied)) = edit_resource(out.as_ref().unwrap_or(res), &plan, packer)? {
                lines.push(format!(
                    "handling {} -> {vehicle}: {} change(s) to the file {origin} replaced it with",
                    m.id,
                    applied.lines.len()
                ));
                lines.extend(applied.lines.iter().map(|l| format!("handling {vehicle}: {l}")));
                out = Some(new);
            }
        }
        Ok(out)
    })
}

fn owner(map: &HandlingMap) -> &str {
    map.id.split('/').next().unwrap_or_default()
}

/// `plan` without the changes that would set a value `file` already sets to something else than the game
/// does, and how many those are. A scale or an addition builds on the file's value, so it stays.
fn yielding(plan: &Plan, file: &Element, stock: &Element) -> (Plan, usize) {
    let (mine, game) = (values(file), values(stock));
    let mut out = Plan::default();
    let mut left = 0;
    for step in &plan.steps {
        let may_yield = matches!(step, Step::Leaf(_) | Step::Gears { .. } | Step::Upgrade { .. });
        let taken = may_yield && {
            let one = Plan {
                steps: vec![step.clone()],
                notes: Vec::new(),
            };
            let after = |root: &Element| {
                let mut root = root.clone();
                one.apply(&mut root);
                values(&root)
            };
            let on_game = after(stock);
            after(file).iter().any(|(at, new)| {
                let (Some(own), Some(stock)) = (mine.get(at), game.get(at)) else {
                    return false;
                };
                !same(own, new) && !same(own, stock) && on_game.get(at).is_some_and(|v| same(v, new))
            })
        };
        match taken {
            true => left += 1,
            false => out.steps.push(step.clone()),
        }
    }
    (out, left)
}

fn same(a: &[u8], b: &[u8]) -> bool {
    let number = |v: &[u8]| std::str::from_utf8(v).ok()?.trim().parse::<f64>().ok();
    a == b || number(a).is_some_and(|a| number(b) == Some(a))
}

/// Every `value` and `op` attribute under `root`, by where it is.
fn values(root: &Element) -> BTreeMap<String, Vec<u8>> {
    fn walk(e: &Element, at: &str, out: &mut BTreeMap<String, Vec<u8>>) {
        let mut seen: BTreeMap<(&[u8], &[u8]), usize> = BTreeMap::new();
        for c in e.children.iter().filter(|c| c.kind == Kind::Element) {
            let key = (c.name.as_slice(), c.attr(b"name").unwrap_or_default());
            let nth = seen.entry(key).or_default();
            let path = format!(
                "{at}/{}[{}#{nth}]",
                String::from_utf8_lossy(key.0),
                String::from_utf8_lossy(key.1)
            );
            *nth += 1;
            for attr in ["value", "op"] {
                if let Some(v) = c.attr(attr.as_bytes()) {
                    out.insert(format!("{path}@{attr}"), v.to_vec());
                }
            }
            walk(c, &path, out);
        }
    }
    let mut out = BTreeMap::new();
    walk(root, "", &mut out);
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    fn el(name: &str, attrs: &[(&str, &str)], children: Vec<Element>) -> Element {
        Element {
            kind: Kind::Element,
            pad: 0,
            name: name.as_bytes().to_vec(),
            attrs: attrs
                .iter()
                .map(|(k, v)| (k.as_bytes().to_vec(), v.as_bytes().to_vec()))
                .collect(),
            children,
            end_pad: 0,
        }
    }

    fn car(mass: &str, drag: &str) -> Element {
        let leaf = |name: &str, v: &str| el(name, &[("value", v)], Vec::new());
        el(
            "VTF",
            &[],
            vec![el("Chassis", &[], vec![leaf("Mass", mass), leaf("Drag", drag)])],
        )
    }

    #[test]
    fn a_set_yields_to_a_later_files_own_value_and_a_scale_does_not() {
        let plan = Plan::from_record(&serde_json::json!({ "edits": [
            { "path": "chassis.Mass", "value": 700 },
            { "path": "chassis.Drag", "op": "scale", "value": 2 },
        ] }));
        assert_eq!(plan.steps.len(), 2, "{:?}", plan.notes);
        let (kept, left) = yielding(&plan, &car("750", "3"), &car("800", "1"));
        assert_eq!(left, 1);
        assert_eq!(kept.steps, plan.steps[1..]);
        let (kept, left) = yielding(&plan, &car("800.0", "3"), &car("800", "1"));
        assert_eq!(left, 0);
        assert_eq!(kept.steps, plan.steps);
    }
}
