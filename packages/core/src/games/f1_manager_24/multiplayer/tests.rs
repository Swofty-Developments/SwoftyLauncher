use std::path::{Path, PathBuf};

use base64::Engine;
use base64::engine::general_purpose::STANDARD;
use md5::{Digest, Md5};
use serde_json::{Value, json};

use super::host::{ADDON_ID, answer, install, set_bridge};
use super::{
    Link, Live, Look, MissingAddon, Refusal, Room, RoomAddons, RoomCareer, SUMMARY_MAX, Standing,
    edit_summary, get_room_addons,
};
use crate::games::f1_manager_24::addons::{OPTIONS_FILE, Store};
use crate::games::f1_manager_24::career::Db;
use crate::games::f1_manager_24::career::tests::fixture_db;
use crate::games::f1_manager_24::saves::gvas::Value as G;
use crate::games::f1_manager_24::saves::tests::{career_file, temp};
use crate::games::f1_manager_24::saves::{self, BACKUPS};
use crate::online::modules::{Kind, Unavailable};

fn md5(bytes: &[u8]) -> String {
    crate::game_folder::baseline::hex(&Md5::digest(bytes))
}

fn b64(bytes: &[u8]) -> String {
    STANDARD.encode(bytes)
}

fn unb64(v: &Value) -> Vec<u8> {
    STANDARD.decode(v.as_str().unwrap()).unwrap()
}

#[test]
fn the_module_reads_a_saves_databases_and_description() {
    let db = fixture_db();
    let sav = career_file([&db, b"older", b"oldest"]);
    let got = answer(&json!({ "op": "save.decode", "sav": b64(&sav) })).unwrap();
    assert_eq!(unb64(&got["db"]), db);
    assert_eq!(unb64(&got["older"]["0"]), b"older");
    assert_eq!(unb64(&got["older"]["1"]), b"oldest");
    assert_eq!(got["meta"]["checksum"], md5(&db));
    assert_eq!(got["meta"]["day"], 45737);
    let refused = answer(&json!({ "op": "save.decode", "sav": b64(b"not a save") })).unwrap_err();
    assert!(!refused.is_empty());
}

#[test]
fn a_write_keeps_a_backup_describes_the_career_seats_the_older_copies_and_sets_each_checksum() {
    let dir = temp("mp-host-write");
    let (root, path) = (dir.join("data"), dir.join("save3.sav"));
    let db = fixture_db();
    let sav = career_file([&db, b"older", b"oldest"]);
    std::fs::write(&path, b"what was there").unwrap();
    let edited = {
        let d = Db::open(&db).unwrap();
        d.conn
            .execute_batch("UPDATE Player SET FirstName = 'Hal', LastName = 'Member', TeamID = 1; UPDATE Player_State SET Day = 45740;")
            .unwrap();
        d.bytes().unwrap()
    };
    let got = answer(&json!({
        "op": "save.write",
        "root": root,
        "path": path,
        "sav": b64(&sav),
        "db": b64(&edited),
        "older": { "0": b64(b"older"), "1": b64(b"oldest moved") },
        "describe": true,
        "backups": { "team": 1, "first": "Hal", "last": "Member", "key": "[TeamName_F1_Ferrari]" },
    }))
    .unwrap();
    let back = saves::read(&path).unwrap();
    assert_eq!(back.db, edited);
    assert_eq!(back.older, [b"older".to_vec(), b"oldest moved".to_vec()]);
    let meta = back.meta().unwrap();
    assert_eq!(
        (
            meta.first_name.as_str(),
            meta.last_name.as_str(),
            meta.team_id,
            meta.day
        ),
        ("Hal", "Member", 1, 45740)
    );
    assert_eq!(meta.team, "[TeamName_F1_Ferrari]");
    assert_eq!(meta.checksum, md5(&edited));
    assert_eq!(
        got["meta"]["checksum"],
        md5(&edited),
        "the answer is the description written"
    );
    for (i, older) in back.older.iter().enumerate() {
        let block = back.gvas.get("m_metadataBackup", i as i32).unwrap();
        assert_eq!(block.field("TeamID").and_then(G::int), Some(1));
        assert_eq!(block.field("FirstName").and_then(G::str), Some("Hal"));
        assert_eq!(
            block.field("Team").and_then(G::str),
            Some("[TeamName_F1_Ferrari]")
        );
        assert_eq!(
            block.field("Checksum").and_then(G::str),
            Some(md5(older).as_str())
        );
    }
    let kept = saves::backups(&root);
    assert_eq!(kept.len(), 1);
    assert!(kept[0].starts_with(root.join(BACKUPS)));
    assert_eq!(std::fs::read(&kept[0]).unwrap(), b"what was there");

    let plain = answer(&json!({
        "op": "save.write",
        "root": root,
        "path": dir.join("save4.sav"),
        "sav": b64(&sav),
        "db": b64(&db),
        "older": { "0": b64(b"older"), "1": b64(b"oldest") },
        "describe": false,
        "backups": null,
    }))
    .unwrap();
    assert_eq!(
        std::fs::read(dir.join("save4.sav")).unwrap(),
        sav,
        "an unchanged save is written back byte for byte"
    );
    assert_eq!(plain["meta"]["first_name"], "Test", "and isn't described again");
    std::fs::remove_dir_all(&dir).ok();
}

