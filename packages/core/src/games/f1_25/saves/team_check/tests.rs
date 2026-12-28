use super::*;
use crate::saves::bag::{List, Text, encode};
use crate::saves::plain::fixture::fnv;
use crate::saves::team_carry::{Fix, Refusal, State, broken, carry, merge, read_back};
use crate::saves::vault::{Meta, Reason};

const CAR: u32 = 0x4005;
const TEAM: u32 = 0x4005;
const SLOTS: &str = "my_team_career_26_SaveSlotGameModeComponent";
const CARS: &str = "entrants_system_entrants_system";

fn text(s: &str) -> Value {
    Value::Sstr(Text::new(s))
}

fn bag(entries: Vec<(&str, Value)>) -> Bag {
    let mut out = Bag::new();
    for (key, value) in entries {
        out.push(key, value);
    }
    out
}

fn list(items: Vec<Bag>) -> Value {
    let mut out = List::new();
    out.items = items.into_iter().map(Value::Bag).collect();
    Value::List(out)
}

fn slots(careers: &[(&str, u32, u32)]) -> Bag {
    let slots = careers
        .iter()
        .map(|(name, car, team)| {
            bag(vec![
                ("slot_guid", Value::U64(name.bytes().map(u64::from).sum())),
                ("name", text(name)),
                ("info_date", Value::U64(100)),
                ("info_vehicle", Value::U32(*car)),
                ("info_team", Value::U32(*team)),
            ])
        })
        .collect();
    bag(vec![("data", Value::Bag(bag(vec![("slots", list(slots))])))])
}

fn entrants(cars: &[(u32, &str, &str)], teams: &[(u32, &str)]) -> Bag {
    let cars = cars
        .iter()
        .map(|(id, file, name)| {
            bag(vec![
                ("stat_id", Value::U32(*id)),
                ("file_name", text(file)),
                ("display_name", text(name)),
            ])
        })
        .collect();
    let teams = teams
        .iter()
        .map(|(id, name)| bag(vec![("stat_id", Value::U32(*id)), ("display_name", text(name))]))
        .collect();
    let table = |items| Value::Bag(bag(vec![("list", list(items))]));
    bag(vec![(
        "data",
        Value::Bag(bag(vec![("vehicles", table(cars)), ("teams", table(teams))])),
    )])
}

fn own_entrants() -> Bag {
    entrants(&[(CAR, "myteam_a", "Mine")], &[(TEAM, "Mine")])
}

fn needs() -> Vec<Needs> {
    careers_of(&slots(&[("Old", CAR, TEAM)])).unwrap()
}

#[test]
fn a_career_keeps_its_car_and_team_when_both_are_still_there() {
    let now = entrants_of(&own_entrants());
    assert!(lost(&needs(), &now, &now).is_empty());
}

#[test]
fn a_missing_or_taken_car_or_team_is_lost() {
    let then = entrants_of(&own_entrants());
    for now in [
        entrants(&[], &[(TEAM, "Mine")]),
        entrants(&[(CAR, "myteam_a", "Another")], &[(TEAM, "Mine")]),
        entrants(&[(CAR, "myteam_a", "Mine")], &[]),
        entrants(&[(CAR, "myteam_a", "Mine")], &[(TEAM, "Another")]),
    ] {
        assert_eq!(lost(&needs(), &then, &entrants_of(&now)), ["Old"]);
    }
}

#[test]
fn a_team_the_copy_never_listed_and_a_stock_team_say_nothing() {
    let then = entrants_of(&entrants(&[(CAR, "myteam_a", "Mine")], &[]));
    assert!(lost(&needs(), &then, &then).is_empty());
    let stock = careers_of(&slots(&[("Stock", 5, 7)])).unwrap();
    assert!(lost(&stock, &then, &Entrants::default()).is_empty());
}

