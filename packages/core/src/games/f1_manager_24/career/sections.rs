//! The editor's sections: drivers, staff, teams, facilities, car parts, the calendar and regulations, each a query
//! over the tables behind it with every editable cell traced back to the row and column it came from.

use std::collections::HashMap;
use std::collections::hash_map::Entry;

use rusqlite::params_from_iter;
use serde::Serialize;

use super::db::{Cell, Db, quote, sql};
use super::edit::Hint;
use super::names;
use crate::{Error, Result};

/// The game's present day, for ages.
const TODAY: &str = "(SELECT Day FROM Player_State LIMIT 1)";
const TEAMS: Choices = Choices::of(
    "SELECT TeamID, TeamName FROM Teams ORDER BY Formula, TeamID",
    Label::Plain,
);
const COUNTRIES: Choices = Choices::of(
    "SELECT CountryID, EnumName FROM Countries ORDER BY EnumName",
    Label::Spaced,
);
/// The tracks a race can be on: the ones the game has a race weekend for, and any a race is on already.
const TRACKS: Choices = Choices::of(
    "SELECT t.TrackID, t.Name FROM Races_Tracks t \
     WHERE EXISTS (SELECT 1 FROM Races_Templates rt WHERE rt.TrackID = t.TrackID) \
     OR EXISTS (SELECT 1 FROM Races r WHERE r.TrackID = t.TrackID) ORDER BY t.Name",
    Label::Spaced,
);
const WEEKENDS: Choices = Choices::of(
    "SELECT Type, Name FROM Races_Enum_WeekendType ORDER BY Type",
    Label::Spaced,
);
const RACE_STATES: Choices = Choices::of(
    "SELECT State, Name FROM Races_Enum_State ORDER BY State",
    Label::Spaced,
);
const BUILDING_STATES: Choices = Choices::of(
    "SELECT State, Name FROM Building_Enum_States ORDER BY State",
    Label::Spaced,
);
const SERIES: Choices = Choices::of(
    "SELECT 1, 'Formula 1' UNION ALL SELECT 2, 'Formula 2' UNION ALL SELECT 3, 'Formula 3'",
    Label::Plain,
);
const LEVELS: Choices = Choices {
    sql: "SELECT BuildingID, 'Level ' || UpgradeLevel FROM Buildings WHERE Type = ?1 ORDER BY UpgradeLevel",
    label: Label::Plain,
    by: Some("type"),
};
const ENGINES: Choices = Choices::of(
    "SELECT Value, Name FROM Parts_Enum_EngineManufacturers ORDER BY Value",
    Label::Plain,
);
/// The weather states the game rolls for a session, as the flags it stores.
const WEATHER: Choices = Choices::of(
    "SELECT 1, 'Sunny' UNION ALL SELECT 2, 'Partly cloudy' UNION ALL SELECT 4, 'Cloudy' \
     UNION ALL SELECT 8, 'Light rain' UNION ALL SELECT 16, 'Rain' UNION ALL SELECT 32, 'Heavy rain'",
    Label::Plain,
);
/// Whether the season of the race `r` has started: its order, tracks and formats are fixed from then on.
const SEASON_STARTED: &str =
    "EXISTS (SELECT 1 FROM Races r3 WHERE r3.SeasonID = r.SeasonID AND r3.State <> 0)";
/// The first and last day of the current season's cost cap, the year its deadlines span.
const CAP_FROM: &str =
    "(SELECT min(Day) FROM Seasons_Deadlines WHERE SeasonID = (SELECT CurrentSeason FROM Player_State))";
const CAP_TO: &str =
    "(SELECT max(Day) FROM Seasons_Deadlines WHERE SeasonID = (SELECT CurrentSeason FROM Player_State))";
/// The current season's spending cap.
const CAP_LIMIT: &str = "SELECT CurrentValue FROM Regulations_Enum_Changes WHERE Name = 'SpendingCap'";
/// The sections as (id, title), in the editor's order.
pub const SECTIONS: &[(&str, &str)] = &[
    ("career", "Career"),
    ("drivers", "Drivers"),
    ("chiefs", "Technical chiefs"),
    ("engineers", "Race engineers"),
    ("aero", "Heads of aerodynamics"),
    ("directors", "Sporting directors"),
    ("teams", "Teams"),
    ("facilities", "Facilities"),
    ("pitcrew", "Pit crew"),
    ("car", "Car performance"),
    ("parts", "Parts in stock"),
    ("calendar", "Calendar"),
    ("results", "Race results"),
    ("constructors", "Constructors"),
    ("records", "Career records"),
    ("regulations", "Regulations"),
];

/// A field's kind: how its value reads and how a typed value is taken.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize)]
#[serde(rename_all = "snake_case")]
pub enum Kind {
    Text,
    Name,
    Int,
    Real,
    Money,
    /// A game day, shown as a date.
    Day,
    /// Whole years since a day, worked out from it.
    Age,
    Bool,
    Choice,
    Percent,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum Label {
    Plain,
    Spaced,
}

/// The values a choice field takes, from a query of (value, label); `by` names the field of the same row whose
/// value the query takes as `?1`.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Choices {
    sql: &'static str,
    label: Label,
    by: Option<&'static str>,
}