#[test]
fn the_module_peeks_at_and_lists_the_saves() {
    let dir = temp("mp-host-list");
    let db = fixture_db();
    std::fs::write(dir.join("save0.sav"), career_file([&db, b"older", b"oldest"])).unwrap();
    std::fs::write(dir.join("notes.txt"), b"not a save").unwrap();
    let meta = answer(&json!({ "op": "save.peek", "path": dir.join("save0.sav") })).unwrap();
    assert_eq!(meta["checksum"], md5(&db));
    let listed = answer(&json!({ "op": "saves.list", "dir": dir })).unwrap();
    let listed = listed.as_array().unwrap();
    assert_eq!(listed.len(), 1);
    assert_eq!(listed[0]["name"], "save0");
    assert_eq!(listed[0]["meta"]["day"], 45737);
    assert!(answer(&json!({ "op": "save.peek", "path": dir.join("notes.txt") })).is_err());
    std::fs::remove_dir_all(&dir).ok();
}

#[test]
fn the_multiplayer_addon_goes_in_and_out_and_takes_the_bridge() {
    let root = temp("mp-host-addon");
    answer(&json!({ "op": "addon", "root": root, "on": true })).unwrap();
    let store = Store::new(&root);
    assert!(store.enabled().contains(&ADDON_ID.to_owned()));
    assert!(store.addons_dir().join(ADDON_ID).join("swofty.json").is_file());
    answer(&json!({ "op": "addon.bridge", "root": root, "url": "http://127.0.0.1:47820/swofty/mp/x" }))
        .unwrap();
    let options = store.addon_data_dir(ADDON_ID).join(OPTIONS_FILE);
    let read: Value = crate::read_json(&options).unwrap();
    assert_eq!(read["bridge"], "http://127.0.0.1:47820/swofty/mp/x");
    let before = std::fs::metadata(&options).unwrap().modified().unwrap();
    set_bridge(&root, "http://127.0.0.1:47820/swofty/mp/x").unwrap();
    assert_eq!(std::fs::metadata(&options).unwrap().modified().unwrap(), before);
    install(&root, false).unwrap();
    assert!(!store.enabled().contains(&ADDON_ID.to_owned()));
    assert!(answer(&json!({ "op": "nope" })).unwrap_err().contains("nope"));
    std::fs::remove_dir_all(&root).ok();
}

