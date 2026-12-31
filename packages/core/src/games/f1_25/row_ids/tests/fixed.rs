use super::*;
use crate::row_ids::fixed::add_fixed_ids;

fn fixed((table, row): (&str, &str), ids: &[(&str, i64)]) -> FixedIds {
    let mut out = FixedIds::new();
    for (addon, id) in ids {
        out.entry((format!("{table}.{row}"), *id))
            .or_default()
            .insert((*addon).to_owned());
    }
    out
}

fn on(addons: &[&str]) -> Vec<String> {
    addons.iter().map(|a| (*a).to_owned()).collect()
}

#[test]
fn an_op_file_gives_the_ids_it_sets_whatever_its_options_say() {
    let (table, row) = TEAMS;
    let add = |set: &str| {
        format!(r#"{{"op":"db.add-row","table":"{table}","from":"{table}.{row}_0","set":{{{set}}}}}"#)
    };
    let doc = format!(
        r#"{{"ops":[{},{},{}]}}"#,
        add(r#""stat_id":"814""#).replacen('{', r#"{"when":{"option":"portimao"},"#, 1),
        add(r#""stat_id":"{{id}}""#),
        add(r#""_metadata_":"no id""#),
    );
    let mut ids = FixedIds::new();
    add_fixed_ids("c", &serde_json::from_str(&doc).unwrap(), &mut ids);
    assert_eq!(ids, fixed(TEAMS, &[("c", 814)]));
}

#[test]
fn a_new_id_passes_over_a_fixed_id_that_is_free() {
    let mut store = Store::default();
    store.reserve_installed(fixed(TEAMS, &[("c", 6), ("c", 8)]));
    let built = build(TEAMS, 5, &[("a", &["one", "two"])], store);
    assert_eq!((built.ids["one"], built.ids["two"]), (7, 9));
    assert!(built.store.clash_lines(&on(&["a"])).is_empty());
}

#[test]
fn a_package_installed_later_leaves_the_kept_id_and_is_named_as_a_clash() {
    let mut store = build(TEAMS, 5, &[("a", &["one"])], Store::default()).store;
    store.reserve_installed(fixed(TEAMS, &[("c", 6), ("c", 7)]));
    let built = build(TEAMS, 5, &[("a", &["one", "two"])], store);
    assert_eq!((built.ids["one"], built.ids["two"]), (6, 8));
    let lines = built.store.clash_lines(&on(&["a"]));
    assert_eq!(lines.len(), 1, "{lines:?}");
    assert!(lines[0].contains(&key("a", TEAMS, "one")), "{lines:?}");
    assert!(lines[0].ends_with("no row moved, c is off"), "{lines:?}");
}

#[test]
fn with_both_addons_on_the_saved_row_moves_in_either_order() {
    let theirs: (&str, &[&str]) = ("c", &["theirs@6"]);
    let ours: (&str, &[&str]) = ("a", &["one"]);
    for addons in [[theirs, ours], [ours, theirs]] {
        let mut store = build(TEAMS, 5, &[ours], Store::default()).store;
        store.reserve_installed(fixed(TEAMS, &[("c", 6)]));
        let built = build(TEAMS, 5, &addons, store);
        assert_eq!(built.ids["theirs"], 6);
        assert_ne!(built.ids["one"], 6);
        let lines = built.store.clash_lines(&on(&["a", "c"]));
        let moved = format!("the row of a moved to {}", built.ids["one"]);
        assert!(lines.len() == 1 && lines[0].ends_with(&moved), "{lines:?}");
    }
}

#[test]
fn two_packages_with_one_fixed_id_reserve_it_once_and_both_clash() {
    let mut store = Store::default();
    store.reserve_installed(fixed(TEAMS, &[("c", 6), ("d", 6)]));
    let built = build(TEAMS, 5, &[("a", &["one"])], store);
    assert_eq!(built.ids["one"], 7);

    let mut store = build(TEAMS, 5, &[("a", &["one"])], Store::default()).store;
    store.reserve_installed(fixed(TEAMS, &[("c", 6), ("d", 6)]));
    assert_eq!(store.clash_lines(&on(&["a"])).len(), 2);
}

#[test]
fn a_fixed_id_is_given_when_nothing_else_is_free() {
    let mut store = Store::default();
    store.reserve_installed(fixed(PACKAGES, &[("c", 254)]));
    let built = build(PACKAGES, 253, &[("a", &["one"])], store);
    assert_eq!(built.ids["one"], 254);
}

#[test]
fn a_track_takes_an_id_no_package_sets() {
    let mut store = Store::default();
    store.reserve_installed(fixed(("tracks", "Track"), &[("c", STOCK_TRACKS)]));
    let ids = track_build(&mut store, &[("mod.a", "a")], &[]);
    assert_eq!(ids["a"], STOCK_TRACKS + 1);
}