impl Choices {
    const fn of(sql: &'static str, label: Label) -> Self {
        Self { sql, label, by: None }
    }
}

/// The table cell a field edits, through the rowid the section's query selects for its table's alias.
#[derive(Debug, Clone, PartialEq, Eq)]
struct Target {
    alias: String,
    table: &'static str,
    column: &'static str,
}

#[derive(Debug, Clone, PartialEq)]
struct Field {
    key: String,
    label: String,
    kind: Kind,
    expr: String,
    target: Option<Target>,
    choices: Option<Choices>,
    /// An expression over the row that makes this field read-only when true.
    lock: Option<&'static str>,
}

/// A section's query: an id and a label for each row, a lock that makes a row read-only, and its fields.
#[derive(Debug, Clone, PartialEq)]
struct Spec {
    id: &'static str,
    title: String,
    row_id: &'static str,
    row_label: String,
    locked: &'static str,
    from: String,
    fields: Vec<Field>,
}

/// A cell's place in the database, which an edit names.
#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct CellRef {
    pub table: String,
    pub rowid: i64,
    pub column: String,
}

#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct FieldView {
    pub key: String,
    pub label: String,
    pub kind: Kind,
    pub editable: bool,
    /// The values a choice field takes in every row, as (value, label).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub choices: Option<Vec<(i64, String)>>,
}

#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct CellView {
    pub value: Cell,
    pub text: String,
    /// Where an edit of the cell goes; None for a cell that can't change.
    pub target: Option<CellRef>,
    /// The values a choice cell takes when they depend on its row, as (value, label).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub choices: Option<Vec<(i64, String)>>,
}

#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct RowView {
    pub id: i64,
    pub label: String,
    pub cells: Vec<CellView>,
}

/// A section's rows as the editor shows them.
#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct View {
    pub id: String,
    pub title: String,
    pub fields: Vec<FieldView>,
    pub rows: Vec<RowView>,
}

impl View {
    pub fn field(&self, key: &str) -> Option<usize> {
        self.fields.iter().position(|f| f.key.eq_ignore_ascii_case(key))
    }

    pub fn row(&self, id: i64) -> Option<&RowView> {
        self.rows.iter().find(|r| r.id == id)
    }

    /// The values the choice cell in row `row` (an index) of field `field` (an index) takes.
    pub fn choices(&self, row: usize, field: usize) -> Option<&[(i64, String)]> {
        let cell = self.rows.get(row)?.cells.get(field)?;
        cell.choices
            .as_deref()
            .or(self.fields.get(field)?.choices.as_deref())
    }
}

impl Kind {
    /// How a typed value for a field of this kind reads.
    pub fn hint(self) -> Hint {
        match self {
            Kind::Name => Hint::Name,
            Kind::Day => Hint::Day,
            Kind::Bool => Hint::Bool,
            Kind::Percent => Hint::Percent,
            _ => Hint::Plain,
        }
    }
}

struct Builder {
    fields: Vec<Field>,
}

impl Builder {
    fn new() -> Self {
        Self { fields: Vec::new() }
    }

    fn show(mut self, key: &str, label: &str, kind: Kind, expr: &str) -> Self {
        self.fields.push(Field {
            key: key.into(),
            label: label.into(),
            kind,
            expr: expr.into(),
            target: None,
            choices: None,
            lock: None,
        });
        self
    }

    fn edit(
        mut self,
        key: &str,
        label: &str,
        kind: Kind,
        alias: &str,
        table: &'static str,
        column: &'static str,
    ) -> Self {
        self.fields.push(Field {
            key: key.into(),
            label: label.into(),
            kind,
            expr: format!("{alias}.{}", quote(column)),
            target: Some(Target {
                alias: alias.into(),
                table,
                column,
            }),
            choices: None,
            lock: None,
        });
        self
    }

    fn choose(mut self, choices: Choices) -> Self {
        if let Some(f) = self.fields.last_mut() {
            f.kind = Kind::Choice;
            f.choices = Some(choices);
        }
        self
    }

    fn locked_when(mut self, lock: &'static str) -> Self {
        if let Some(f) = self.fields.last_mut() {
            f.lock = Some(lock);
        }
        self
    }
}

/// The staff types the editor has a section for: (section id, StaffType).
const STAFF: &[(&str, i64)] = &[
    ("drivers", 0),
    ("chiefs", 1),
    ("engineers", 2),
    ("aero", 3),
    ("directors", 4),
];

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

fn staff(db: &Db, id: &'static str, staff_type: i64, title: &str) -> Result<Spec> {
    let stats = stat_names(db, staff_type)?;
    let mut b = Builder::new()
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
        b = b.edit("code", "Code", Kind::Name, "d", "Staff_DriverData", "DriverCode");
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
        id,
        title: title.into(),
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
    })
}

/// What the team `t` spent this season that counts against the cost cap.
fn cap_spent() -> String {
    format!(
        "(SELECT -coalesce(sum(x.Value), 0) FROM Finance_Transactions x WHERE x.TeamID = t.TeamID \
         AND x.AffectsCostCap = 1 AND x.Day >= {CAP_FROM} AND x.Day < {CAP_TO})"
    )
}

