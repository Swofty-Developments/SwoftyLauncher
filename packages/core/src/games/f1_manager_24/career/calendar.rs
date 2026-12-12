//! Races put on and taken off the current season's calendar, before its first race. A season's race ids follow
//! the order of its days and carry on from the season before, the way the game numbers a calendar it makes.

use rusqlite::{OptionalExtension, params};

use super::db::{Cell, Db, quote, sql};
use super::edit::{self, Change, Edit};
use super::names;
use crate::{Error, Result};

/// The fewest days between two races of a season: a Sunday race, then a Saturday one the week after.
pub const MIN_GAP: i64 = 6;

/// The most races the game runs in a season: a calendar of 25 breaks a career, so a race goes on only where one
/// came off.
pub const MAX_RACES: i64 = 24;

/// How far from its usual weekend a race may move to find a free one, in weeks.
const SEARCH_WEEKS: i64 = 52;

/// The weather the game's template for a track gives a new race.
struct Template {
    rain: f64,
    temperature: f64,
    week: i64,
    weekend: i64,
    start: i64,
}

fn current_season(db: &Db) -> Result<i64> {
    db.conn
        .query_row("SELECT CurrentSeason FROM Player_State", [], |r| r.get(0))
        .map_err(sql)
}

fn today(db: &Db) -> Result<i64> {
    db.conn
        .query_row("SELECT Day FROM Player_State", [], |r| r.get(0))
        .map_err(sql)
}

/// Why the races of `season` can't be added, taken off or reordered now, or nothing when they can: once a race
/// has started, a later season has races, or a table keeps rows for one of its races, its ids are fixed.
pub fn fixed(db: &Db, season: i64) -> Result<Option<String>> {
    let started: i64 = db
        .conn
        .query_row(
            "SELECT count(*) FROM Races WHERE SeasonID = ?1 AND State <> 0",
            [season],
            |r| r.get(0),
        )
        .map_err(sql)?;
    if started > 0 {
        return Ok(Some(format!(
            "the {season} season has started: races are added and taken off before its first race"
        )));
    }
    let later: Option<i64> = db
        .conn
        .query_row(
            "SELECT min(SeasonID) FROM Races WHERE SeasonID > ?1",
            [season],
            |r| r.get(0),
        )
        .map_err(sql)?;
    if let Some(later) = later {
        return Ok(Some(format!("{later} already has a calendar")));
    }
    let links: Vec<(String, String)> = db
        .conn
        .prepare(
            "SELECT m.name, f.\"from\" FROM sqlite_master m, pragma_foreign_key_list(m.name) f \
             WHERE m.type = 'table' AND f.\"table\" = 'Races' COLLATE NOCASE AND m.name <> 'Races'",
        )
        .and_then(|mut s| s.query_map([], |r| Ok((r.get(0)?, r.get(1)?)))?.collect())
        .map_err(sql)?;
    for (table, column) in links {
        let used: bool = db
            .conn
            .query_row(
                &format!(
                    "SELECT EXISTS (SELECT 1 FROM {} WHERE {} IN (SELECT RaceID FROM Races WHERE SeasonID = ?1))",
                    quote(&table),
                    quote(&column)
                ),
                [season],
                |r| r.get(0),
            )
            .map_err(sql)?;
        if used {
            return Ok(Some(format!("{table} already has rows for races of {season}")));
        }
    }
    Ok(None)
}

/// Why the current season's calendar can't take or lose races now, or nothing when it can.
pub fn locked(db: &Db) -> Result<Option<String>> {
    fixed(db, current_season(db)?)
}

