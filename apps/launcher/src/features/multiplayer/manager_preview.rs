//! F1 Manager 2024's Multiplayer page drawn from made-up rooms, to look at it without a room server or a room. Debug
//! builds only, like the F1 25 room previews: a release build never reads the variable.

use std::path::PathBuf;
use std::sync::OnceLock;
use std::sync::atomic::{AtomicBool, Ordering};

use gpui_kit::*;
use serde_json::{Value, json};
use swofty_core::games::f1_manager_24::multiplayer::{Career, Link, Listed, Look, MissingAddon, Room};
use swofty_core::games::f1_manager_24::saves::{Listed as Save, Meta};
use swofty_core::social::Friend;

use super::manager::{Create, Dialog, Join, Pick};
use crate::shell::Shell;

/// Names one of [`NAMES`]: the page as it shows that room, list or popup.
pub(super) const ENV: &str = "SWOFTY_F1M_MP_PREVIEW";

/// The previews a debug build can show by name, as `SWOFTY_F1M_MP_PREVIEW=<name>`.
pub(super) const NAMES: &[&str] = &[
    "lobby",
    "lobby-empty",
    "host",
    "player",
    "closed",
    "create",
    "join",
    "join-teams",
];

const ME: &str = "u-me";
const NOW_DAY: i64 = 45_802;

/// The preview asked for, in a debug build.
pub(super) fn named(debug: bool, value: Option<&str>) -> Option<&'static str> {
    if !debug {
        return None;
    }
    let value = value?;
    let found = NAMES.iter().copied().find(|n| *n == value);
    if found.is_none() {
        eprintln!(
            "swofty-launcher: {ENV} names no preview; the previews are {}",
            NAMES.join(", ")
        );
    }
    found
}

fn name() -> Option<&'static str> {
    static NAME: OnceLock<Option<&'static str>> = OnceLock::new();
    *NAME.get_or_init(|| named(cfg!(debug_assertions), std::env::var(ENV).ok().as_deref()))
}

/// Whether the page shows a preview: it then opens without a sign-in and never asks the module.
pub(crate) fn active() -> bool {
    name().is_some()
}

/// Puts the preview on the page the first time, and keeps the module away while it shows. False without one.
pub(super) fn hold(shell: &mut Shell, cx: &mut Context<Shell>) -> bool {
    static SHOWN: AtomicBool = AtomicBool::new(false);
    let Some(name) = name() else {
        return false;
    };
    if !SHOWN.swap(true, Ordering::Relaxed) {
        show(shell, name);
        cx.notify();
    }
    shell.manager_read_logos(cx);
    true
}

/// The friends the lobby lists in rooms, in a lobby preview.
pub(super) fn friends() -> Option<Vec<Friend>> {
    name().filter(|n| n.starts_with("lobby"))?;
    serde_json::from_value(json!([
        friend("u-jordi", "Jordi", "online", Some(("F1-K7QX2M", "Jordi", 4))),
        friend("u-maya", "Maya", "away", Some(("F1-R2D9TA", "Theo", 7))),
        friend("u-kai", "Kai", "online", None),
    ]))
    .ok()
}

fn friend(id: &str, name: &str, status: &str, room: Option<(&str, &str, u32)>) -> Value {
    let activity = match room {
        Some((code, host, members)) => json!({
            "kind": "room",
            "text": "In an F1 Manager 2024 room",
            "room": {"code": code, "mode": "shared_career", "host": host, "members": members, "seats": 10,
                     "joinable": true, "game": "f1_manager_24"},
            "game": "f1_manager_24",
        }),
        None => json!({"kind": "launcher", "text": "In the launcher"}),
    };
    json!({"id": id, "handle": name.to_lowercase(), "name": name,
           "presence": {"status": status, "activity": activity, "since": 0}})
}

fn show(shell: &mut Shell, name: &str) {
    let m = &mut shell.manager;
    m.rooms_loaded = true;
    m.rooms = match name {
        "lobby-empty" => Vec::new(),
        _ => rooms(),
    };
    m.shown.saves = Some(saves());
    match name {
        "host" => {
            m.view.room = room(true);
            m.view.link = Some(Link::Live);
            m.view.online = online();
        }
        "player" => {
            m.view.room = room(false);
            m.view.link = Some(Link::Live);
            m.view.online = online();
            m.missing = vec![MissingAddon {
                id: "f1m-realistic-ai".into(),
                version: "1.4.0".into(),
                have: Some("1.3.2".into()),
            }];
        }
        "closed" => {
            m.view.room = room(false);
            m.view.link = Some(Link::Closed("the host closed the room".into()));
            m.view.online = online();
        }
        "create" => {
            m.dialog = Some(Dialog::Create(Create {
                loading: false,
                saves: saves(),
                careers: careers(),
                pick: Some(Pick::Save(PathBuf::from("/saves/save1.sav"))),
                public: false,
            }));
        }
        "join" => m.dialog = Some(Dialog::Join(Join::default())),
        "join-teams" => {
            m.dialog = Some(Dialog::Join(Join {
                look: look(),
                team: Some(6),
            }));
        }
        _ => {}
    }
}

fn rooms() -> Vec<Listed> {
    serde_json::from_value(json!([
        {"code": "F1-K7QX2M", "name": "Sunday league career", "host": {"id": "u-jordi", "name": "Jordi"},
         "members": 4, "max_members": 10},
        {"code": "F1-R2D9TA", "name": "Midfield to champions", "host": {"id": "u-theo", "name": "Theo"},
         "members": 7, "max_members": 10},
        {"code": "F1-P4LM8C", "name": "", "host": {"id": "u-sam", "name": "Sam"}, "members": 1, "max_members": 10},
        {"code": "F1-W9EV3B", "name": "Ten managers, one season", "host": {"id": "u-ana", "name": "Ana"},
         "members": 9, "max_members": 10},
        {"code": "F1-H5NZ6Q", "name": "Rookie friendly", "host": {"id": "u-lea", "name": "Lea"},
         "members": 2, "max_members": 10},
    ]))
    .unwrap_or_default()
}