/// The pit crews of the F1 teams, a row each with a column for each of their stats.
fn pit_crew(db: &Db) -> Result<Spec> {
    let stats: Vec<(i64, String)> = db
        .conn
        .prepare(
            "SELECT DISTINCT p.StatID, e.Name FROM Staff_PitCrew_PerformanceStats p \
             JOIN Staff_Enum_PerformanceStatTypes e ON e.Value = p.StatID ORDER BY p.StatID",
        )
        .and_then(|mut s| {
            s.query_map([], |r| Ok((r.get(0)?, r.get::<_, String>(1)?)))?
                .collect()
        })
        .map_err(sql)?;
    let mut b = Builder::new().show("team", "Team", Kind::Text, "t.TeamName");
    let mut joins = String::new();
    for (stat, name) in &stats {
        let alias = format!("p{stat}");
        b = b.edit(
            &format!("stat{stat}"),
            &names::spaced(name),
            Kind::Real,
            &alias,
            "Staff_PitCrew_PerformanceStats",
            "Val",
        );
        joins.push_str(&format!(
            " LEFT JOIN Staff_PitCrew_PerformanceStats {alias} ON {alias}.TeamID = t.TeamID AND {alias}.StatID = {stat}"
        ));
    }
    Ok(Spec {
        id: "pitcrew",
        title: title("pitcrew").into(),
        row_id: "t.TeamID",
        row_label: "t.TeamName".into(),
        locked: "0",
        from: format!(
            "FROM Teams t{joins} WHERE t.Formula = 1 \
             AND (t.IsCustomTeam = 0 OR t.TeamID = (SELECT TeamID FROM Player)) ORDER BY t.TeamID"
        ),
        fields: b.fields,
    })
}

/// The current season's F1 drivers by their place in the championship, with where each finished every race run.
fn results(db: &Db) -> Result<Spec> {
    let races: Vec<(i64, String)> = db
        .conn
        .prepare(
            "SELECT r.RaceID, rt.Name FROM Races r JOIN Races_Tracks rt ON rt.TrackID = r.TrackID \
             WHERE r.SeasonID = (SELECT CurrentSeason FROM Player_State) AND r.State = 2 ORDER BY r.Day",
        )
        .and_then(|mut s| {
            s.query_map([], |r| Ok((r.get(0)?, r.get::<_, String>(1)?)))?
                .collect()
        })
        .map_err(sql)?;
    let mut b = Builder::new()
        .show("pos", "Position", Kind::Int, "ds.Position")
        .show(
            "team",
            "Team",
            Kind::Text,
            "(SELECT t.TeamName FROM Races_Results x JOIN Teams t ON t.TeamID = x.TeamID \
              WHERE x.DriverID = ds.DriverID AND x.Season = ds.SeasonID ORDER BY x.RaceID DESC LIMIT 1)",
        )
        .show("points", "Points", Kind::Int, "ds.Points")
        .show(
            "wins",
            "Wins",
            Kind::Int,
            "(SELECT count(*) FROM Races_Results x WHERE x.DriverID = ds.DriverID AND x.Season = ds.SeasonID \
              AND x.FinishingPos = 1)",
        );
    for (round, (race, track)) in races.iter().enumerate() {
        b = b.show(
            &format!("race{race}"),
            &format!("{} {}", round + 1, names::spaced(&names::pretty(track))),
            Kind::Text,
            &format!(
                "(SELECT CASE WHEN x.DNF <> 0 THEN 'DNF' ELSE CAST(x.FinishingPos AS TEXT) END \
                  FROM Races_Results x WHERE x.RaceID = {race} AND x.DriverID = ds.DriverID)"
            ),
        );
    }
    Ok(Spec {
        id: "results",
        title: title("results").into(),
        row_id: "ds.DriverID",
        row_label: "b.FirstName || char(31) || b.LastName".into(),
        locked: "1",
        from: "FROM Races_DriverStandings ds JOIN Staff_BasicData b ON b.StaffID = ds.DriverID \
               WHERE ds.SeasonID = (SELECT CurrentSeason FROM Player_State) AND ds.RaceFormula = 1 \
               ORDER BY ds.Position, ds.DriverID"
            .into(),
        fields: b.fields,
    })
}

/// The sum of a career record over the seasons before the game started and since.
fn record(column: &str) -> String {
    format!("coalesce(rb.{column}, 0) + coalesce(rs.{column}, 0)")
}