/// The tracks that can go on the current season's calendar: the ones the game has a template for that aren't on
/// it, by name.
pub fn addable(db: &Db) -> Result<Vec<(i64, String)>> {
    let season = current_season(db)?;
    let mut out: Vec<(i64, String)> = db
        .conn
        .prepare(
            "SELECT t.TrackID, t.Name FROM Races_Tracks t JOIN Races_Templates rt ON rt.TrackID = t.TrackID \
             WHERE NOT EXISTS (SELECT 1 FROM Races r WHERE r.SeasonID = ?1 AND r.TrackID = t.TrackID)",
        )
        .and_then(|mut s| s.query_map([season], |r| Ok((r.get(0)?, r.get(1)?)))?.collect())
        .map_err(sql)?;
    for (_, name) in &mut out {
        *name = names::spaced(&names::pretty(name));
    }
    out.sort_by(|a, b| a.1.cmp(&b.1));
    Ok(out)
}

fn track_name(db: &Db, track: i64) -> Result<String> {
    db.conn
        .query_row("SELECT Name FROM Races_Tracks WHERE TrackID = ?1", [track], |r| {
            r.get::<_, String>(0)
        })
        .optional()
        .map_err(sql)?
        .map(|n| names::spaced(&names::pretty(&n)))
        .ok_or_else(|| Error::Other(format!("there is no track {track}")))
}

fn template(db: &Db, track: i64, name: &str) -> Result<Template> {
    db.conn
        .query_row(
            "SELECT (RainMin + RainMax) / 2.0, (TemperatureMin + TemperatureMax) / 2.0, WeekOfYear, WeekendType, \
             StartingWeekDay FROM Races_Templates WHERE TrackID = ?1",
            [track],
            |r| {
                Ok(Template {
                    rain: r.get(0)?,
                    temperature: r.get(1)?,
                    week: r.get(2)?,
                    weekend: r.get(3)?,
                    start: r.get(4)?,
                })
            },
        )
        .optional()
        .map_err(sql)?
        .ok_or_else(|| Error::Other(format!("the game has no race weekend for {name}")))
}

/// The first Sunday of `year`, the day the game counts a template's weeks from.
fn first_sunday(year: i64) -> Option<i64> {
    let jan1 = names::day(&format!("{year:04}-01-01"))?;
    Some(jan1 + (1 - jan1).rem_euclid(7))
}

/// The race day of a template's weekend in `year`: the Sunday of its week, or the day before for a weekend that
/// starts on a Wednesday.
fn usual_day(year: i64, t: &Template) -> Option<i64> {
    Some(first_sunday(year)? + 7 * t.week + t.start - 4)
}

fn year_of(day: i64) -> i64 {
    names::date(day)[..4].parse().unwrap_or_default()
}

/// What keeps a race of `season` off `day`, or nothing.
fn clash(day: i64, season: i64, today: i64, taken: &[i64]) -> Option<String> {
    let date = names::date(day);
    if year_of(day) != season {
        return Some(format!("{date} is not in {season}"));
    }
    if day <= today {
        return Some(format!("{date} has gone by in the career"));
    }
    taken.iter().find(|t| (day - **t).abs() < MIN_GAP).map(|t| {
        format!(
            "{date} is less than {MIN_GAP} days from the race on {}",
            names::date(*t)
        )
    })
}

/// The sky a race with a `rain` chance gets: the game's states 1 (sunny) to 8 (light rain).
fn sky(rain: f64) -> i64 {
    match rain {
        r if r >= 0.5 => 8,
        r if r >= 0.25 => 4,
        r if r > 0.0 => 2,
        _ => 1,
    }
}

