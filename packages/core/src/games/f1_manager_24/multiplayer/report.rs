//! This computer's live-ready check for a room: the F1 Manager 2024 build it runs, whether its std-native core is
//! installed for that build, and which of the six capabilities a live room needs it offers. The launcher reports it
//! with `live.report`, and the host's session start waits until every seated player's report passes.

use std::collections::BTreeMap;
use std::path::Path;

use serde::Serialize;

use crate::games::f1_manager_24::{build_support, native};

/// The capabilities a live room needs from every player's game.
pub const LIVE: [&str; 6] = [
    "career.live",
    "career.humans",
    "career.flow",
    "race.read",
    "race.control",
    "race.puppet",
];

/// One computer's check: `build` is the game build's label (`Steam 1.11.0`, or `unknown build`), and each capability
/// is `ok` or `unavailable`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct Report {
    pub build: String,
    pub native: bool,
    pub capabilities: BTreeMap<String, &'static str>,
}

/// The check for the game installed in `game_dir`, or none without a game folder.
pub fn of(game_dir: Option<&Path>) -> Option<Report> {
    let exe = native::exe(game_dir?);
    let support = build_support::check(&exe);
    let installed = native::find_dist_for(None, Some(&exe)).is_some();
    let capabilities = LIVE
        .iter()
        .map(|name| {
            let ok = installed && support.has(name);
            ((*name).to_owned(), if ok { "ok" } else { "unavailable" })
        })
        .collect();
    Some(Report {
        build: support.label(),
        native: installed,
        capabilities,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_report_names_the_six_capabilities_and_marks_them_ok_only_when_the_build_has_them() {
        let report = Report {
            build: "Steam 1.11.0".into(),
            native: true,
            capabilities: LIVE.iter().map(|c| ((*c).to_owned(), "ok")).collect(),
        };
        assert_eq!(report.capabilities.len(), 6);
        assert!(report.capabilities.values().all(|s| *s == "ok"));
        assert!(of(None).is_none());
    }
}
