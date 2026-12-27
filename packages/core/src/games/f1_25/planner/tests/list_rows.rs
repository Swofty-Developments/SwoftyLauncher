use swofty_formats::gvdb::{Record, instance_count_path};
use swofty_formats::hash::fnv1a64;

use super::*;

const LISTS: &str = "entrants.entrant_lists";
const POOL_25: &str = "entrants.entrant_lists.entrant_list_0";
const POOL_26: &str = "entrants.entrant_lists.entrant_list_1";
const STOCK_25: [&str; 18] = [
    "aiden_jackson",
    "callie_mayer",
    "senna",
    "schumacher",
    "villeneuve",
    "button",
    "hakkinen",
    "massa",
    "webber",
    "coulthard",
    "voisin",
    "zagazeta",
    "tsolov",
    "tramnitz",
    "leigh",
    "tonizza",
    "opmeer",
    "blakeley",
];
const STOCK_26: [&str; 17] = [
    "senna",
    "schumacher",
    "villeneuve",
    "button",
    "hakkinen",
    "massa",
    "webber",
    "coulthard",
    "voisin",
    "zagazeta",
    "tsolov",
    "tramnitz",
    "leigh",
    "tonizza",
    "opmeer",
    "blakeley",
    "rasmussen",
];

fn pools() -> Gvdb {
    let mut records = vec![Record::new(&instance_count_path(LISTS, "entrant_list"), 0, "2")];
    let lists: [(&str, &str, &[&str]); 2] = [
        (POOL_25, "f1_2025_driver_pool", &STOCK_25),
        (POOL_26, "f1_2026_driver_pool", &STOCK_26),
    ];
    for (list, label, rows) in lists {
        records.push(Record::new(&format!("{list}._metadata_"), 4, label));
        records.push(Record::new(
            &instance_count_path(list, "entrant"),
            0,
            rows.len().to_string(),
        ));
        for (i, driver) in rows.iter().enumerate() {
            let row = format!("{list}.entrant_{i}");
            records.push(Record::new(&format!("{row}._metadata_"), 4, *driver));
            records.push(Record::new(&format!("{row}.entrant_reference"), 4, *driver));
        }
    }
    Gvdb::new(records)
}

fn add(pool: &str, driver: &str) -> String {
    let list = format!("{LISTS}.entrant_list[_metadata_={pool}]");
    format!(
        r#"{{"op":"db.add-row","table":"{list}","from":"{list}.entrant[_metadata_=opmeer]","set":{{"_metadata_":"{driver}","entrant_reference":"{driver}"}}}}"#
    )
}

fn set(pool: &str, field: &str, value: &str) -> String {
    let (row, field) = field.rsplit_once('.').unwrap_or(("", field));
    let dot = if row.is_empty() { "" } else { "." };
    format!(
        r#"{{"op":"db.set","select":"{LISTS}.entrant_list[_metadata_={pool}]{dot}{row}","field":"{field}","value":"{value}"}}"#
    )
}

fn count(pool: &str, n: usize) -> String {
    set(pool, "_entrant_instancecount_", &n.to_string())
}

/// What F2 Revamp 0.9.5 does to the two pools.
fn cutter() -> Vec<(&'static str, String)> {
    [
        set("f1_2025_driver_pool", "entrant_12._metadata_", "blakeley"),
        set("f1_2025_driver_pool", "entrant_12.entrant_reference", "blakeley"),
        count("f1_2025_driver_pool", 17),
        set("f1_2026_driver_pool", "entrant_10._metadata_", "rasmussen"),
        set("f1_2026_driver_pool", "entrant_10.entrant_reference", "rasmussen"),
        count("f1_2026_driver_pool", 16),
    ]
    .map(|op| ("cutter", op))
    .to_vec()
}

fn added() -> Vec<String> {
    (0..5).map(|i| format!("added_{i}")).collect()
}

fn adder() -> Vec<(&'static str, String)> {
    ["f1_2025_driver_pool", "f1_2026_driver_pool"]
        .iter()
        .flat_map(|pool| {
            added()
                .into_iter()
                .map(move |driver| ("adder", add(pool, &driver)))
        })
        .collect()
}

struct Built {
    db: Gvdb,
    lines: Vec<String>,
    copies: Vec<Copy>,
}