/// Gives the races of `season` the ids that follow the season before, in the order of their days.
pub(super) fn renumber(db: &Db, season: i64) -> Result<()> {
    let ids: Vec<i64> = db
        .conn
        .prepare("SELECT RaceID FROM Races WHERE SeasonID = ?1 ORDER BY Day, RaceID")
        .and_then(|mut s| s.query_map([season], |r| r.get(0))?.collect())
        .map_err(sql)?;
    let Some(&lowest) = ids.iter().min() else {
        return Ok(());
    };
    let before: Option<i64> = db
        .conn
        .query_row(
            "SELECT max(RaceID) FROM Races WHERE SeasonID < ?1",
            [season],
            |r| r.get(0),
        )
        .map_err(sql)?;
    let first = before.map_or(lowest, |b| b + 1);
    if ids.iter().enumerate().all(|(i, id)| *id == first + i as i64) {
        return Ok(());
    }
    let mut set = db
        .conn
        .prepare("UPDATE Races SET RaceID = ?1 WHERE RaceID = ?2")
        .map_err(sql)?;
    for (i, id) in ids.iter().enumerate() {
        set.execute(params![-1 - i as i64, id]).map_err(sql)?;
    }
    for i in 0..ids.len() as i64 {
        set.execute(params![first + i, -1 - i]).map_err(sql)?;
    }
    let sequence: bool = db
        .conn
        .query_row(
            "SELECT EXISTS (SELECT 1 FROM sqlite_master WHERE name = 'sqlite_sequence')",
            [],
            |r| r.get(0),
        )
        .map_err(sql)?;
    if sequence {
        db.conn
            .execute(
                "UPDATE sqlite_sequence SET seq = (SELECT max(RaceID) FROM Races) WHERE name = 'Races'",
                [],
            )
            .map_err(sql)?;
    }
    Ok(())
}

/// Puts the race days of the current season back in the order of its ids, when they can still change.
pub(super) fn keep_order(db: &mut Db, links: &[(String, i64, String)]) -> Result<()> {
    let season = current_season(db)?;
    if fixed(db, season)?.is_some() {
        return Ok(());
    }
    edit::guarded(db, links, &["Races"], |db| renumber(db, season))
}

/// Puts `track` on the current season's calendar, on `day`, or on the free weekend nearest its usual one when
/// `day` is `None`, with the weather of the game's template for it.
pub(super) fn add(
    db: &mut Db,
    links: &[(String, i64, String)],
    track: i64,
    day: Option<i64>,
) -> Result<Change> {
    let season = current_season(db)?;
    if let Some(why) = fixed(db, season)? {
        return Err(Error::Other(why));
    }
    let name = track_name(db, track)?;
    let on: bool = db
        .conn
        .query_row(
            "SELECT EXISTS (SELECT 1 FROM Races WHERE SeasonID = ?1 AND TrackID = ?2)",
            [season, track],
            |r| r.get(0),
        )
        .map_err(sql)?;
    if on {
        return Err(Error::Other(format!(
            "{name} is already on the {season} calendar"
        )));
    }
    let races: i64 = db
        .conn
        .query_row("SELECT count(*) FROM Races WHERE SeasonID = ?1", [season], |r| {
            r.get(0)
        })
        .map_err(sql)?;
    if races >= MAX_RACES {
        return Err(Error::Other(format!(
            "the {season} calendar has {races} races, the most the game runs: take one off first"
        )));
    }
    let t = template(db, track, &name)?;
    let taken: Vec<i64> = db
        .conn
        .prepare("SELECT Day FROM Races WHERE SeasonID = ?1")
        .and_then(|mut s| s.query_map([season], |r| r.get(0))?.collect())
        .map_err(sql)?;
    let today = today(db)?;
    let day = match day {
        Some(d) => match clash(d, season, today, &taken) {
            Some(why) => return Err(Error::Other(why)),
            None => d,
        },
        None => {
            let usual = usual_day(season, &t)
                .ok_or_else(|| Error::Other(format!("{season} has no calendar days")))?;
            (0..=SEARCH_WEEKS)
                .flat_map(|w| [usual + 7 * w, usual - 7 * w])
                .find(|d| clash(*d, season, today, &taken).is_none())
                .ok_or_else(|| {
                    Error::Other(format!("the {season} calendar has no free weekend for {name}"))
                })?
        }
    };
    let state = sky(t.rain);
    let rain = i64::from(state >= 8);
    let temperature = (t.temperature * 10.0).round() / 10.0;
    let race = edit::guarded(db, links, &["Races"], |db| {
        db.conn
            .execute(
                "INSERT INTO Races (RaceID, SeasonID, Day, TrackID, State, RainPractice, TemperaturePractice, \
                 WeatherStatePractice, RainQualifying, TemperatureQualifying, WeatherStateQualifying, RainRace, \
                 TemperatureRace, WeatherStateRace, WeekendType) \
                 VALUES ((SELECT coalesce(max(RaceID), 0) + 1 FROM Races), ?1, ?2, ?3, 0, ?4, ?5, ?6, ?4, ?5, ?6, \
                 ?4, ?5, ?6, ?7)",
                params![season, day, track, rain, temperature, state, t.weekend],
            )
            .map_err(sql)?;
        renumber(db, season)?;
        db.conn
            .query_row(
                "SELECT RaceID FROM Races WHERE SeasonID = ?1 AND TrackID = ?2",
                [season, track],
                |r| r.get::<_, i64>(0),
            )
            .map_err(sql)
    })?;
    Ok(Change {
        edit: Edit {
            table: "Races".into(),
            rowid: race,
            column: "TrackID".into(),
            value: Cell::Int(track),
        },
        before: Cell::Null,
        label: format!("Calendar: {name} added on {}", names::date(day)),
    })
}