fn spec(db: &Db, id: &str) -> Result<Spec> {
    if let Some(&(id, staff_type)) = STAFF.iter().find(|(s, _)| *s == id) {
        return staff(db, id, staff_type, title(id));
    }
    match id {
        "pitcrew" => return pit_crew(db),
        "results" => return results(db),
        _ => {}
    }
    let s = match id {
        "career" => Spec {
            id: "career",
            title: title("career").into(),
            row_id: "1",
            row_label: "'Career'".into(),
            locked: "0",
            from: "FROM Player p JOIN Player_State ps \
                   LEFT JOIN Board_Confidence bc ON bc.Season = ps.CurrentSeason \
                   LEFT JOIN Finance_TeamBalance f ON f.TeamID = p.TeamID"
                .into(),
            fields: Builder::new()
                .edit("first", "First name", Kind::Text, "p", "Player", "FirstName")
                .edit("last", "Last name", Kind::Text, "p", "Player", "LastName")
                .show("team", "Team", Kind::Choice, "p.TeamID")
                .choose(TEAMS)
                .show("day", "Date", Kind::Day, "ps.Day")
                .show("season", "Season", Kind::Int, "ps.CurrentSeason")
                .edit("balance", "Team balance", Kind::Money, "f", "Finance_TeamBalance", "Balance")
                .edit("board", "Board confidence", Kind::Int, "bc", "Board_Confidence", "Confidence")
                .fields,
        },
        "teams" => Spec {
            id: "teams",
            title: title("teams").into(),
            row_id: "t.TeamID",
            row_label: "t.TeamName".into(),
            locked: "0",
            from: "FROM Teams t LEFT JOIN Finance_TeamBalance f ON f.TeamID = t.TeamID \
                   LEFT JOIN Parts_TeamHistory th ON th.TeamID = t.TeamID \
                     AND th.SeasonID = (SELECT CurrentSeason FROM Player_State) \
                   WHERE t.Formula = 1 AND (t.IsCustomTeam = 0 OR t.TeamID = (SELECT TeamID FROM Player)) \
                   ORDER BY t.TeamID"
                .into(),
            fields: Builder::new()
                .show("name", "Team", Kind::Text, "t.TeamName")
                .edit("balance", "Balance", Kind::Money, "f", "Finance_TeamBalance", "Balance")
                .edit("engine", "Engine", Kind::Choice, "th", "Parts_TeamHistory", "EngineManufacturer")
                .choose(ENGINES)
                .locked_when(
                    "EXISTS (SELECT 1 FROM Parts_Enum_EngineManufacturers em WHERE em.TeamID = t.TeamID)",
                )
                .show("cap", "Cost cap", Kind::Money, &format!("({CAP_LIMIT})"))
                .show("cap_spent", "Cost cap spent", Kind::Money, &cap_spent())
                .show("cap_left", "Cost cap left", Kind::Money, &format!("({CAP_LIMIT}) - {}", cap_spent()))
                .show(
                    "drivers",
                    "Drivers",
                    Kind::Int,
                    "(SELECT count(*) FROM Staff_Contracts c JOIN Staff_GameData g ON g.StaffID = c.StaffID \
                     WHERE c.TeamID = t.TeamID AND c.ContractType = 0 AND g.StaffType = 0)",
                )
                .show(
                    "payroll",
                    "Salaries",
                    Kind::Money,
                    "(SELECT sum(Salary) FROM Staff_Contracts c WHERE c.TeamID = t.TeamID AND c.ContractType = 0)",
                )
                .fields,
        },
        "facilities" => Spec {
            id: "facilities",
            title: title("facilities").into(),
            row_id: "h.rowid",
            row_label: "t.TeamName || char(31) || char(30) || bt.Name".into(),
            locked: "0",
            from: "FROM Buildings_HQ h JOIN Teams t ON t.TeamID = h.TeamID \
                   JOIN Building_Enum_Types bt ON bt.Type = h.BuildingType \
                   WHERE t.Formula = 1 ORDER BY h.TeamID, h.BuildingType"
                .into(),
            fields: Builder::new()
                .show("team", "Team", Kind::Text, "t.TeamName")
                .show("building", "Building", Kind::Text, "bt.Name")
                .show("type", "Type", Kind::Int, "h.BuildingType")
                .edit("level", "Level", Kind::Choice, "h", "Buildings_HQ", "BuildingID")
                .choose(LEVELS)
                .edit("condition", "Condition", Kind::Percent, "h", "Buildings_HQ", "DegradationValue")
                .edit("state", "State", Kind::Choice, "h", "Buildings_HQ", "BuildingState")
                .choose(BUILDING_STATES)
                .fields,
        },
        "car" => Spec {
            id: "car",
            title: title("car").into(),
            row_id: "v.rowid",
            row_label: "t.TeamName || char(31) || char(30) || pt.Name || char(31) || char(30) || ps.Name".into(),
            locked: "0",
            from: "FROM (SELECT DISTINCT TeamID, DesignID FROM Parts_CarLoadout WHERE DesignID IS NOT NULL) l \
                   JOIN Teams t ON t.TeamID = l.TeamID JOIN Parts_Designs d ON d.DesignID = l.DesignID \
                   JOIN Parts_Enum_Type pt ON pt.Value = d.PartType \
                   JOIN Parts_Designs_StatValues v ON v.DesignID = d.DesignID \
                   JOIN Parts_Enum_Stats ps ON ps.Value = v.PartStat \
                   WHERE t.Formula = 1 AND ps.Name NOT LIKE 'DEPRECATED%' \
                   ORDER BY t.TeamID, d.PartType, d.DesignID, v.PartStat"
                .into(),
            fields: Builder::new()
                .show("team", "Team", Kind::Text, "t.TeamName")
                .show("part", "Part", Kind::Text, "pt.Name")
                .show("design", "Design", Kind::Int, "d.DesignNumber")
                .show("stat", "Stat", Kind::Text, "ps.Name")
                .edit("rating", "Rating", Kind::Real, "v", "Parts_Designs_StatValues", "UnitValue")
                .edit("value", "Value", Kind::Real, "v", "Parts_Designs_StatValues", "Value")
                .fields,
        },
        "parts" => Spec {
            id: "parts",
            title: title("parts").into(),
            row_id: "i.ItemID",
            row_label: "t.TeamName || char(31) || char(30) || pt.Name || ' #' || i.ManufactureNumber".into(),
            locked: "0",
            from: "FROM Parts_Items i JOIN Parts_Designs d ON d.DesignID = i.DesignID \
                   JOIN Teams t ON t.TeamID = d.TeamID JOIN Parts_Enum_Type pt ON pt.Value = d.PartType \
                   WHERE t.Formula = 1 AND i.BuildWork >= d.BuildWorkMax \
                   ORDER BY d.TeamID, d.PartType, d.DesignNumber, i.ManufactureNumber"
                .into(),
            fields: Builder::new()
                .show("team", "Team", Kind::Text, "t.TeamName")
                .show("part", "Part", Kind::Text, "pt.Name")
                .show("design", "Design", Kind::Int, "d.DesignNumber")
                .show("number", "Number", Kind::Int, "i.ManufactureNumber")
                .show("car", "On car", Kind::Int, "i.AssociatedCar")
                .edit("condition", "Condition", Kind::Percent, "i", "Parts_Items", "Condition")
                .fields,
        },
        "calendar" => Spec {
            id: "calendar",
            title: title("calendar").into(),
            row_id: "r.RaceID",
            row_label: "'Round ' || (SELECT count(*) FROM Races r2 WHERE r2.SeasonID = r.SeasonID AND r2.Day <= r.Day) \
                        || char(31) || char(30) || rt.Name"
                .into(),
            locked: "r.State = 2",
            from: "FROM Races r JOIN Races_Tracks rt ON rt.TrackID = r.TrackID \
                   WHERE r.SeasonID = (SELECT CurrentSeason FROM Player_State) ORDER BY r.Day"
                .into(),
            fields: Builder::new()
                .show(
                    "round",
                    "Round",
                    Kind::Int,
                    "(SELECT count(*) FROM Races r2 WHERE r2.SeasonID = r.SeasonID AND r2.Day <= r.Day)",
                )
                .edit("date", "Race day", Kind::Day, "r", "Races", "Day")
                .locked_when(SEASON_STARTED)
                .edit("track", "Track", Kind::Choice, "r", "Races", "TrackID")
                .choose(TRACKS)
                .locked_when(SEASON_STARTED)
                .edit("weekend", "Weekend", Kind::Choice, "r", "Races", "WeekendType")
                .choose(WEEKENDS)
                .locked_when(SEASON_STARTED)
                .show("state", "State", Kind::Choice, "r.State")
                .choose(RACE_STATES)
                .edit("weather_p", "Practice weather", Kind::Choice, "r", "Races", "WeatherStatePractice")
                .choose(WEATHER)
                .edit("temp_p", "Practice °C", Kind::Real, "r", "Races", "TemperaturePractice")
                .edit("weather_q", "Qualifying weather", Kind::Choice, "r", "Races", "WeatherStateQualifying")
                .choose(WEATHER)
                .edit("temp_q", "Qualifying °C", Kind::Real, "r", "Races", "TemperatureQualifying")
                .edit("weather_r", "Race weather", Kind::Choice, "r", "Races", "WeatherStateRace")
                .choose(WEATHER)
                .edit("temp_r", "Race °C", Kind::Real, "r", "Races", "TemperatureRace")
                .fields,
        },
        "constructors" => Spec {
            id: "constructors",
            title: title("constructors").into(),
            row_id: "ts.TeamID",
            row_label: "t.TeamName".into(),
            locked: "1",
            from: "FROM Races_TeamStandings ts JOIN Teams t ON t.TeamID = ts.TeamID \
                   WHERE ts.SeasonID = (SELECT CurrentSeason FROM Player_State) AND ts.RaceFormula = 1 \
                   ORDER BY ts.Position, ts.TeamID"
                .into(),
            fields: Builder::new()
                .show("pos", "Position", Kind::Int, "ts.Position")
                .show("points", "Points", Kind::Int, "ts.Points")
                .show(
                    "wins",
                    "Wins",
                    Kind::Int,
                    "(SELECT count(*) FROM Races_Results x WHERE x.TeamID = ts.TeamID AND x.Season = ts.SeasonID \
                      AND x.FinishingPos = 1)",
                )
                .show(
                    "podiums",
                    "Podiums",
                    Kind::Int,
                    "(SELECT count(*) FROM Races_Results x WHERE x.TeamID = ts.TeamID AND x.Season = ts.SeasonID \
                      AND x.FinishingPos <= 3)",
                )
                .show(
                    "poles",
                    "Poles",
                    Kind::Int,
                    "(SELECT count(*) FROM Races_Results x WHERE x.TeamID = ts.TeamID AND x.Season = ts.SeasonID \
                      AND x.StartingPos = 1)",
                )
                .show(
                    "dnfs",
                    "Retirements",
                    Kind::Int,
                    "(SELECT count(*) FROM Races_Results x WHERE x.TeamID = ts.TeamID AND x.Season = ts.SeasonID \
                      AND x.DNF <> 0)",
                )
                .fields,
        },
        "records" => Spec {
            id: "records",
            title: title("records").into(),
            row_id: "b.StaffID",
            row_label: "b.FirstName || char(31) || b.LastName".into(),
            locked: "1",
            from: "FROM Staff_BasicData b JOIN Staff_GameData g ON g.StaffID = b.StaffID AND g.StaffType = 0 \
                   LEFT JOIN Staff_Driver_RaceRecordBeforeGameStart rb ON rb.StaffID = b.StaffID AND rb.Formula = 1 \
                   LEFT JOIN Staff_Driver_RaceRecordSinceGameStart rs ON rs.StaffID = b.StaffID AND rs.Formula = 1 \
                   WHERE rb.StaffID IS NOT NULL OR rs.StaffID IS NOT NULL \
                   ORDER BY coalesce(rb.TotalChampionshipWins, 0) + coalesce(rs.TotalChampionshipWins, 0) DESC, \
                     coalesce(rb.TotalWins, 0) + coalesce(rs.TotalWins, 0) DESC, \
                     coalesce(rb.TotalPodiums, 0) + coalesce(rs.TotalPodiums, 0) DESC, b.StaffID"
                .into(),
            fields: Builder::new()
                .show("titles", "Championships", Kind::Int, &record("TotalChampionshipWins"))
                .show("starts", "Starts", Kind::Int, &record("TotalStarts"))
                .show("wins", "Wins", Kind::Int, &record("TotalWins"))
                .show("podiums", "Podiums", Kind::Int, &record("TotalPodiums"))
                .show("poles", "Poles", Kind::Int, &record("TotalPoles"))
                .show("points", "Points", Kind::Int, &record("TotalPointsScored"))
                .show("fastest", "Fastest laps", Kind::Int, &record("TotalFastestLaps"))
                .show("sprints", "Sprint wins", Kind::Int, &record("TotalSprintWins"))
                .show(
                    "first",
                    "First race",
                    Kind::Int,
                    "coalesce(rb.FirstRace, rs.FirstRace)",
                )
                .show(
                    "best",
                    "Best championship",
                    Kind::Int,
                    "nullif(min(coalesce(rb.BestChampionPlace, 99), coalesce(rs.BestChampionPlace, 99)), 99)",
                )
                .fields,
        },
        "regulations" => Spec {
            id: "regulations",
            title: title("regulations").into(),
            row_id: "e.ChangeID",
            row_label: "e.Name".into(),
            locked: "0",
            from: "FROM Regulations_Enum_Changes e ORDER BY e.ChangeID".into(),
            fields: Builder::new()
                .show("name", "Regulation", Kind::Text, "e.Name")
                .edit("value", "Value", Kind::Int, "e", "Regulations_Enum_Changes", "CurrentValue")
                .show("previous", "Previous", Kind::Int, "e.PreviousValue")
                .show("min", "Lowest", Kind::Int, "e.MinValue")
                .show("max", "Highest", Kind::Int, "e.MaxValue")
                .fields,
        },
        other => return Err(Error::Other(format!("the editor has no section {other}"))),
    };
    Ok(s)
}