fn member(user: &str, name: &str, team: i64, team_name: &str, host: bool, standing: &str) -> Value {
    json!({"user": user, "name": name, "host": host, "team": team, "team_name": team_name, "standing": standing})
}

fn room(host: bool) -> Option<Room> {
    let members = match host {
        true => json!([
            member(ME, "Alex", 2, "McLaren", true, "host"),
            member("u-jordi", "Jordi", 1, "Ferrari", false, "current"),
            member("u-maya", "Maya", 6, "Williams", false, "waiting"),
            member("u-kai", "Kai", 10, "Aston Martin", false, "behind"),
        ]),
        false => json!([
            member("u-jordi", "Jordi", 1, "Ferrari", true, "host"),
            member(ME, "Alex", 2, "McLaren", false, "current"),
            member("u-maya", "Maya", 6, "Williams", false, "waiting"),
            member("u-kai", "Kai", 10, "Aston Martin", false, "nothing"),
        ]),
    };
    let now = crate::services::game::now_secs() as i64;
    serde_json::from_value(json!({
        "code": "F1-K7QX2M",
        "name": "Sunday league career",
        "host": host,
        "user": ME,
        "career": "c-4411",
        "slot": "/saves/save31.sav",
        "team": 2,
        "team_name": "McLaren",
        "version": 12,
        "day": NOW_DAY,
        "members": members,
        "warnings": [],
        "status": "took version 12",
        "at": now - 240,
        "career_key": "4411",
        "edits": [
            {"version": 9, "at": now - 3 * 86_400, "summary": "moved the Austrian Grand Prix a week later"},
            {"version": 11, "at": now - 5_400, "summary": "gave Williams a bigger budget"},
        ],
        "host_edits": true,
        "addons": [
            {"id": "f1m-realistic-ai", "version": "1.4.0"},
            {"id": "f1m-2025-calendar", "version": "2.0.1"},
            {"id": "f1m-classic-liveries", "version": "0.9.3"},
        ],
        "room_addons": true,
        "live": true,
    }))
    .ok()
}

fn online() -> std::collections::BTreeMap<String, bool> {
    [(ME, true), ("u-jordi", true), ("u-maya", false), ("u-kai", true)]
        .into_iter()
        .map(|(u, on)| (u.to_owned(), on))
        .collect()
}

/// A save of the made-up manager Alex Morgan: its file, its team's name key and TeamID, its day and round, and how
/// many minutes ago it was written.
fn save(file: &str, (team, team_id): (&str, i64), day: i64, race: i64, minutes_ago: i64) -> Save {
    let now = crate::services::game::now_secs() as i64;
    Save {
        path: PathBuf::from(format!("/saves/{file}")),
        name: file.to_owned(),
        modified: now - minutes_ago * 60,
        size: 48 << 20,
        meta: Some(Meta {
            day,
            team: team.to_owned(),
            team_id,
            current_race: race,
            races_in_season: 24,
            first_name: "Alex".to_owned(),
            last_name: "Morgan".to_owned(),
            ..Meta::default()
        }),
    }
}

fn saves() -> Vec<Save> {
    vec![
        save("save1.sav", ("[TeamName_F1_McLaren]", 2), NOW_DAY, 9, 50),
        save(
            "save2.sav",
            ("[TeamName_F1_Williams]", 6),
            NOW_DAY - 200,
            3,
            2 * 1440,
        ),
        save(
            "save3.sav",
            ("[TeamName_F1_Ferrari]", 1),
            NOW_DAY + 300,
            17,
            9 * 1440,
        ),
    ]
}

fn careers() -> Vec<Career> {
    serde_json::from_value(json!([
        {"career_id": "c-2207", "owned": true, "version": 31,
         "meta": {"label": "Old room career", "team": "Haas"}},
    ]))
    .unwrap_or_default()
}

fn look() -> Option<Look> {
    let choice =
        |team: i64, name: &str, taken: Option<&str>| json!({"team": team, "name": name, "taken": taken});
    serde_json::from_value(json!({
        "code": "F1-K7QX2M",
        "name": "Sunday league career",
        "host": "Jordi",
        "shared": true,
        "choices": [
            choice(1, "Ferrari", Some("Jordi")),
            choice(2, "McLaren", Some("Theo")),
            choice(3, "Red Bull Racing", None),
            choice(4, "Mercedes", None),
            choice(5, "Alpine", None),
            choice(6, "Williams", None),
            choice(7, "Haas", Some("Maya")),
            choice(8, "RB", None),
            choice(9, "Kick Sauber", None),
            choice(10, "Aston Martin", None),
        ],
        "problems": [],
        "room_addons": true,
    }))
    .ok()
}

#[cfg(test)]
mod tests {
    use super::*;
    use core::prelude::v1::test;

    #[test]
    fn only_a_debug_build_previews_the_page() {
        assert_eq!(named(false, Some("lobby")), None);
        assert_eq!(named(true, Some("lobby")), Some("lobby"));
        assert_eq!(named(true, Some("nothing")), None);
        assert_eq!(named(true, None), None);
    }

    #[test]
    fn every_fixture_reads() {
        assert_eq!(rooms().len(), 5);
        assert!(room(true).is_some_and(|r| r.host && r.members.len() == 4 && r.room_addons));
        assert!(room(false).is_some_and(|r| !r.host && r.edits.len() == 2));
        assert!(look().is_some_and(|l| l.choices.len() == 10));
        assert_eq!(careers().len(), 1);
    }
}