/// Takes the race `race` off the current season's calendar.
pub(super) fn remove(db: &mut Db, links: &[(String, i64, String)], race: i64) -> Result<Change> {
    let (season, track): (i64, i64) = db
        .conn
        .query_row(
            "SELECT SeasonID, TrackID FROM Races WHERE RaceID = ?1",
            [race],
            |r| Ok((r.get(0)?, r.get(1)?)),
        )
        .optional()
        .map_err(sql)?
        .ok_or_else(|| Error::Other(format!("there is no race {race}")))?;
    let current = current_season(db)?;
    if season != current {
        return Err(Error::Other(format!(
            "race {race} is in {season}: only the {current} calendar changes"
        )));
    }
    if let Some(why) = fixed(db, season)? {
        return Err(Error::Other(why));
    }
    let left: i64 = db
        .conn
        .query_row("SELECT count(*) FROM Races WHERE SeasonID = ?1", [season], |r| {
            r.get(0)
        })
        .map_err(sql)?;
    if left <= 1 {
        return Err(Error::Other(format!("the {season} calendar needs a race")));
    }
    let name = track_name(db, track)?;
    edit::guarded(db, links, &["Races"], |db| {
        db.conn
            .execute("DELETE FROM Races WHERE RaceID = ?1", [race])
            .map_err(sql)?;
        renumber(db, season)
    })?;
    Ok(Change {
        edit: Edit {
            table: "Races".into(),
            rowid: race,
            column: "TrackID".into(),
            value: Cell::Null,
        },
        before: Cell::Int(track),
        label: format!("Calendar: {name} taken off"),
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_templates_week_counts_from_the_first_sunday_of_the_year() {
        assert_eq!(first_sunday(2025), Some(45662));
        assert_eq!(names::date(45662), "2025-01-05");
        let week = |week, start| Template {
            rain: 0.0,
            temperature: 20.0,
            week,
            weekend: 0,
            start,
        };
        assert_eq!(usual_day(2025, &week(8, 4)), Some(45718));
        assert_eq!(usual_day(2025, &week(9, 3)), Some(45724));
        assert_eq!(usual_day(2025, &week(11, 4)), Some(45739));
    }

    #[test]
    fn a_race_day_must_be_in_the_season_ahead_and_clear_of_the_others() {
        let taken = [45739];
        assert!(clash(45700, 2024, 45600, &taken).unwrap().contains("not in 2024"));
        assert!(clash(45700, 2025, 45700, &taken).unwrap().contains("gone by"));
        assert!(
            clash(45735, 2025, 45600, &taken)
                .unwrap()
                .contains("less than 6 days")
        );
        assert_eq!(clash(45733, 2025, 45600, &taken), None);
        assert_eq!(clash(45745, 2025, 45600, &taken), None);
    }

    #[test]
    fn the_sky_follows_the_rain_chance() {
        assert_eq!(sky(0.0), 1);
        assert_eq!(sky(0.1), 2);
        assert_eq!(sky(0.3), 4);
        assert_eq!(sky(0.6), 8);
    }
}
