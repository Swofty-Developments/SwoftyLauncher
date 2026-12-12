//! What the launcher tells friends it is doing, and when it marks the player away on its own.

use std::time::Duration;

use swofty_core::social::{ActivityKind, ActivityReport, Status};
use swofty_i18n::{tr, trf};

/// No input for this long, with the game closed, marks the player away.
pub(crate) const AWAY_AFTER: Duration = Duration::from_secs(10 * 60);
/// An activity has to hold this long before it is sent.
pub(crate) const SETTLE: Duration = Duration::from_secs(2);

/// The room this launcher is in, as presence names it.
#[derive(Debug, Clone, PartialEq, Eq)]
pub(crate) struct RoomNow {
    pub(crate) code: String,
    pub(crate) coop: bool,
    /// An F1 Manager 2024 room, which plays a career its players share.
    pub(crate) shared_career: bool,
    pub(crate) members: usize,
    pub(crate) seats: u32,
}

/// What the launcher is doing: in a room or a career, playing, or just open.
pub(crate) fn activity(running: bool, time_trial: bool, room: Option<&RoomNow>) -> ActivityReport {
    let report = |kind, text: String, room: Option<&RoomNow>| ActivityReport {
        kind,
        text,
        room_code: room.map(|r| r.code.clone()),
    };
    match (running, room) {
        (_, Some(r)) if r.shared_career => report(
            ActivityKind::Room,
            super::format::shared_career().to_owned(),
            room,
        ),
        (true, Some(r)) if r.coop => report(ActivityKind::Coop, tr("In a Co-op career").to_owned(), room),
        (false, Some(r)) if r.coop => report(ActivityKind::Coop, tr("In a Co-op room").to_owned(), room),
        (_, Some(r)) => report(
            ActivityKind::Room,
            trf!(
                "In a race room · {members}/{seats}",
                members = r.members,
                seats = r.seats
            ),
            room,
        ),
        (true, None) if time_trial => report(
            ActivityKind::TimeTrial,
            tr("In F1 25 · Time Trial").to_owned(),
            None,
        ),
        (true, None) => report(ActivityKind::Playing, tr("In F1 25").to_owned(), None),
        (false, None) => report(ActivityKind::Launcher, tr("In the launcher").to_owned(), None),
    }
}

/// A status the launcher sets on its own.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(crate) enum AutoStatus {
    /// Mark the player away.
    Away,
    /// Take back the away the launcher set.
    Back,
}

/// The status the launcher puts on when a session starts: the one the player picked, or online. An away the server
/// kept from an idle launcher is not a pick, so it doesn't come back.
pub(crate) fn start_status(picked: Option<Status>) -> Status {
    picked.filter(|s| *s != Status::Offline).unwrap_or(Status::Online)
}

/// What to save for a status picked in the menu: nothing for online, which is what an unset pick means.
pub(crate) fn pick(status: Status) -> Option<Status> {
    (!matches!(status, Status::Online | Status::Offline)).then_some(status)
}

/// Whether to change the status on the player's behalf: away once idle with the game closed while online, back
/// once they return or start the game, and never over a status they picked themselves.
pub(crate) fn auto_status(
    status: Status,
    set_away: bool,
    idle: Duration,
    running: bool,
) -> Option<AutoStatus> {
    let idle = idle >= AWAY_AFTER && !running;
    match (set_away, status) {
        (false, Status::Online) if idle => Some(AutoStatus::Away),
        (true, Status::Away) if !idle => Some(AutoStatus::Back),
        _ => None,
    }
}