/// A part of a row's label: a name key read as its name, spaced out when it starts with the record separator
/// (`char(30)` in a section's label query), as for a track's or a part's key.
fn label_part(part: &str) -> String {
    match part.strip_prefix('\u{1e}') {
        Some(key) => names::spaced(&names::pretty(key)),
        None => names::pretty(part),
    }
}

fn label_text(label: Label, raw: &str) -> String {
    let p = names::pretty(raw);
    match label {
        Label::Plain => p,
        Label::Spaced => names::spaced(&p),
    }
}

fn load_choices(db: &Db, c: &Choices, by: Option<&Cell>) -> Result<Vec<(i64, String)>> {
    let params: Vec<rusqlite::types::Value> = by.map(Cell::sql).into_iter().collect();
    db.conn
        .prepare(c.sql)
        .and_then(|mut s| {
            s.query_map(params_from_iter(&params), |r| {
                let label = r.get_ref(1).map(Cell::of)?.text();
                Ok((r.get::<_, i64>(0)?, label))
            })?
            .collect::<rusqlite::Result<Vec<_>>>()
        })
        .map(|v| {
            v.into_iter()
                .map(|(id, l)| (id, label_text(c.label, &l)))
                .collect()
        })
        .map_err(sql)
}

fn show(kind: Kind, value: &Cell, today: i64, choices: Option<&[(i64, String)]>) -> String {
    match (kind, value) {
        (_, Cell::Null) => String::new(),
        (Kind::Name, Cell::Text(t)) => names::pretty(t),
        (Kind::Day, v) => v.int().map(names::date).unwrap_or_else(|| v.text()),
        (Kind::Age, v) => v
            .int()
            .map(|d| names::age(d, today).to_string())
            .unwrap_or_default(),
        (Kind::Bool, v) => match v.int() {
            Some(0) => "No".into(),
            Some(_) => "Yes".into(),
            None => v.text(),
        },
        (Kind::Money, v) => v.int().map(money).unwrap_or_else(|| v.text()),
        (Kind::Percent, v) => v
            .real()
            .map(|r| format!("{:.1}%", r * 100.0))
            .unwrap_or_else(|| v.text()),
        (Kind::Real, Cell::Real(r)) => {
            let s = format!("{r:.2}");
            s.trim_end_matches('0').trim_end_matches('.').to_owned()
        }
        (Kind::Choice, v) => v
            .int()
            .and_then(|i| choices?.iter().find(|(id, _)| *id == i).map(|(_, l)| l.clone()))
            .unwrap_or_else(|| v.text()),
        (_, v) => v.text(),
    }
}

