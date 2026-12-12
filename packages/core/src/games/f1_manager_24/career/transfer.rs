//! Transfers: two drivers of one series swap seats, each taking the other's team, seat and car number, and the race
//! engineer who works that seat.

use super::db::{Cell, Db, sql};
use super::edit::Edit;
use super::names;
use crate::{Error, Result};

/// A driver's current race seat: the contract's rowid, the team, the seat and the team's series.
struct Seat {
    contract: i64,
    team: i64,
    pos: i64,
    formula: i64,
}

fn seat(db: &Db, driver: i64) -> Result<Seat> {
    let found = db.conn.query_row(
        "SELECT c.rowid, c.TeamID, c.PosInTeam, t.Formula FROM Staff_Contracts c \
         JOIN Teams t ON t.TeamID = c.TeamID JOIN Staff_GameData g ON g.StaffID = c.StaffID \
         WHERE c.StaffID = ?1 AND c.ContractType = 0 AND g.StaffType = 0 ORDER BY t.Formula, c.PosInTeam LIMIT 1",
        [driver],
        |r| {
            Ok(Seat {
                contract: r.get(0)?,
                team: r.get(1)?,
                pos: r.get(2)?,
                formula: r.get(3)?,
            })
        },
    );
    match found {
        Ok(s) => Ok(s),
        Err(rusqlite::Error::QueryReturnedNoRows) => Err(Error::Other(format!(
            "{} has no race seat to swap",
            name(db, driver)
        ))),
        Err(e) => Err(sql(e)),
    }
}

/// A person's name as the game shows it.
pub(crate) fn name(db: &Db, staff: i64) -> String {
    db.conn
        .query_row(
            "SELECT FirstName, LastName FROM Staff_BasicData WHERE StaffID = ?1",
            [staff],
            |r| Ok((r.get::<_, String>(0)?, r.get::<_, String>(1)?)),
        )
        .map(|(first, last)| format!("{} {}", names::pretty(&first), names::pretty(&last)))
        .unwrap_or_else(|_| format!("driver {staff}"))
}

fn set(table: &str, rowid: i64, column: &str, value: Cell) -> Edit {
    Edit {
        table: table.into(),
        rowid,
        column: column.into(),
        value,
    }
}

fn has_column(db: &Db, table: &str, column: &str) -> bool {
    db.columns(table)
        .is_ok_and(|cols| cols.iter().any(|c| c.name.eq_ignore_ascii_case(column)))
}

/// The edits that swap the seats of drivers `a` and `b`.
pub(crate) fn swap(db: &Db, a: i64, b: i64) -> Result<Vec<Edit>> {
    if a == b {
        return Err(Error::Other("pick two different drivers to swap".into()));
    }
    let (sa, sb) = (seat(db, a)?, seat(db, b)?);
    if sa.formula != sb.formula {
        return Err(Error::Other(format!(
            "{} and {} race in different series; swap two drivers of one series",
            name(db, a),
            name(db, b)
        )));
    }
    let mut out = Vec::new();
    if sa.team != sb.team {
        out.push(set("Staff_Contracts", sa.contract, "TeamID", Cell::Int(sb.team)));
        out.push(set("Staff_Contracts", sb.contract, "TeamID", Cell::Int(sa.team)));
    }
    out.push(set(
        "Staff_Contracts",
        sa.contract,
        "PosInTeam",
        Cell::Int(sb.pos),
    ));
    out.push(set(
        "Staff_Contracts",
        sb.contract,
        "PosInTeam",
        Cell::Int(sa.pos),
    ));
    let number = match sa.formula {
        1 => "AssignedCarNumber",
        _ => "FeederSeriesAssignedCarNumber",
    };
    if has_column(db, "Staff_DriverData", number) {
        let (na, nb) = (
            db.cell("Staff_DriverData", a, number)?,
            db.cell("Staff_DriverData", b, number)?,
        );
        if na != nb {
            out.push(set("Staff_DriverData", a, number, nb));
            out.push(set("Staff_DriverData", b, number, na));
        }
    }
    if sa.team != sb.team && db.table_name("Staff_RaceEngineerDriverAssignments").is_ok() {
        out.extend(engineers(db, a, b)?);
        out.extend(engineers(db, b, a)?);
    }
    Ok(out)
}

/// The edits that hand the race engineers of `from`'s seat to `to`, who takes that seat: their pairing becomes the
/// current one, made from `from`'s pairing when they never worked together.
fn engineers(db: &Db, from: i64, to: i64) -> Result<Vec<Edit>> {
    const T: &str = "Staff_RaceEngineerDriverAssignments";
    let current: Vec<(i64, Option<i64>)> = db
        .conn
        .prepare(
            "SELECT a.rowid, (SELECT o.rowid FROM Staff_RaceEngineerDriverAssignments o \
               WHERE o.RaceEngineerID = a.RaceEngineerID AND o.DriverID = ?2) \
             FROM Staff_RaceEngineerDriverAssignments a WHERE a.DriverID = ?1 AND a.IsCurrentAssignment = 1",
        )
        .and_then(|mut s| s.query_map([from, to], |r| Ok((r.get(0)?, r.get(1)?)))?.collect())
        .map_err(sql)?;
    let mut out = Vec::new();
    for (rowid, theirs) in current {
        match theirs {
            Some(other) => {
                out.push(set(T, other, "IsCurrentAssignment", Cell::Int(1)));
                out.push(set(T, rowid, "IsCurrentAssignment", Cell::Int(0)));
            }
            None => out.push(set(T, rowid, "DriverID", Cell::Int(to))),
        }
    }
    Ok(out)
}
