//! Drivers and the four kinds of staff: who they are, their contracts now and next, and their ratings.

use super::{Adds, Builder, COUNTRIES, Domain, Kind, New, Removes, SERIES, Section, Spec, TEAMS};
use crate::Result;
use crate::games::f1_manager_24::career::db::{Db, sql};
use crate::games::f1_manager_24::career::edit::Writer;
use crate::games::f1_manager_24::career::{names, person, transfer};

pub(super) const DOMAIN: Domain = Domain {
    sections: &[
        Section::of("drivers", "Drivers", "PEOPLE", staff),
        Section::of("chiefs", "Technical chiefs", "PEOPLE", staff),
        Section::of("engineers", "Race engineers", "PEOPLE", staff),
        Section::of("aero", "Heads of aerodynamics", "PEOPLE", staff),
        Section::of("directors", "Sporting directors", "PEOPLE", staff),
    ],
    after: &[],
};

/// The staff types the editor has a section for: (section id, StaffType).
const STAFF: &[(&str, i64)] = &[
    ("drivers", 0),
    ("chiefs", 1),
    ("engineers", 2),
    ("aero", 3),
    ("directors", 4),
];

fn staff_type(section: &str) -> i64 {
    STAFF.iter().find(|(s, _)| *s == section).map_or(0, |&(_, t)| t)
}

/// A new person of the section's kind, a free agent: a copy of the row `from`, or from scratch.
fn new_person(w: &mut Writer, new: &New) -> Result<i64> {
    person::create(w, staff_type(&new.section), new.from)
}

/// A driver's own race number: the champion's 1 shows only when they have no other.
fn set_number(w: &mut Writer, driver: i64, text: &str) -> Result<()> {
    for e in transfer::number(w.db(), driver, text)? {
        w.set(&e)?;
    }
    Ok(())
}

fn stat_names(db: &Db, staff_type: i64) -> Result<Vec<(i64, String)>> {
    db.conn
        .prepare(
            "SELECT DISTINCT s.StatID, e.Name FROM Staff_PerformanceStats s \
             JOIN Staff_GameData g ON g.StaffID = s.StaffID \
             JOIN Staff_Enum_PerformanceStatTypes e ON e.Value = s.StatID \
             WHERE g.StaffType = ?1 ORDER BY s.StatID",
        )
        .and_then(|mut s| {
            s.query_map([staff_type], |r| Ok((r.get(0)?, r.get::<_, String>(1)?)))?
                .collect()
        })
        .map_err(sql)
}

