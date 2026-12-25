use super::super::career_numbers::{COOP_STOPPED, OTHER_NUMBERS, other_numbers};
use super::*;

const STOPPED: &str = "\
2026-12-26 14:24:25.912 [20436] [era] Co-op career load: the saved entrant list is not on this PC; setup mode f1_swp offers one list, f1_sw_progressive_grid, but the career's numbers don't fit this PC (not loaded here: team 693, car 893,894)
2026-12-26 14:24:35.308 [30384] [era] Co-op career load stopped: the saved entrant list is not on this PC; setup mode f1_swp offers one list, f1_sw_progressive_grid, but the career's numbers don't fit this PC (not loaded here: team 693, car 893,894). The career was saved with other add-on numbers than this PC uses. F1 25 closes now instead of crashing on it
";

#[test]
fn a_coop_career_with_another_pcs_numbers_says_so() {
    let d = other_numbers(&ev(STOPPED, &[])).expect("the stopped load is recognised");
    assert_eq!(d.id, OTHER_NUMBERS);
    assert!(
        d.what.contains("other addon numbers than this PC uses"),
        "{}",
        d.what
    );
    assert!(d.steps[0].contains("the other player to host"), "{:?}", d.steps);
    assert!(log_needles().contains(&COOP_STOPPED));
}

#[test]
fn a_coop_career_that_loaded_and_other_stops_are_not_this_problem() {
    for log in [
        "2026-12-26 14:24:25.912 [20436] [era] Co-op career load: the saved entrant list is not on this PC; setup mode f1_swp offers one list, f1_sw_progressive_grid, and every team, car and driver of the career is known here; loading it\n",
        "2026-12-26 14:24:25.912 [20436] [era] Driver Career load stopped: the game left the entrants manager's list empty\n",
        "",
    ] {
        assert!(other_numbers(&ev(log, &[])).is_none(), "{log}");
    }
}