/// `$1,234,567`.
pub fn money(n: i64) -> String {
    let digits = n.unsigned_abs().to_string();
    let mut out = String::new();
    for (i, c) in digits.chars().enumerate() {
        if i > 0 && (digits.len() - i).is_multiple_of(3) {
            out.push(',');
        }
        out.push(c);
    }
    format!("{}${out}", if n < 0 { "-" } else { "" })
}

/// The rows of the section `id`.
pub fn view(db: &Db, id: &str) -> Result<View> {
    let s = spec(db, id)?;
    let mut aliases: Vec<&str> = s
        .fields
        .iter()
        .filter_map(|f| f.target.as_ref().map(|t| t.alias.as_str()))
        .collect();
    aliases.sort_unstable();
    aliases.dedup();
    let mut cols = vec![
        format!("{} AS row_id", s.row_id),
        format!("{} AS row_label", s.row_label),
        format!("{} AS row_locked", s.locked),
        format!("{TODAY} AS row_today"),
    ];
    cols.extend(aliases.iter().map(|a| format!("{a}.rowid AS \"{a}#rowid\"")));
    cols.extend(
        s.fields
            .iter()
            .map(|f| format!("{} AS {}", f.expr, quote(&f.key))),
    );
    let locks: Vec<usize> = (0..s.fields.len())
        .filter(|&i| s.fields[i].lock.is_some())
        .collect();
    cols.extend(locks.iter().map(|&i| {
        format!(
            "{} AS \"{}#locked\"",
            s.fields[i].lock.unwrap_or("0"),
            s.fields[i].key
        )
    }));
    let query = format!("SELECT {} {}", cols.join(", "), s.from);
    let fixed: Vec<Option<Vec<(i64, String)>>> = s
        .fields
        .iter()
        .map(|f| match f.choices {
            Some(c) if c.by.is_none() => load_choices(db, &c, None).map(Some),
            _ => Ok(None),
        })
        .collect::<Result<_>>()?;
    let mut by_cache: HashMap<(usize, i64), Vec<(i64, String)>> = HashMap::new();
    let mut stmt = db.conn.prepare(&query).map_err(sql)?;
    let n_alias = aliases.len();
    let n_fields = s.fields.len();
    type Raw = (i64, String, bool, i64, Vec<Option<i64>>, Vec<Cell>, Vec<bool>);
    let raw: Vec<Raw> = stmt
        .query_map([], |r| {
            let label_cells: Vec<Cell> = (0..n_fields)
                .map(|i| r.get_ref(4 + n_alias + i).map(Cell::of))
                .collect::<rusqlite::Result<_>>()?;
            let mut locked = vec![false; n_fields];
            for (j, &i) in locks.iter().enumerate() {
                locked[i] = r
                    .get::<_, Option<i64>>(4 + n_alias + n_fields + j)?
                    .unwrap_or_default()
                    != 0;
            }
            Ok((
                r.get::<_, Option<i64>>(0)?.unwrap_or_default(),
                r.get_ref(1).map(Cell::of)?.text(),
                r.get::<_, Option<i64>>(2)?.unwrap_or_default() != 0,
                r.get::<_, Option<i64>>(3)?.unwrap_or_default(),
                (0..n_alias)
                    .map(|i| r.get::<_, Option<i64>>(4 + i))
                    .collect::<rusqlite::Result<_>>()?,
                label_cells,
                locked,
            ))
        })
        .and_then(|rows| rows.collect())
        .map_err(sql)?;
    let mut rows = Vec::with_capacity(raw.len());
    for (row_id, label, locked, today, rowids, cells, field_locked) in raw {
        let mut out = Vec::with_capacity(cells.len());
        for (i, (f, value)) in s.fields.iter().zip(&cells).enumerate() {
            let choices = match (f.choices, &fixed[i]) {
                (Some(c), None) => {
                    let by =
                        c.by.and_then(|k| s.fields.iter().position(|g| g.key == k))
                            .map(|j| &cells[j]);
                    let key = (i, by.and_then(Cell::int).unwrap_or(i64::MIN));
                    if let Entry::Vacant(e) = by_cache.entry(key) {
                        e.insert(load_choices(db, &c, by)?);
                    }
                    by_cache.get(&key).cloned()
                }
                _ => None,
            };
            let target = match (&f.target, locked || field_locked[i]) {
                (Some(t), false) => {
                    let at = aliases
                        .iter()
                        .position(|a| *a == t.alias)
                        .expect("alias selected");
                    rowids[at].map(|rowid| CellRef {
                        table: t.table.into(),
                        rowid,
                        column: t.column.into(),
                    })
                }
                _ => None,
            };
            out.push(CellView {
                text: show(f.kind, value, today, choices.as_deref().or(fixed[i].as_deref())),
                value: value.clone(),
                target,
                choices,
            });
        }
        rows.push(RowView {
            id: row_id,
            label: label
                .split('\u{1f}')
                .map(label_part)
                .collect::<Vec<_>>()
                .join(" "),
            cells: out,
        });
    }
    Ok(View {
        id: s.id.into(),
        title: s.title,
        fields: s
            .fields
            .iter()
            .zip(fixed)
            .map(|(f, choices)| FieldView {
                key: f.key.clone(),
                label: f.label.clone(),
                kind: f.kind,
                editable: f.target.is_some(),
                choices,
            })
            .collect(),
        rows,
    })
}

