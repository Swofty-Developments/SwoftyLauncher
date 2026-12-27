use std::io::{BufRead, BufReader, Write};
use std::net::TcpStream;
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

use serde_json::{Value, json};
use swofty_addon::launcher::LauncherUser;
use swofty_addon::social::{ApiError, ErrorCode};

use super::link::{FILE, LINE_CAP, Server};
use super::*;
use crate::social::{Activity, Presence};

const ME: &str = "111111111111111111";
const FRIEND: &str = "222222222222222222";

#[derive(Default)]
struct Fake {
    snapshot: Mutex<Snapshot>,
    on: Mutex<bool>,
    sent: Mutex<Vec<String>>,
}

impl Social for Fake {
    fn snapshot(&self) -> Arc<Snapshot> {
        Arc::new(self.snapshot.lock().unwrap().clone())
    }
    fn friends_allowed(&self, _: &str) -> bool {
        *self.on.lock().unwrap()
    }
    fn asked(&self, _: &str) {}
    fn send_invite(&self, to: &str, _: &str, _: &str, _: &str, _: &str) -> Result<String, ApiError> {
        self.sent.lock().unwrap().push(to.into());
        Ok("inv1".into())
    }
    fn answer_invite(&self, _: &str, _: bool) {}
    fn open(&self, _: Page, _: Option<String>) {}
}

fn card(id: &str, name: &str) -> UserCard {
    UserCard {
        id: id.into(),
        name: name.into(),
        handle: name.to_lowercase(),
        avatar: Some(format!("https://cdn.discordapp.com/avatars/{id}/a.png")),
        presence: Some(Presence {
            status: Status::Online,
            activity: Some(Activity {
                text: "In F1 25".into(),
                addon: Some(AddonActivity {
                    id: "you.mine".into(),
                    text: "Lobby".into(),
                    join: Some("secret-join".into()),
                }),
                ..Activity::default()
            }),
            since: 1,
        }),
        ..UserCard::default()
    }
}

fn setup() -> (tempdir::Dir, Arc<Fake>, Arc<Api>) {
    let dir = tempdir::Dir::new();
    let fake = Arc::new(Fake::default());
    *fake.on.lock().unwrap() = true;
    *fake.snapshot.lock().unwrap() = Snapshot {
        reach: Reach::Ready,
        user: Some(LauncherUser {
            id: Some(ME.into()),
            name: "Me".into(),
            avatar_url: None,
        }),
        addon_social: true,
        friends: vec![card(FRIEND, "Jordi")],
        recent: Vec::new(),
        invites: vec![Invited {
            id: "i1".into(),
            from: card(FRIEND, "Jordi"),
            addon: "you.mine".into(),
            join: "room".into(),
            text: String::new(),
            at: 0,
            expires_at: None,
        }],
    };
    let api = Arc::new(Api::new(dir.path(), fake.clone()).unwrap());
    (dir, fake, api)
}

mod tempdir {
    use std::path::{Path, PathBuf};

    pub struct Dir(PathBuf);

    impl Dir {
        pub fn new() -> Self {
            let name = super::hex(&super::random().unwrap()[..8]);
            let path = std::env::temp_dir().join(format!("swofty-launcher-api-{name}"));
            std::fs::create_dir_all(&path).unwrap();
            Self(path)
        }

        pub fn path(&self) -> &Path {
            &self.0
        }
    }

    impl Drop for Dir {
        fn drop(&mut self) {
            std::fs::remove_dir_all(&self.0).ok();
        }
    }
}

