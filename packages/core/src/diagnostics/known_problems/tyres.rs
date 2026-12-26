use std::collections::BTreeSet;

use super::Diagnosis;
use super::evidence::Evidence;
use super::stall::PROFILE_LOAD;

const SESSION_ENTERING: &str = "\"StateSession\" None -> Entering";

/// Whether the profile was loaded again after the session started and before the
/// tyre check found cars unplaced: the game's mid-session save restore.
pub(super) fn resumed_mid_session(loader: &str) -> bool {
    let mut entered = false;
    let mut resumed = false;
    for line in loader.lines() {
        if line.contains(SESSION_ENTERING) {
            entered = true;
            resumed = false;
        } else if entered && line.contains(PROFILE_LOAD) {
            resumed = true;
        } else if line.contains(TYRES_UNPLACED) {
            return resumed;
        }
    }
    false
}

/// The log line the core writes for a car whose fitted tyre models were never
/// placed on its wheels.
pub(super) const TYRES_UNPLACED: &str = "fitted tyres were never placed on the wheels";

/// The car of a `[race-control] vehicle 7 retired (was running), lap 14` line.
fn retired_car(line: &str) -> Option<u32> {
    let (_, rest) = line.split_once("[race-control] vehicle ")?;
    let (number, rest) = rest.split_once(' ')?;
    rest.starts_with("retired (was").then(|| number.parse().ok())?
}

/// The car of a [`TYRES_UNPLACED`] line, and whether a player drives it: from
/// `[tyres] car 24 (team 7, AI): fitted tyres were never placed ...`.
fn unplaced_car(line: &str) -> Option<(u32, bool)> {
    let (_, rest) = line.split_once("[tyres] car ")?;
    let (number, rest) = rest.split_once(' ')?;
    let human = rest
        .split_once("):")
        .is_some_and(|(who, _)| who.ends_with(", human"));
    Some((number.parse().ok()?, human))
}

/// The car numbers, humans first, the core's tyre check found without placed
/// tyres. A car that was already out of the race is left out: a mid-session
/// save brings it back without tyres, and it does not drive.
pub(super) fn unplaced_cars(loader: &str) -> (BTreeSet<u32>, BTreeSet<u32>) {
    let (mut human, mut ai) = (BTreeSet::new(), BTreeSet::new());
    let mut retired = BTreeSet::new();
    for line in loader.lines() {
        if line.contains(SESSION_ENTERING) {
            retired.clear();
        } else if let Some(car) = retired_car(line) {
            retired.insert(car);
        } else if line.contains(TYRES_UNPLACED)
            && let Some((car, is_human)) = unplaced_car(line)
            && !retired.contains(&car)
        {
            if is_human { &mut human } else { &mut ai }.insert(car);
        }
    }
    (human, ai)
}

pub(super) fn car_numbers(cars: &BTreeSet<u32>) -> String {
    cars.iter().map(u32::to_string).collect::<Vec<_>>().join(", ")
}

/// A session whose cars drove without tyres: the core's tyre check logged the
/// running cars whose fitted tyre models were never placed on their wheels.
pub fn unplaced_tyres(e: &Evidence) -> Option<Diagnosis> {
    let (human, ai) = unplaced_cars(&e.loader);
    if human.is_empty() && ai.is_empty() {
        return None;
    }
    let who = match (human.is_empty(), ai.is_empty()) {
        (false, true) => format!("your car (car {})", car_numbers(&human)),
        (false, false) => format!(
            "your car (car {}) and {} other car(s)",
            car_numbers(&human),
            ai.len()
        ),
        _ => format!("{} car(s) (cars {})", ai.len(), car_numbers(&ai)),
    };
    if resumed_mid_session(&e.loader) {
        return Some(Diagnosis {
            id: "tyres_not_placed",
            title: "Cars drove without any tyres".to_owned(),
            what: format!(
                "F1 25 did not put the tyres of {who} on the wheels after loading a mid-session save, so they \
                 were invisible. Those cars are not damaged and drive normally."
            ),
            steps: vec![
                "Restart the session, or start it again from the menu, instead of loading the mid-session save."
                    .to_owned(),
                "If it keeps happening in a session you started fresh, press Send Logs so the tyre lines in this \
                 session's log reach support."
                    .to_owned(),
            ],
        });
    }
    Some(Diagnosis {
        id: "tyres_not_placed",
        title: "Cars drove without any tyres".to_owned(),
        what: format!(
            "In this session the tyres of {who} were never put on the wheels, so they were invisible. The \
             car is not damaged and drives normally. This happens when an addon's car or handling data moves \
             the wheels away from where the car's tyre models sit, or when a grid has more cars than F1 25 \
             sets tyres up for."
        ),
        steps: vec![
            "If you installed or updated a car or handling addon just before this, turn it off in your \
             profile, then press Play again."
                .to_owned(),
            "If it keeps happening with every addon off, press Send Logs so the tyre lines in this \
             session's log reach support."
                .to_owned(),
        ],
    })
}
