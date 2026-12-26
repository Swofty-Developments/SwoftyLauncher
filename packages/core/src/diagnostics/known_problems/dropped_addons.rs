use super::Diagnosis;
use super::evidence::Evidence;
use super::wording::{list, name};

/// The end of the line the core writes for an addon whose hooks it left out because they conflict.
const DROPPED: &str = ".dll dropped: it conflicts with another addon";

/// The enabled addons whose plugin the core left out for a hook conflict, by id, in log order. One of the core's own
/// hook sets is named `swofty_core.dll (...)` there, so it doesn't match.
pub(super) fn conflicting(e: &Evidence) -> Vec<String> {
    let mut found: Vec<String> = Vec::new();
    for line in e.loader.lines() {
        let Some((start, _)) = line.split_once(DROPPED) else {
            continue;
        };
        let Some((_, stem)) = start.rsplit_once("[core] addon ") else {
            continue;
        };
        let dll = format!("{}.dll", stem.to_ascii_lowercase());
        if let Some(id) = e.plugins.get(&dll)
            && !found.contains(id)
        {
            found.push(id.clone());
        }
    }
    found
}

/// A session the core ran without the hooks of some addons, because they conflict.
pub fn dropped_addons(e: &Evidence) -> Option<Diagnosis> {
    let names: Vec<String> = conflicting(e).iter().map(|id| name(e, id)).collect();
    let (title, what, step) = match names.as_slice() {
        [] => return None,
        [one] => (
            format!("{one} did not fully work in this session"),
            format!(
                "{one} changes a place in F1 25 that Swofty or another addon already changes. The launcher then \
                 leaves out everything {one} does while the game runs."
            ),
            format!("Look for an update of {one}, or turn it off in your profile."),
        ),
        many => (
            "Some of your addons can't run together".to_owned(),
            format!(
                "{} change the same places in F1 25. The launcher then leaves out everything these addons do while \
                 the game runs.",
                list(many)
            ),
            "Turn off all but one of them in your profile, then press Play again.".to_owned(),
        ),
    };
    Some(Diagnosis {
        id: "addons_dropped",
        title,
        what,
        steps: vec![step],
    })
}
