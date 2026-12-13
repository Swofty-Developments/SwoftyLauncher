//! Adding a round to the current season. The Calendar page asks for nothing else: a custom track or a stock track the
//! season doesn't race goes on as a new round on a free day and never takes a round's place. The core lane that proves
//! how many rounds a career takes past 24 replaces these bodies; the page calls only this module.

use super::calendar;
use super::db::Db;
use super::edit::Writer;
use super::swap::Custom;
use crate::Result;

/// The most rounds a season may have for now; the lane that proves it in game sets the real number.
pub const MAX_ROUNDS: i64 = 40;

/// A track's free days: every day of the current season a round can still go on, and the one nearest the week the
/// game usually races the track.
#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct Free {
    pub days: Vec<i64>,
    pub suggested: Option<i64>,
}

/// The days a round at `track` can go on; `custom` is the custom track in that slot, when there is one.
pub fn free_days(db: &Db, track: i64, custom: Option<&Custom>) -> Result<Free> {
    let like = custom.map(|c| (c.base, c.track.name.as_str()));
    let (days, suggested) = calendar::free_days(db, track, like)?;
    Ok(Free { days, suggested })
}

/// Adds a round at `track` on `day`, with the weekend and weather the game's template for the track gives. A custom
/// track follows the template of the stock track it is built on. Gives the new race's id.
pub fn add_round(w: &mut Writer, track: i64, day: i64, custom: Option<&Custom>) -> Result<i64> {
    let like = custom.map(|c| (c.base, c.track.name.as_str()));
    calendar::add_with(w, track, Some(day), like, MAX_ROUNDS)
}
