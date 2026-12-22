use rusqlite::{Connection, OptionalExtension};

use super::shift::{exists, sql};
use crate::Result;
use crate::games::f1_manager_24::build::careers::TABLE as MARKER;

pub const NAME: &str = "second_season";

const CAREER: &str = "swofty.f1m-seasons-2020/2020";
const ROOM: &str = "Swofty_Lineage";
/// Monday 15 March 2021, a week before the week of the first race: from here on the season can't be laid out again.
const TOO_LATE: i64 = 44270;
const DUE: &str = include_str!("second_season_due.sql");
const CALENDAR: &str = include_str!("second_season.sql");

/// Gives a 2020 career whose 2021 season the game built from the short 2020 calendar the real one, before any of its
/// rounds has run.
pub fn repair(conn: &Connection, facts: &mut Vec<String>) -> Result<usize> {
    for t in [
        "Player_State",
        "Races",
        "Races_Templates",
        "Races_PracticeResults",
        "Races_QualifyingResults",
        "Races_Results",
        "Sponsorship_RaceBonuses",
        "Parts_InspectionResults",
        "Save_Weekend",
        "Seasons_Deadlines",
        "Seasons_PreSeasonTesting",
        MARKER,
    ] {
        if !exists(conn, "main", t)? {
            return Ok(0);
        }
    }
    if exists(conn, "main", ROOM)? {
        return Ok(0);
    }
    let career: Option<String> = conn
        .query_row(
            &format!("SELECT Value FROM main.{MARKER} WHERE Key = 'career'"),
            [],
            |r| r.get(0),
        )
        .optional()
        .map_err(sql)?;
    if career.as_deref() != Some(CAREER) {
        return Ok(0);
    }
    let Some(today) = conn
        .query_row(DUE, [], |r| r.get::<_, i64>(0))
        .optional()
        .map_err(sql)?
    else {
        return Ok(0);
    };
    if today >= TOO_LATE {
        facts.push(format!(
            "{NAME}: 2021 has the short 2020 calendar, left as it is because the date is past 14 March"
        ));
        return Ok(0);
    }
    let before = conn.total_changes();
    conn.execute_batch(CALENDAR).map_err(sql)?;
    facts.push(format!(
        "{NAME}: replaced the short 2020 calendar of the 2021 season with the 2021 one, with its pre-season testing and sponsor periods"
    ));
    Ok((conn.total_changes() - before) as usize)
}