#[test]
fn the_page_reads_the_modules_room_look_and_live_state() {
    let room: Room = serde_json::from_value(json!({
        "code": "F1-ABC123",
        "host": false,
        "user": "200",
        "team": 3,
        "team_name": "Red Bull Racing",
        "version": 4,
        "ledger": ["ab"],
        "members": [{ "user": "100", "name": "Host", "host": true, "team": 2, "waiting": false,
                      "standing": "host", "team_name": "McLaren" }],
        "team_names": { "1": "Ferrari" },
    }))
    .unwrap();
    assert_eq!(room.team_name.as_deref(), Some("Red Bull Racing"));
    assert_eq!(room.members[0].standing, Standing::Host);
    assert_eq!(room.members[0].team_name.as_deref(), Some("McLaren"));
    let look: Look = serde_json::from_value(json!({
        "code": "F1-ABC123", "name": "", "host": "Host", "shared": true, "problems": [],
        "taken": { "2": "Host" }, "teams": {},
        "choices": [{ "team": 1, "name": "Ferrari", "taken": null }, { "team": 2, "name": "McLaren", "taken": "Host" }],
    }))
    .unwrap();
    assert_eq!(look.choices[1].taken.as_deref(), Some("Host"));
    let live: Live = serde_json::from_value(json!({
        "link": { "state": "down", "why": "the room's live connection dropped" },
        "online": { "100": true },
        "busy": false,
        "syncs": 3,
    }))
    .unwrap();
    assert_eq!(
        live.link,
        Some(Link::Down("the room's live connection dropped".into()))
    );
    let none: Live = serde_json::from_value(json!({ "link": null, "online": {}, "busy": false })).unwrap();
    assert_eq!(none.link, None);
}

#[test]
fn a_module_the_server_refuses_reads_as_no_access_and_none_on_the_server_as_unsupported() {
    let refused = |why: &str, status| Unavailable {
        why: why.into(),
        kind: Kind::Refused,
        status,
    };
    assert_eq!(
        Refusal::of(&refused("needs the beta role", 0)).reason,
        "not_allowed"
    );
    let none = Refusal::of(&refused("none published", 0));
    assert_eq!(none.reason, "unsupported");
    assert!(none.message.contains("doesn't offer"), "{}", none.message);
    assert_eq!(Refusal::of(&refused("your sign-in expired", 401)).reason, "");
    let away = Unavailable {
        why: "couldn't reach the server".into(),
        kind: Kind::Unreachable,
        status: 0,
    };
    assert_eq!(Refusal::of(&away).reason, "");
}

#[test]
fn the_db_editor_edits_a_room_career_only_as_its_host_on_the_rooms_save() {
    let slot = PathBuf::from("/saves/save1.sav");
    let room = |host| Room {
        host,
        slot: Some(slot.clone()),
        career_key: Some("K1".into()),
        host_edits: true,
        ..Room::default()
    };
    let other = Path::new("/saves/autosave.sav");
    assert_eq!(RoomCareer::of(None, "K1", &slot), RoomCareer::Not);
    assert_eq!(RoomCareer::of(Some(&room(true)), "K2", other), RoomCareer::Not);
    assert_eq!(RoomCareer::of(Some(&room(true)), "K1", &slot), RoomCareer::Host);
    assert_eq!(RoomCareer::of(Some(&room(true)), "K1", other), RoomCareer::Copy);
    assert_eq!(
        RoomCareer::of(Some(&room(false)), "K1", other),
        RoomCareer::Member
    );
    assert_eq!(
        RoomCareer::of(Some(&room(false)), "K9", &slot),
        RoomCareer::Member
    );
    assert!(RoomCareer::Member.read_only() && RoomCareer::Copy.read_only());
    assert!(!RoomCareer::Host.read_only() && !RoomCareer::Not.read_only());
    let read: Room = serde_json::from_value(json!({
        "code": "F1-ABC123", "host": true, "career_key": "K1", "editing": 1700000000,
        "edits": [{ "version": 4, "at": 1700000001, "summary": "Ferrari: balance" }],
    }))
    .unwrap();
    assert_eq!(read.career_key.as_deref(), Some("K1"));
    assert_eq!(read.editing, Some(1700000000));
    assert_eq!(read.edits[0].summary, "Ferrari: balance");
}