/// A team as the editor draws it: its name, its series, the game's colour for it and whether the player runs it.
#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct TeamInfo {
    pub id: i64,
    pub name: String,
    pub formula: i64,
    /// The team's first colour as 0xRRGGBB.
    pub colour: Option<u32>,
    pub player: bool,
}

/// Every team, F1 first, with its colour from `Teams_Colours` when the database has it.
pub fn teams(db: &Db) -> Result<Vec<TeamInfo>> {
    let colour = match db.table_name("Teams_Colours") {
        Ok(_) => {
            "(SELECT c.Colour FROM Teams_Colours c WHERE c.TeamID = t.TeamID ORDER BY c.ColourID LIMIT 1)"
        }
        Err(_) => "NULL",
    };
    let query = format!(
        "SELECT t.TeamID, t.TeamName, t.Formula, {colour}, t.TeamID = (SELECT TeamID FROM Player LIMIT 1) \
         FROM Teams t ORDER BY t.Formula, t.TeamID"
    );
    db.conn
        .prepare(&query)
        .and_then(|mut s| {
            s.query_map([], |r| {
                Ok(TeamInfo {
                    id: r.get(0)?,
                    name: names::pretty(&r.get_ref(1).map(Cell::of)?.text()),
                    formula: r.get::<_, Option<i64>>(2)?.unwrap_or(1),
                    colour: r.get::<_, Option<i64>>(3)?.map(|c| (c & 0xff_ffff) as u32),
                    player: r.get::<_, Option<bool>>(4)?.unwrap_or(false),
                })
            })?
            .collect()
        })
        .map_err(sql)
}

