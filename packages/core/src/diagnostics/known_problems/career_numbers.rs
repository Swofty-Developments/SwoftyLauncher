use super::Diagnosis;
use super::evidence::Evidence;

/// The start of the line the core logs when it closes F1 25 at the session load of a Co-op career whose entrant list
/// this PC does not have (native/src/core/boxes/era/coop_pick.hpp `coop_stop`).
pub(super) const COOP_STOPPED: &str = "[era] Co-op career load stopped: ";

/// The id of [`other_numbers`]'s diagnosis, whose text the crash dialog translates.
pub const OTHER_NUMBERS: &str = "coop_other_numbers";

/// A Co-op career the core stopped because its save holds the addon numbers of another PC.
pub fn other_numbers(e: &Evidence) -> Option<Diagnosis> {
    e.loader.contains(COOP_STOPPED).then(|| Diagnosis {
        id: OTHER_NUMBERS,
        title: "This Co-op career can't load on this PC".to_owned(),
        what: "This career was saved with other addon numbers than this PC uses. F1 25 closed before the session \
               started, because it would have crashed. Nothing from this session was saved."
            .to_owned(),
        steps: vec![
            "Ask the other player to host the career: it was saved with that PC's numbers.".to_owned(),
            "If that doesn't work either, press Send Logs and say which career it is.".to_owned(),
        ],
    })
}