fn caller(addon: &'static str, by_player: bool) -> Caller<'static> {
    Caller {
        addon,
        game: "f1_25",
        by_player,
    }
}

fn code(result: Result<Value, ApiError>) -> ErrorCode {
    result.unwrap_err().code
}

#[test]
fn ids_are_per_addon_and_nothing_private_leaves() {
    let (_dir, _, api) = setup();
    let friends = api
        .call(caller("you.other", false), "friends", &json!({}))
        .unwrap();
    let text = friends.to_string();
    assert!(!text.contains(FRIEND) && !text.contains("discord") && !text.contains("secret-join"));
    assert_eq!(friends[0]["id"], api.opaque_id("you.other", FRIEND));
    assert_ne!(
        api.opaque_id("you.other", FRIEND),
        api.opaque_id("you.mine", FRIEND)
    );
    let mine = api
        .call(caller("you.mine", false), "friends", &json!({}))
        .unwrap();
    assert_eq!(mine[0]["presence"]["join"]["data"], "secret-join");
    let invites = api
        .call(caller("you.other", false), "invites", &json!({}))
        .unwrap();
    assert_eq!(invites, json!([]));
}

#[test]
fn the_switch_holds_friend_calls_and_events() {
    let (_dir, fake, api) = setup();
    *fake.on.lock().unwrap() = false;
    for method in [
        "friends",
        "recent_players",
        "player",
        "invite",
        "invites",
        "set_activity",
        "answer_invite",
    ] {
        let result = api.call(caller("you.mine", true), method, &json!({}));
        assert_eq!(code(result), ErrorCode::NotAllowed, "{method}");
    }
    assert!(api.event("you.mine", &Change::Friends).is_none());
    assert!(api.call(caller("you.mine", false), "user", &json!({})).is_ok());
}

#[test]
fn params_and_the_players_own_act() {
    let (_dir, fake, api) = setup();
    let to = api.opaque_id("you.mine", FRIEND);
    let params = json!({ "to": to, "join": "x" });
    assert_eq!(
        code(api.call(caller("you.mine", false), "invite", &params)),
        ErrorCode::Refused
    );
    assert!(fake.sent.lock().unwrap().is_empty());
    for bad in [
        json!({ "text": "a\nb" }),
        json!({ "text": "a".repeat(81) }),
        json!({ "text": "a", "join": "j".repeat(513) }),
    ] {
        let result = api.call(caller("you.mine", false), "set_activity", &bad);
        assert_eq!(code(result), ErrorCode::Refused);
    }
    let stranger = json!({ "id": FRIEND });
    assert_eq!(
        code(api.call(caller("you.mine", false), "player", &stranger)),
        ErrorCode::Refused
    );
}

#[test]
fn invites_and_activity_are_limited() {
    let (_dir, _, api) = setup();
    let start = Instant::now();
    let params = json!({ "to": api.opaque_id("you.mine", FRIEND), "join": "x" });
    api.call_at(caller("you.mine", true), "invite", &params, start)
        .unwrap();
    let again = api.call_at(caller("you.mine", true), "invite", &params, start);
    assert_eq!(code(again), ErrorCode::Busy);
    let set = |text: &str, at| {
        api.call_at(
            caller("you.mine", false),
            "set_activity",
            &json!({ "text": text }),
            at,
        )
        .unwrap();
    };
    set("one", start);
    set("two", start);
    set("three", start);
    assert_eq!(api.activity_at("f1_25", start).unwrap().text, "one");
    let later = start + Duration::from_secs(5);
    assert_eq!(api.activity_at("f1_25", later).unwrap().text, "three");
}

#[test]
fn expired_invites_and_refused_texts_are_gone() {
    let (_dir, fake, api) = setup();
    fake.snapshot.lock().unwrap().invites[0].expires_at = Some(1);
    let invites = api
        .call(caller("you.mine", false), "invites", &json!({}))
        .unwrap();
    assert_eq!(invites, json!([]));
    let answered = api.call(
        caller("you.mine", false),
        "answer_invite",
        &json!({ "id": "i1", "accept": true }),
    );
    assert_eq!(code(answered), ErrorCode::Refused);
    api.refused_activity(&AddonActivity {
        id: "you.mine".into(),
        text: "bad".into(),
        join: None,
    });
    let again = api.call(
        caller("you.mine", false),
        "set_activity",
        &json!({ "text": "bad" }),
    );
    assert_eq!(code(again), ErrorCode::Refused);
}

fn talk(port: u16, first: &str) -> (TcpStream, Option<Value>) {
    let mut stream = TcpStream::connect(("127.0.0.1", port)).unwrap();
    stream.set_read_timeout(Some(Duration::from_secs(5))).unwrap();
    stream.write_all(format!("{first}\n").as_bytes()).ok();
    let reply = read(&stream);
    (stream, reply)
}

fn read(stream: &TcpStream) -> Option<Value> {
    let mut line = String::new();
    BufReader::new(stream).read_line(&mut line).ok()?;
    serde_json::from_str(&line).ok()
}

#[test]
fn the_link_takes_only_its_token_and_listed_addons() {
    let (dir, _, api) = setup();
    let addons = vec!["you.mine".to_owned()];
    let server = Server::start(api.clone(), dir.path(), "f1_25", addons.clone(), None).unwrap();
    let file = server.file();
    assert_eq!(file.token.len(), 64);
    assert!(
        talk(file.port, r#"{"hello":{"token":"no","game":"f1_25"}}"#)
            .1
            .is_none()
    );
    assert!(talk(file.port, "GET / HTTP/1.1").1.is_none());
    assert!(talk(file.port, &"a".repeat(LINE_CAP + 2)).1.is_none());
    let hello = json!({ "hello": { "token": file.token, "game": "f1_25" } }).to_string();
    let (mut stream, reply) = talk(file.port, &hello);
    assert_eq!(reply.unwrap()["ok"]["game"], "f1_25");
    stream
        .write_all(b"{\"id\":1,\"addon\":\"you.else\",\"method\":\"friends\"}\n")
        .unwrap();
    assert_eq!(read(&stream).unwrap()["error"]["code"], "refused");
    drop(server);
    assert!(!dir.path().join(FILE).exists());

    let again = Server::start(api, dir.path(), "f1_25", addons, Some(file.clone())).unwrap();
    assert_eq!(again.file().token, file.token);
}
