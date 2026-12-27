//! The rows addons add to the game's entrant lists, when a later addon sets a list's row count.
//!
//! An addon that takes a driver out of a list sets the count that fits the list as the game ships it. After another
//! addon added rows, that count hides all of them. [`Planner::keep_list_rows`] reads the count as if the other
//! addons' rows weren't there: it takes out the rows the count hides then, and moves the rows after them down in order.
//! Only values move, so no stock record is removed. `SWOFTY_KEEP_LIST_ROWS=0` leaves the count as it was set.

use std::collections::{BTreeMap, BTreeSet, HashMap, HashSet};

use swofty_formats::gvdb::{Gvdb, instance_count_path};
use swofty_formats::hash::fnv1a64;

use crate::asset::Origin;
use crate::game_db::entrant_lists::MAX_ENTRANTS;
use crate::ops::{FieldNames, row_keys};

use super::Planner;

const OFF_ENV: &str = "SWOFTY_KEEP_LIST_ROWS";
const LIST: &str = "entrants.entrant_lists.entrant_list_";
const ROW: &str = "entrant";

pub(crate) fn off() -> bool {
    std::env::var(OFF_ENV).is_ok_and(|v| v.trim() == "0")
}

/// A list before an addon's ops: its row count, and the addon that added each row another addon added.
pub(super) struct Before {
    count: usize,
    others: BTreeMap<usize, String>,
}

/// The list and the row number of an entrant list's row.
fn list_row(path: &str) -> Option<(&str, usize)> {
    let (list, row) = path.rsplit_once(".entrant_")?;
    list.strip_prefix(LIST)?.parse::<usize>().ok()?;
    Some((list, row.parse().ok()?))
}

fn count(db: &Gvdb, list: &str) -> Option<usize> {
    let text = db.get_text(&instance_count_path(list, ROW))?;
    text.trim().parse().ok().filter(|n| *n <= MAX_ENTRANTS)
}