/// A part's stat compared across the F1 teams, from the designs on their cars: each team's score out of 100, the
/// game's own measure that puts every stat on one scale.
#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct CarStat {
    pub part: String,
    pub stat: String,
    pub teams: Vec<(i64, f64)>,
}

/// Every part stat of the F1 cars, part by part, with each team's score.
pub fn car_stats(db: &Db) -> Result<Vec<CarStat>> {
    let rows: Vec<(String, String, i64, f64)> = db
        .conn
        .prepare(
            "SELECT pt.Name, ps.Name, l.TeamID, avg(v.Value) / 10.0 \
             FROM (SELECT DISTINCT TeamID, PartType, DesignID FROM Parts_CarLoadout WHERE DesignID IS NOT NULL) l \
             JOIN Teams t ON t.TeamID = l.TeamID AND t.Formula = 1 \
             JOIN Parts_Designs_StatValues v ON v.DesignID = l.DesignID \
             JOIN Parts_Enum_Type pt ON pt.Value = l.PartType JOIN Parts_Enum_Stats ps ON ps.Value = v.PartStat \
             WHERE ps.Name NOT LIKE 'DEPRECATED%' \
             GROUP BY l.PartType, v.PartStat, l.TeamID ORDER BY l.PartType, v.PartStat, l.TeamID",
        )
        .and_then(|mut s| {
            s.query_map([], |r| {
                Ok((
                    r.get_ref(0).map(Cell::of)?.text(),
                    r.get_ref(1).map(Cell::of)?.text(),
                    r.get(2)?,
                    r.get::<_, Option<f64>>(3)?.unwrap_or_default(),
                ))
            })?
            .collect()
        })
        .map_err(sql)?;
    let mut out: Vec<CarStat> = Vec::new();
    for (part, stat, team, score) in rows {
        let (part, stat) = (names::spaced(&part), names::spaced(&stat));
        match out.last_mut() {
            Some(last) if last.part == part && last.stat == stat => last.teams.push((team, score)),
            _ => out.push(CarStat {
                part,
                stat,
                teams: vec![(team, score)],
            }),
        }
    }
    Ok(out)
}

/// The section's title without reading its rows.
pub fn title(id: &str) -> &'static str {
    SECTIONS.iter().find(|(s, _)| *s == id).map_or("", |(_, t)| t)
}