#[test]
fn a_room_from_the_first_published_module_leaves_the_db_editor_as_it_was() {
    let slot = Path::new("/saves/save1.sav");
    let first = |host: bool| -> Room {
        serde_json::from_value(json!({
            "code": "F1-ABC123", "name": "Room", "host": host, "user": "100", "career": "c1",
            "career_key": "K1", "slot": slot, "team": 2, "team_name": "Ferrari", "version": 3,
            "members": [], "warnings": [], "status": "", "at": 0,
        }))
        .unwrap()
    };
    for host in [true, false] {
        let room = first(host);
        assert!(!room.host_edits && room.editing.is_none() && room.edits.is_empty());
        assert_eq!(RoomCareer::of(Some(&room), "K1", slot), RoomCareer::Not);
        assert_eq!(
            RoomCareer::of(Some(&room), "K1", Path::new("/saves/autosave.sav")),
            RoomCareer::Not
        );
    }
    let mut now = first(true);
    now.host_edits = true;
    assert_eq!(RoomCareer::of(Some(&now), "K1", slot), RoomCareer::Host);
}

#[test]
fn an_edits_summary_names_each_change_once_and_counts_the_rest() {
    assert_eq!(edit_summary([]), "");
    assert_eq!(
        edit_summary([
            "Ferrari: Balance",
            " ",
            "Lewis Hamilton: Cornering",
            "Ferrari: Balance"
        ]),
        "Ferrari: Balance; Lewis Hamilton: Cornering"
    );
    let many: Vec<String> = (1..=9).map(|i| format!("Change {i}")).collect();
    assert_eq!(
        edit_summary(many.iter().map(String::as_str)),
        "Change 1; Change 2; Change 3; Change 4; Change 5; Change 6; and 3 more"
    );
    let long = "x".repeat(SUMMARY_MAX + 50);
    let cut = edit_summary([long.as_str()]);
    assert_eq!(cut.chars().count(), SUMMARY_MAX);
    assert!(cut.ends_with('…'));
}

#[test]
fn a_room_addon_installed_here_at_the_rooms_version_is_turned_on() {
    let root = temp("mp-room-addons");
    let src = root.join("src/a.track");
    std::fs::create_dir_all(src.join("ui/swofty/addons/a.track")).unwrap();
    std::fs::write(
        src.join("swofty.json"),
        json!({
            "id": "a.track", "name": "A track", "version": "0.1.4", "author": "swofty",
            "compat": { "game": "f1_manager_24" }, "kind": ["ui"],
        })
        .to_string(),
    )
    .unwrap();
    std::fs::write(
        src.join("ui/swofty/addons/a.track/main.js"),
        b"define([], function () {});",
    )
    .unwrap();
    let data = root.join("data");
    let store = Store::new(&data);
    store.install_folder(&src, None).unwrap();
    store.set_enabled("a.track", false).unwrap();
    assert!(store.on().is_empty());
    let missing = [MissingAddon {
        id: "a.track".into(),
        version: "0.1.4".into(),
        have: None,
    }];
    assert_eq!(
        get_room_addons(&data, None, &missing).unwrap(),
        ["turned a.track 0.1.4 on"]
    );
    assert_eq!(store.on()[0].manifest.id, "a.track");
    assert_eq!(get_room_addons(&data, None, &[]).unwrap(), Vec::<String>::new());
    let read: RoomAddons = serde_json::from_value(json!({
        "addons": [{ "id": "a.track", "version": "0.1.4" }],
        "missing": [{ "id": "a.track", "version": "0.1.4", "have": "0.1.3" }],
        "other": [],
    }))
    .unwrap();
    assert_eq!(read.missing[0].have.as_deref(), Some("0.1.3"));
}