fn build_with(keep: bool, ops: Vec<(&'static str, String)>) -> Built {
    let features = Features::default();
    let opt_in = BTreeSet::new();
    let mut p = Planner::new(&features, &opt_in).keep_list_rows(keep);
    for (addon, json) in &ops {
        p.push(op(addon, json));
    }
    let mut db = pools();
    let stock: HashSet<u64> = db.records.iter().map(|r| r.key).collect();
    let mut report = DbReport::default();
    p.apply_db_report(&mut db, &stock, &HashSet::new(), &mut report)
        .unwrap();
    let keys: HashSet<u64> = db.records.iter().map(|r| r.key).collect();
    assert!(stock.is_subset(&keys), "a stock record is gone");
    assert_eq!(keys.len(), db.records.len(), "a record is there twice");
    let lines = report
        .lines
        .into_iter()
        .filter(|l| l.contains("sets the row count of"))
        .collect();
    Built {
        db,
        lines,
        copies: p.take_copies(),
    }
}

fn build(ops: Vec<(&'static str, String)>) -> Built {
    build_with(true, ops)
}

/// The drivers of `list` the game reads; every row's label and reference name the same driver.
fn drivers(db: &Gvdb, list: &str) -> Vec<String> {
    let n: usize = db
        .get_text(&instance_count_path(list, "entrant"))
        .unwrap()
        .parse()
        .unwrap();
    (0..n)
        .map(|i| {
            let row = format!("{list}.entrant_{i}");
            let driver = db.get_text(&format!("{row}.entrant_reference")).unwrap();
            assert_eq!(
                db.get_text(&format!("{row}._metadata_")).as_deref(),
                Some(&*driver)
            );
            driver
        })
        .collect()
}

/// The stock drivers in order, with `out`'s row given to the last one, then `more`.
fn expected(stock: &[&str], out: &str, more: &[String]) -> Vec<String> {
    let (last, rest) = stock.split_last().unwrap();
    rest.iter()
        .map(|d| if *d == out { *last } else { *d }.to_owned())
        .chain(more.iter().cloned())
        .collect()
}

fn both(
    first: Vec<(&'static str, String)>,
    then: Vec<(&'static str, String)>,
) -> Vec<(&'static str, String)> {
    first.into_iter().chain(then).collect()
}

#[test]
fn a_shortened_list_keeps_the_rows_another_addon_added_in_both_load_orders() {
    for ops in [both(adder(), cutter()), both(cutter(), adder())] {
        let built = build(ops);
        for (list, stock) in [(POOL_25, &STOCK_25[..]), (POOL_26, &STOCK_26[..])] {
            let now = drivers(&built.db, list);
            assert_eq!(now, expected(stock, "tsolov", &added()));
            assert!(!now.contains(&"tsolov".to_owned()));
            let last = stock.last().unwrap();
            assert_eq!(now.iter().filter(|d| d == last).count(), 1);
        }
    }
}

#[test]
fn the_build_says_what_it_kept_only_when_rows_were_hidden() {
    let built = build(both(adder(), cutter()));
    assert_eq!(
        built.lines,
        [
            "cutter: sets the row count of f1_2025_driver_pool to 17; the build takes out 1 row(s) and keeps the rows other addons added (5 of adder), so the count is 22",
            "cutter: sets the row count of f1_2026_driver_pool to 16; the build takes out 1 row(s) and keeps the rows other addons added (5 of adder), so the count is 21",
        ]
    );
    assert!(build(both(cutter(), adder())).lines.is_empty());
    assert!(build(cutter()).lines.is_empty());
}

#[test]
fn an_addon_alone_shortens_the_games_list_as_before() {
    let (on, off) = (build(cutter()), build_with(false, cutter()));
    assert_eq!(drivers(&on.db, POOL_25), expected(&STOCK_25, "tsolov", &[]));
    assert_eq!(drivers(&on.db, POOL_26), expected(&STOCK_26, "tsolov", &[]));
    assert_eq!(on.db.to_bytes(), off.db.to_bytes());
}

#[test]
fn switched_off_the_count_stays_as_it_was_set() {
    let built = build_with(false, both(adder(), cutter()));
    assert_eq!(drivers(&built.db, POOL_26), expected(&STOCK_26, "tsolov", &[]));
    assert!(built.lines.is_empty());
}

#[test]
fn an_addons_own_rows_count_with_the_games_when_it_sets_the_count() {
    let own = |n| {
        vec![
            ("own", add("f1_2026_driver_pool", "own_0")),
            ("own", add("f1_2026_driver_pool", "own_1")),
            ("own", count("f1_2026_driver_pool", n)),
        ]
    };
    let with = |tail: &[&str]| -> Vec<String> {
        STOCK_26
            .iter()
            .map(|d| (*d).to_owned())
            .chain(added())
            .chain(tail.iter().map(|d| (*d).to_owned()))
            .collect()
    };
    assert_eq!(
        drivers(&build(both(adder(), own(19))).db, POOL_26),
        with(&["own_0", "own_1"])
    );
    assert_eq!(
        drivers(&build(both(adder(), own(18))).db, POOL_26),
        with(&["own_0"])
    );
}

#[test]
fn a_later_addon_adds_after_the_moved_rows_and_brings_no_old_row_back() {
    let mut ops = both(adder(), cutter());
    ops.push(("late", add("f1_2026_driver_pool", "late_0")));
    ops.push(("late", add("f1_2026_driver_pool", "late_1")));
    let built = build(ops);
    let mut more = added();
    more.extend(["late_0".to_owned(), "late_1".to_owned()]);
    assert_eq!(drivers(&built.db, POOL_26), expected(&STOCK_26, "tsolov", &more));
    let rows: Vec<&Copy> = built
        .copies
        .iter()
        .filter(|c| c.row.starts_with(POOL_26))
        .collect();
    assert_eq!(rows.len(), more.len());
    for (copy, driver) in rows.iter().zip(&more) {
        assert_eq!(
            built.db.get_text(&format!("{}._metadata_", copy.row)).as_ref(),
            Some(driver)
        );
    }
}

#[test]
fn a_second_addon_that_shortens_the_list_keeps_the_added_rows_too() {
    let mut ops = both(adder(), cutter());
    ops.push(("second", count("f1_2026_driver_pool", 15)));
    let mut want = expected(&STOCK_26, "tsolov", &[]);
    want.pop();
    want.extend(added());
    assert_eq!(drivers(&build(ops).db, POOL_26), want);
}

#[test]
fn the_written_database_holds_its_records_in_the_order_the_game_searches() {
    let built = build(both(adder(), cutter()));
    let written = Gvdb::parse(&built.db.to_bytes()).unwrap();
    assert!(written.records.windows(2).all(|w| w[0].key_hi() <= w[1].key_hi()));
    assert_eq!(written.records.len(), built.db.records.len());
    assert_eq!(drivers(&written, POOL_26), drivers(&built.db, POOL_26));
    let past = fnv1a64(format!("{POOL_26}.entrant_21._metadata_"));
    assert!(written.records.iter().all(|r| r.key != past));
}