impl Planner<'_> {
    /// The entrant lists that hold rows of addons other than `addon`.
    pub(super) fn lists_with_added_rows(&self, db: &Gvdb, addon: &str) -> BTreeMap<String, Before> {
        let mut lists: BTreeMap<String, BTreeMap<usize, String>> = BTreeMap::new();
        if !self.keep_list_rows {
            return BTreeMap::new();
        }
        for copy in &self.copies {
            if let Some((list, row)) = list_row(&copy.row) {
                let rows = lists.entry(list.to_owned()).or_default();
                rows.insert(row, copy.addon.clone());
            }
        }
        lists
            .into_iter()
            .filter_map(|(list, mut others)| {
                let count = count(db, &list)?;
                others.retain(|row, by| *row < count && by.as_str() != addon);
                (!others.is_empty()).then_some((list, Before { count, others }))
            })
            .collect()
    }

    /// Keeps the rows of other addons that `origin`'s ops hid by lowering the count of a list in `before`.
    pub(super) fn keep_rows(
        &mut self,
        db: &mut Gvdb,
        origin: &Origin,
        before: BTreeMap<String, Before>,
        names: &dyn FieldNames,
    ) -> Vec<String> {
        let mut lines = Vec::new();
        for (list, Before { count: had, others }) in before {
            let Some(set) = count(db, &list).filter(|set| *set < had) else {
                continue;
            };
            let own: BTreeSet<usize> = self
                .copies
                .iter()
                .filter(|c| c.addon == origin.addon)
                .filter_map(|c| list_row(&c.row).filter(|(l, _)| *l == list))
                .map(|(_, row)| row)
                .collect();
            let end = own.last().map_or(had, |last| had.max(last + 1));
            let cut: BTreeSet<usize> = (0..end)
                .filter(|row| own.contains(row) || !others.contains_key(row))
                .skip(set)
                .collect();
            let left: Vec<usize> = (0..end).filter(|row| !cut.contains(row)).collect();
            let label = db
                .get_text(&format!("{list}._metadata_"))
                .unwrap_or_else(|| list.clone());
            let by = self.name(&origin.addon).to_owned();
            if !self.move_rows(db, &list, &cut, &left, end, names) {
                lines.push(format!(
                    "{by}: sets the row count of {label} to {set}, which hides rows other addons added; the build can't move them, because the list's rows don't all have the same fields"
                ));
                continue;
            }
            let key = fnv1a64(instance_count_path(&list, ROW));
            let now = left.len().to_string();
            if let Some((_, value)) = db.records.value_mut(key) {
                *value = now.clone().into_bytes();
            }
            if let Some((_, r)) = self.rewrites.iter_mut().rev().find(|(_, r)| r.key == key) {
                r.now = Some(now);
            }
            let mut kept: BTreeMap<&str, usize> = BTreeMap::new();
            for (row, addon) in &others {
                if !own.contains(row) {
                    *kept.entry(self.name(addon)).or_default() += 1;
                }
            }
            let kept: Vec<String> = kept.iter().map(|(name, n)| format!("{n} of {name}")).collect();
            lines.push(format!(
                "{by}: sets the row count of {label} to {set}; the build takes out {} row(s) and keeps the rows other addons added ({}), so the count is {}",
                cut.len(),
                kept.join(", "),
                left.len()
            ));
        }
        lines
    }

    // Moves the values of the rows `left` down over the rows `cut` of a list of `end` rows, and takes the added rows
    // past the last one out. False, with nothing changed, when the rows that move don't all have the same fields.
    fn move_rows(
        &mut self,
        db: &mut Gvdb,
        list: &str,
        cut: &BTreeSet<usize>,
        left: &[usize],
        end: usize,
        names: &dyn FieldNames,
    ) -> bool {
        let Some(&first) = cut.first() else {
            return true;
        };
        let path = |row: usize| format!("{list}.{ROW}_{row}");
        let rows: Vec<String> = (first..end).map(path).collect();
        let keys = row_keys(db, names, &rows);
        let fields = &keys[0];
        if fields.is_empty() || keys.iter().any(|k| k != fields) {
            return false;
        }
        let key = |row: usize, field: &str| fnv1a64(format!("{}.{field}", path(row)));
        let mut to_key = HashMap::new();
        let mut values = Vec::new();
        for (to, &from) in left.iter().enumerate().filter(|(to, from)| to != *from) {
            for field in fields {
                let r = db.records.position(key(from, field)).map(|at| &db.records[at]);
                let r = r.expect("row_keys found it");
                values.push((key(to, field), r.tag, r.value.clone()));
                to_key.insert(key(from, field), key(to, field));
            }
        }
        for (key, tag, value) in values {
            let r = db.records.value_mut(key).expect("every row has the same fields");
            (*r.0, *r.1) = (tag, value);
        }
        // Left there, a row past the count would come back when a later addon adds a row.
        for key in (left.len()..end).flat_map(|row| fields.iter().map(move |f| key(row, f))) {
            if !names.stock(key)
                && let Some(at) = db.records.position(key)
            {
                db.records.remove(at);
            }
        }
        let gone: HashSet<u64> = cut
            .iter()
            .flat_map(|&row| fields.iter().map(move |f| key(row, f)))
            .collect();
        self.rewrites.retain_mut(|(_, r)| {
            if let Some(&to) = to_key.get(&r.key) {
                r.key = to;
                return true;
            }
            !gone.contains(&r.key)
        });
        let to_row: HashMap<usize, usize> = left.iter().enumerate().map(|(to, &from)| (from, to)).collect();
        self.copies.retain_mut(|copy| {
            let Some(row) = list_row(&copy.row).filter(|(l, _)| *l == list).map(|(_, r)| r) else {
                return true;
            };
            let to = to_row.get(&row);
            if let Some(&to) = to {
                copy.row = path(to);
            }
            to.is_some()
        });
        true
    }
}