fn staff(db: &Db, id: &str) -> Result<Spec> {
    let staff_type = staff_type(id);
    let stats = stat_names(db, staff_type)?;
    let mut b = Builder::new()
        .proven()
        .edit(
            "first",
            "First name",
            Kind::Name,
            "b",
            "Staff_BasicData",
            "FirstName",
        )
        .edit(
            "last",
            "Last name",
            Kind::Name,
            "b",
            "Staff_BasicData",
            "LastName",
        );
    if staff_type == 0 {
        b = b
            .edit("code", "Code", Kind::Name, "d", "Staff_DriverData", "DriverCode")
            .edit_with(
                "number",
                "Number",
                Kind::Int,
                "COALESCE((SELECT min(n.Number) FROM Staff_DriverNumbers n \
                   WHERE n.CurrentHolder = b.StaffID AND n.Number <> 1), \
                 (SELECT min(n.Number) FROM Staff_DriverNumbers n WHERE n.CurrentHolder = b.StaffID))",
                "Staff_DriverNumbers",
                set_number,
            )
            .unproven();
    }
    b = b
        .edit(
            "country",
            "Nationality",
            Kind::Choice,
            "b",
            "Staff_BasicData",
            "CountryID",
        )
        .choose(COUNTRIES)
        .edit("born", "Born", Kind::Day, "b", "Staff_BasicData", "DOB")
        .show("age", "Age", Kind::Age, "b.DOB")
        .show("series", "Series", Kind::Choice, "t.Formula")
        .choose(SERIES)
        .edit("team", "Team", Kind::Choice, "c", "Staff_Contracts", "TeamID")
        .choose(TEAMS)
        .edit("seat", "Seat", Kind::Int, "c", "Staff_Contracts", "PosInTeam")
        .edit("salary", "Salary", Kind::Money, "c", "Staff_Contracts", "Salary")
        .edit(
            "until",
            "Contract until",
            Kind::Int,
            "c",
            "Staff_Contracts",
            "EndSeason",
        )
        .edit(
            "next_team",
            "Next team",
            Kind::Choice,
            "cf",
            "Staff_Contracts",
            "TeamID",
        )
        .choose(TEAMS)
        .edit(
            "next_salary",
            "Next salary",
            Kind::Money,
            "cf",
            "Staff_Contracts",
            "Salary",
        )
        .edit(
            "next_until",
            "Next contract until",
            Kind::Int,
            "cf",
            "Staff_Contracts",
            "EndSeason",
        )
        .edit("retired", "Retired", Kind::Bool, "g", "Staff_GameData", "Retired")
        .edit(
            "retires_at",
            "Retires at",
            Kind::Int,
            "g",
            "Staff_GameData",
            "RetirementAge",
        )
        .edit("mentality", "Morale", Kind::Int, "st", "Staff_State", "Mentality");
    if staff_type == 0 {
        b = b
            .edit(
                "improvability",
                "Improvability",
                Kind::Int,
                "d",
                "Staff_DriverData",
                "Improvability",
            )
            .edit(
                "aggression",
                "Aggression",
                Kind::Int,
                "d",
                "Staff_DriverData",
                "Aggression",
            )
            .edit(
                "marketability",
                "Marketability",
                Kind::Int,
                "d",
                "Staff_DriverData",
                "Marketability",
            )
            .edit(
                "licence",
                "Super licence",
                Kind::Bool,
                "d",
                "Staff_DriverData",
                "HasSuperLicense",
            );
    }
    let mut joins = String::new();
    for (stat, name) in &stats {
        let alias = format!("s{stat}");
        b = b.edit(
            &format!("stat{stat}"),
            &names::spaced(name),
            Kind::Int,
            &alias,
            "Staff_PerformanceStats",
            "Val",
        );
        joins.push_str(&format!(
            " LEFT JOIN Staff_PerformanceStats {alias} ON {alias}.StaffID = b.StaffID AND {alias}.StatID = {stat}"
        ));
    }
    let driver = match staff_type {
        0 => " JOIN Staff_DriverData d ON d.StaffID = b.StaffID",
        _ => "",
    };
    Ok(Spec {
        row_id: "b.StaffID",
        row_label: "b.FirstName || char(31) || b.LastName".into(),
        locked: "0",
        from: format!(
            "FROM Staff_BasicData b JOIN Staff_GameData g ON g.StaffID = b.StaffID{driver} \
             LEFT JOIN Staff_State st ON st.StaffID = b.StaffID \
             LEFT JOIN Staff_Contracts c ON c.rowid = (SELECT c2.rowid FROM Staff_Contracts c2 \
               JOIN Teams t2 ON t2.TeamID = c2.TeamID WHERE c2.StaffID = b.StaffID AND c2.ContractType = 0 \
               ORDER BY t2.Formula, c2.PosInTeam LIMIT 1) \
             LEFT JOIN Teams t ON t.TeamID = c.TeamID \
             LEFT JOIN Staff_Contracts cf ON cf.rowid = (SELECT c3.rowid FROM Staff_Contracts c3 \
               WHERE c3.StaffID = b.StaffID AND c3.ContractType = 3 LIMIT 1){joins} \
             WHERE g.StaffType = {staff_type} \
             ORDER BY t.Formula IS NULL, t.Formula, c.TeamID, c.PosInTeam, b.StaffID"
        ),
        fields: b.fields,
        adds: Some(Adds::With(new_person)),
        removes: Some(Removes::With(person::remove)),
        ..Spec::default()
    })
}
