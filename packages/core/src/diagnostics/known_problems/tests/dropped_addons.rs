use super::super::dropped_addons::*;
use super::*;

const LOG: &str = "\
2026-12-26 16:54:37.448 [14036] [core] conflict: site site_Ne_HwXmlParseCall at 0x144020216 overlaps redirect site_Ne_HwXmlParseCall at 0x144020216: cpu_optimization.dll(0) vs re_optimization.dll(0)
2026-12-26 16:54:37.448 [14036] [core] conflict: site site_Ne_HwConfigParseCall at 0x14401fb61 overlaps redirect site_Ne_HwConfigParseCall at 0x14401fb61: cpu_optimization.dll(0) vs re_optimization.dll(0)
2026-12-26 16:54:37.448 [14036] [core] addon cpu_optimization.dll dropped: it conflicts with another addon (see the conflict line above); none of its mixins install
2026-12-26 16:54:37.448 [14036] [core] addon re_optimization.dll dropped: it conflicts with another addon (see the conflict line above); none of its mixins install
";

fn with_plugins(loader: &str) -> Evidence {
    let mut e = with_names(
        ev(loader, &[]),
        &[
            ("jonno.cpu-optimization", "CPU Optimization"),
            ("xanpavle.re-optimization", "F1 25 RE-Optimization"),
        ],
    );
    e.plugins = [
        ("cpu_optimization.dll", "jonno.cpu-optimization"),
        ("re_optimization.dll", "xanpavle.re-optimization"),
    ]
    .into_iter()
    .map(|(dll, id)| (dll.to_owned(), id.to_owned()))
    .collect();
    e
}

#[test]
fn addons_that_drop_each_other_are_named_together() {
    let d = dropped_addons(&with_plugins(LOG)).expect("the dropped lines are recognised");
    assert_eq!(d.id, "addons_dropped");
    assert!(
        d.what
            .starts_with("CPU Optimization and F1 25 RE-Optimization change the same places"),
        "{}",
        d.what
    );
    assert_eq!(d.steps.len(), 1);
    assert!(d.steps[0].starts_with("Turn off all but one"), "{:?}", d.steps);
}

#[test]
fn a_single_dropped_addon_is_named_once() {
    let line = LOG.lines().nth(3).expect("the fourth line");
    let d = dropped_addons(&with_plugins(&format!("{line}\n{line}\n"))).expect("the line is recognised");
    assert_eq!(
        d.title,
        "F1 25 RE-Optimization did not fully work in this session"
    );
}

#[test]
fn a_core_set_another_reason_and_an_unknown_plugin_say_nothing() {
    for line in [
        "[core] addon swofty_core.dll (career contents) dropped: it conflicts with another addon (see the conflict line above); none of its mixins install",
        "[core] addon re_optimization.dll dropped: needs Game_NewThing, which does not resolve on this build; none of its mixins install",
        "[core] addon other.dll dropped: it conflicts with another addon (see the conflict line above); none of its mixins install",
        "",
    ] {
        assert!(dropped_addons(&with_plugins(line)).is_none(), "{line}");
    }
}
