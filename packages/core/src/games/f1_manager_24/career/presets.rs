//! Presets: one change across many rows at once, made of the same edits the sections make one cell at a time.
//! Like an edit kind, a preset appears in the launcher only once a box run has shown the game takes it.

use super::db::{Cell, sql};
use super::edit::{Edit, Writer};
use crate::Result;

/// A preset: its id, its title, what it does in a sentence, whether a box run has shown the game takes it, and the
/// code that makes it.
pub struct Preset {
    pub id: &'static str,
    pub title: &'static str,
    pub about: &'static str,
    pub proven: bool,
    pub(super) run: fn(&mut Writer) -> Result<()>,
}

pub const PRESETS: &[Preset] = &[
    Preset {
        id: "max-facilities",
        title: "Max facilities",
        about: "Every building of your team at its top level, like new, with any work on it finished.",
        proven: false,
        run: max_facilities,
    },
    Preset {
        id: "equal-cars",
        title: "Equal cars",
        about: "Every F1 team's car takes the grid's average for each stat of each part.",
        proven: false,
        run: equal_cars,
    },
];

pub fn find(id: &str) -> Option<&'static Preset> {
    PRESETS.iter().find(|p| p.id.eq_ignore_ascii_case(id))
}

fn max_facilities(w: &mut Writer) -> Result<()> {
    let buildings: Vec<(i64, i64)> = w
        .db()
        .conn
        .prepare(
            "SELECT h.rowid, (SELECT b.BuildingID FROM Buildings b WHERE b.Type = h.BuildingType \
               ORDER BY b.UpgradeLevel DESC LIMIT 1) \
             FROM Buildings_HQ h WHERE h.TeamID = (SELECT TeamID FROM Player) ORDER BY h.BuildingType",
        )
        .and_then(|mut s| s.query_map([], |r| Ok((r.get(0)?, r.get(1)?)))?.collect())
        .map_err(sql)?;
    for (rowid, top) in buildings {
        for (column, value) in [
            ("BuildingID", Cell::Int(top)),
            ("DegradationValue", Cell::Real(1.0)),
            ("BuildingState", Cell::Int(2)),
            ("WorkDone", Cell::Null),
        ] {
            w.set(&Edit {
                table: "Buildings_HQ".into(),
                rowid,
                column: column.into(),
                value,
            })?;
        }
    }
    Ok(())
}

fn equal_cars(w: &mut Writer) -> Result<()> {
    let stats: Vec<(i64, f64, f64)> = w
        .db()
        .conn
        .prepare(
            "WITH fitted AS (SELECT DISTINCT l.DesignID FROM Parts_CarLoadout l JOIN Teams t ON t.TeamID = l.TeamID \
               WHERE t.Formula = 1 AND l.DesignID IS NOT NULL), \
             stats AS (SELECT v.rowid AS id, d.PartType AS part, v.PartStat AS stat, v.UnitValue AS unit, \
               v.Value AS value FROM Parts_Designs_StatValues v JOIN Parts_Designs d ON d.DesignID = v.DesignID \
               WHERE v.DesignID IN (SELECT DesignID FROM fitted)) \
             SELECT s.id, a.unit, a.value FROM stats s JOIN (SELECT part, stat, avg(unit) AS unit, avg(value) AS value \
               FROM stats GROUP BY part, stat) a ON a.part = s.part AND a.stat = s.stat ORDER BY s.id",
        )
        .and_then(|mut s| s.query_map([], |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?)))?.collect())
        .map_err(sql)?;
    for (rowid, unit, value) in stats {
        for (column, v) in [("UnitValue", unit), ("Value", value)] {
            let now = w.db().cell("Parts_Designs_StatValues", rowid, column)?.real();
            if now.is_some_and(|n| (n - v).abs() <= 1e-3) {
                continue;
            }
            w.set(&Edit {
                table: "Parts_Designs_StatValues".into(),
                rowid,
                column: column.into(),
                value: Cell::Real(v),
            })?;
        }
    }
    Ok(())
}