fn scratch(name: &str) -> std::path::PathBuf {
    let dir = std::env::temp_dir().join(format!("swofty-team-check-{name}-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&dir);
    std::fs::create_dir_all(&dir).unwrap();
    dir
}

fn write_save(at: &Location, containers: Vec<(&str, Bag)>) {
    let mut held = Bag::new();
    for (name, content) in containers {
        held.push(name, Value::Bag(content));
    }
    let save = bag(vec![("uid", Value::U64(1)), ("containers", Value::Bag(held))]);
    let root = bag(vec![("save_game", Value::Bag(save))]);
    let stream = encode(&root).unwrap();
    let sealed = crate::saves::codec::DecodedData {
        iv: [3u8; 16],
        header: crate::saves::codec::STREAM_HEADER,
        frame: Vec::new(),
        stream: Vec::new(),
    };
    std::fs::create_dir_all(&at.dir).unwrap();
    std::fs::write(at.data_file(), sealed.reseal(&stream, 3).unwrap()).unwrap();
}

fn generation(data: &Path, n: u64, containers: &[(&str, Bag)]) {
    let plain = Plain::of_source(data, "launcher-default");
    let dir = plain.generation_dir(n);
    std::fs::create_dir_all(dir.join("containers")).unwrap();
    let listed: Vec<serde_json::Value> = containers
        .iter()
        .map(|(name, content)| {
            let bytes = encode(content).unwrap();
            std::fs::write(dir.join("containers").join(format!("{}.bag", fnv(name))), &bytes).unwrap();
            serde_json::json!({
                "name": name, "fnv64": fnv(name), "bytes": bytes.len(), "sha256": "x",
                "registered": true, "source": "game"
            })
        })
        .collect();
    let manifest = serde_json::json!({
        "schema": 1, "generation": n, "event": "save", "written_at": 4_000_000_000u64 + n, "containers": listed
    });
    std::fs::write(dir.join("manifest.json"), manifest.to_string()).unwrap();
    std::fs::write(plain.root.join("CURRENT"), n.to_string()).unwrap();
}

#[test]
fn a_restore_is_checked_against_the_newest_entrants() {
    let data = scratch("restore");
    let modes = ["my_team_career_26".to_owned()];
    let check = |n| restore_check(&data, "launcher-default", n, &modes);
    generation(
        &data,
        1,
        &[(SLOTS, slots(&[("Old", CAR, TEAM)])), (CARS, own_entrants())],
    );
    assert_eq!(check(1), Verdict::Kept);
    generation(&data, 2, &[(SLOTS, slots(&[])), (CARS, entrants(&[], &[]))]);
    assert_eq!(check(1), Verdict::Lost(vec!["Old".to_owned()]));
    assert_eq!(check(9), Verdict::Unchecked);
    let driver = ["driver_career_26".to_owned()];
    assert_eq!(
        restore_check(&data, "launcher-default", 9, &driver),
        Verdict::Kept
    );
}

#[test]
fn a_copy_over_a_save_names_the_careers_it_would_strip() {
    let data = scratch("copy");
    let from = Location::of_source(&data, "launcher-other").unwrap();
    let to = Location::of_source(&data, "launcher-default").unwrap();
    assert_eq!(copy_check(&from, &to), Verdict::Kept);
    write_save(
        &to,
        vec![(SLOTS, slots(&[("Old", CAR, TEAM)])), (CARS, own_entrants())],
    );
    write_save(&from, vec![(CARS, entrants(&[], &[]))]);
    assert_eq!(copy_check(&from, &to), Verdict::Lost(vec!["Old".to_owned()]));
    write_save(&from, vec![(CARS, own_entrants())]);
    assert_eq!(copy_check(&from, &to), Verdict::Kept);
    std::fs::write(from.data_file(), b"not a save").unwrap();
    assert_eq!(copy_check(&from, &to), Verdict::Unchecked);
}

#[test]
fn a_whole_version_is_safer_only_when_it_holds_the_career_with_its_car_and_team() {
    let data = scratch("version");
    let modes = ["my_team_career_26".to_owned()];
    generation(
        &data,
        1,
        &[(SLOTS, slots(&[("Old", CAR, TEAM)])), (CARS, own_entrants())],
    );
    let save = Location::of_source(&data, "launcher-default").unwrap();
    let vault = Vault::open(&data, "launcher-default").unwrap();
    let version = |careers: &[(&str, u32, u32)], entrants: Bag, now: i64| {
        write_save(&save, vec![(SLOTS, slots(careers)), (CARS, entrants)]);
        let taken = vault.snapshot(&save, Meta::new(Reason::Manual), now).unwrap();
        taken.snapshot().unwrap().id.clone()
    };
    let safer = |at| safer_version(&data, "launcher-default", 1, &modes, at).unwrap();
    let without_career = version(&[], own_entrants(), 100);
    assert_eq!(safer(100), (without_career, 100, false));
    let without_team = version(&[("Old", CAR, TEAM)], entrants(&[], &[]), 200);
    assert_eq!(safer(200), (without_team, 200, false));
    let kept = version(&[("Old", CAR, TEAM)], own_entrants(), 50);
    assert_eq!(safer(200), (kept, 50, true));
}

fn scene(name: &str, current: Bag) -> (std::path::PathBuf, Location) {
    let data = scratch(name);
    let careers = slots(&[("Old", CAR, TEAM)]);
    generation(&data, 1, &[(SLOTS, careers.clone()), (CARS, own_entrants())]);
    generation(&data, 2, &[(SLOTS, careers.clone()), (CARS, current.clone())]);
    let save = Location::of_source(&data, "launcher-default").unwrap();
    write_save(&save, vec![(SLOTS, careers), (CARS, current)]);
    (data, save)
}

fn newer() -> Bag {
    entrants(&[(0x4006, "myteam_b", "Newer")], &[(0x4006, "Newer")])
}

#[test]
fn a_merge_adds_only_what_is_missing_and_changes_nothing_there() {
    let merged = merge(&newer(), &own_entrants(), &needs()).unwrap().unwrap();
    let both = entrants(
        &[(0x4006, "myteam_b", "Newer"), (CAR, "myteam_a", "Mine")],
        &[(0x4006, "Newer"), (TEAM, "Mine")],
    );
    assert_eq!(merged, both);
    assert!(read_back(&newer(), &merged).is_some());
    assert_eq!(merge(&both, &own_entrants(), &needs()), Ok(None));
}

#[test]
fn a_merge_refuses_a_taken_number_and_an_entry_no_side_has() {
    let taken = entrants(&[(CAR, "myteam_b", "Newer")], &[(TEAM, "Newer")]);
    assert_eq!(merge(&taken, &own_entrants(), &needs()), Err(Refusal::Taken));
    let empty = entrants(&[], &[]);
    assert_eq!(merge(&empty, &empty, &needs()), Err(Refusal::Missing));
}

#[test]
fn bytes_that_changed_an_entry_do_not_read_back() {
    let renamed = entrants(&[(0x4006, "myteam_b", "Renamed")], &[(0x4006, "Newer")]);
    assert!(read_back(&newer(), &renamed).is_none());
}

#[test]
fn carrying_keeps_the_save_first_and_writes_nothing_when_the_number_is_taken() {
    let (data, _) = scene("carry", newer());
    let plain = Plain::of_source(&data, "launcher-default");
    assert!(carry(&data, "launcher-default", &needs(), &own_entrants(), 10).unwrap());
    assert_eq!(plain.newest().unwrap().generation, 3);
    assert_eq!(plain.pending().len(), 1);
    let kept = Vault::open(&data, "launcher-default").unwrap().list().unwrap();
    assert_eq!(kept.len(), 1);

    let (data, _) = scene(
        "taken",
        entrants(&[(CAR, "myteam_b", "Newer")], &[(TEAM, "Newer")]),
    );
    let plain = Plain::of_source(&data, "launcher-default");
    assert!(carry(&data, "launcher-default", &needs(), &own_entrants(), 10).is_err());
    assert_eq!(plain.newest().unwrap().generation, 2);
    assert!(plain.pending().is_empty());
}

#[test]
fn a_broken_career_is_repaired_only_when_allowed_and_else_goes_to_a_new_profile() {
    let (data, save) = scene("broken", newer());
    let vault = Vault::open(&data, "launcher-default").unwrap();
    let careers = slots(&[("Old", CAR, TEAM)]);
    write_save(&save, vec![(SLOTS, careers.clone()), (CARS, own_entrants())]);
    assert!(broken(&data, "launcher-default", true).is_empty());
    let taken_at = vault.snapshot(&save, Meta::new(Reason::Manual), 100).unwrap();
    let version = taken_at.snapshot().unwrap().id.clone();
    write_save(&save, vec![(SLOTS, careers), (CARS, newer())]);
    let fix = |carry| broken(&data, "launcher-default", carry)[0].fix.clone();
    assert!(matches!(
        fix(true),
        Some(Fix::Repair {
            from: State::Generation(1),
            ..
        })
    ));
    assert_eq!(fix(false), Some(Fix::Profile { version, at: 100 }));
}

#[test]
fn a_change_that_never_reached_the_game_can_be_asked_for_again() {
    let (data, _) = scene("again", newer());
    let plain = Plain::of_source(&data, "launcher-default");
    assert!(carry(&data, "launcher-default", &needs(), &own_entrants(), 10).unwrap());
    std::fs::remove_file(plain.root.join("inject.json")).unwrap();
    assert!(carry(&data, "launcher-default", &needs(), &own_entrants(), 20).unwrap());
}

#[test]
fn a_career_no_copy_ever_held_whole_is_not_called_broken() {
    let data = scratch("never");
    let save = Location::of_source(&data, "launcher-default").unwrap();
    write_save(
        &save,
        vec![(SLOTS, slots(&[("Old", CAR, TEAM)])), (CARS, newer())],
    );
    assert!(broken(&data, "launcher-default", true).is_empty());
}
