use std::io::{ErrorKind, Read, Write};
use std::net::TcpStream;
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

use serde_json::{Value, json};
use swofty_addon::launcher::LauncherUser;
use swofty_addon::social::{ApiError, ErrorCode};

use super::link::{FILE, LINE_CAP, Server};
use super::*;
use crate::social::{Activity, Presence, RoomRef};
use swofty_addon::helper::HostCall;

const ME: &str = "111111111111111111";
const FRIEND: &str = "222222222222222222";

#[derive(Default)]
struct Fake {
    snapshot: Mutex<Snapshot>,
    on: Mutex<bool>,
    unlisted: Mutex<bool>,
    sent: Mutex<Vec<String>>,
}

impl Social for Fake {
    fn snapshot(&self) -> Arc<Snapshot> {
        Arc::new(self.snapshot.lock().unwrap().clone())
    }
    fn is_from_browser(&self, _: &str) -> bool {
        !*self.unlisted.lock().unwrap()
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
fn an_addon_from_elsewhere_gets_no_friends_even_with_the_switch_on() {
    let (_dir, fake, api) = setup();
    let set = json!({ "text": "Lobby" });
    api.call(caller("you.mine", true), "set_activity", &set).unwrap();
    assert!(api.activity("f1_25").is_some());
    *fake.unlisted.lock().unwrap() = true;
    for method in [
        "friends",
        "recent_players",
        "player",
        "invite",
        "invites",
        "set_activity",
        "answer_invite",
    ] {
        let error = api
            .call(caller("you.mine", true), method, &json!({}))
            .unwrap_err();
        assert_eq!(error.code, ErrorCode::NotAllowed, "{method}");
        assert!(error.message.contains("Addon Browser"), "{}", error.message);
    }
    assert!(api.event("you.mine", &Change::Friends).is_none());
    assert!(api.activity("f1_25").is_none(), "what it set before is gone too");
    for method in ["user", "launcher"] {
        assert!(
            api.call(caller("you.mine", false), method, &json!({})).is_ok(),
            "{method}"
        );
    }
}

#[test]
fn only_an_unchanged_download_the_browser_lists_is_from_the_browser() {
    use crate::catalog::Feed;
    use crate::games::f1_manager_24::addons::Store;
    let dir = tempdir::Dir::new();
    let (root, game) = (dir.path(), "f1_manager_24");
    let store = Store::new(root);
    let addon = store.addons_dir().join("you.mine");
    std::fs::create_dir_all(&addon).unwrap();
    std::fs::write(addon.join("main.js"), "one").unwrap();
    let sha = "ab".repeat(32);
    let entry = json!({ "version": "1.0.0", "url": "https://example.org/a.zip", "sha256": sha, "size": 3 });
    let listing = |id: &str| {
        let all = json!({ "addons": [{ "id": id, "name": "Mine", "latest": entry, "versions": [entry] }] });
        std::fs::write(store.catalog_path(), all.to_string()).unwrap();
    };
    let listed = || browser::from_browser(root, "you.mine");

    listing("you.mine");
    assert!(!listed(), "a copy put in by hand, under a listed id");
    let read = Feed::game(game, store.catalog_path()).cached().unwrap();
    let version = read[0].versions[0].clone();
    crate::store::replaced::note_listed(root, game, "you.mine", &version, &addon).unwrap();
    assert!(listed());
    std::fs::write(addon.join("main.js"), "two").unwrap();
    assert!(!listed(), "changed since the install");
    std::fs::write(addon.join("main.js"), "one").unwrap();
    assert!(listed());
    listing("someone.else");
    assert!(!listed(), "no longer listed");
    assert!(!browser::from_browser(root, "not.installed"));
    assert!(!browser::from_browser(root, "../you.mine"));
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

// A byte at a time, so that nothing past the line is taken off the socket.
fn read(mut stream: &TcpStream) -> Option<Value> {
    let mut line = Vec::new();
    let mut byte = [0; 1];
    while stream.read(&mut byte).ok()? == 1 && byte[0] != b'\n' {
        line.push(byte[0]);
    }
    serde_json::from_slice(&line).ok()
}

/// Whether the launcher closed the connection, rather than only saying nothing.
fn closed(port: u16, sent: &[u8]) -> bool {
    let mut stream = TcpStream::connect(("127.0.0.1", port)).unwrap();
    stream.set_read_timeout(Some(Duration::from_secs(3))).unwrap();
    stream.write_all(sent).ok();
    shut(&stream)
}

fn shut(mut stream: &TcpStream) -> bool {
    match stream.read(&mut [0; 1]) {
        Ok(n) => n == 0,
        Err(e) => !matches!(e.kind(), ErrorKind::WouldBlock | ErrorKind::TimedOut),
    }
}

fn serving(api: &Arc<Api>, dir: &tempdir::Dir) -> Server {
    let addons = vec!["you.mine".to_owned()];
    Server::start(api.clone(), dir.path(), "f1_25", addons, None).unwrap()
}

fn hello(server: &Server) -> String {
    json!({ "hello": { "token": server.file().token, "game": "f1_25" } }).to_string()
}

fn ask(stream: &mut TcpStream, message: Value) -> Value {
    stream.write_all(format!("{message}\n").as_bytes()).unwrap();
    read(stream).unwrap()
}

#[test]
fn http_requests_are_closed_at_the_first_line() {
    let (dir, _, api) = setup();
    let server = serving(&api, &dir);
    let port = server.file().port;
    for method in ["GET", "POST", "OPTIONS"] {
        let request = format!(
            "{method} / HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\nOrigin: https://example.org\r\n\
             Content-Type: application/json\r\n\r\n{}\n",
            hello(&server)
        );
        assert!(closed(port, request.as_bytes()), "{method}");
    }
}

#[test]
fn a_long_line_a_wrong_token_and_no_hello_are_closed() {
    let (dir, _, api) = setup();
    let server = serving(&api, &dir);
    let file = server.file();
    assert_eq!(file.token.len(), 64);
    assert!(closed(file.port, &vec![b'a'; LINE_CAP + 2]));
    let wrong = b"{\"hello\":{\"token\":\"no\",\"game\":\"f1_25\"}}\n";
    assert!(closed(file.port, wrong));
    let request = b"{\"id\":1,\"addon\":\"you.mine\",\"method\":\"friends\"}\n";
    assert!(closed(file.port, request));
    let (mut stream, reply) = talk(file.port, &hello(&server));
    assert_eq!(reply.unwrap()["ok"]["game"], "f1_25");
    stream.write_all(&vec![b'a'; LINE_CAP + 2]).ok();
    assert!(shut(&stream));
}

#[test]
fn a_fifth_connection_is_closed() {
    let (dir, _, api) = setup();
    let server = serving(&api, &dir);
    let port = server.file().port;
    let held: Vec<_> = (0..4).map(|_| talk(port, &hello(&server))).collect();
    assert!(held.iter().all(|(_, reply)| reply.is_some()));
    assert!(closed(port, format!("{}\n", hello(&server)).as_bytes()));
}

#[test]
fn an_addon_that_is_not_on_is_refused() {
    let (dir, _, api) = setup();
    let server = serving(&api, &dir);
    let (mut stream, _) = talk(server.file().port, &hello(&server));
    let call = ask(
        &mut stream,
        json!({ "id": 1, "addon": "you.else", "method": "friends" }),
    );
    assert_eq!(call["error"]["code"], "refused");
    let events = ask(
        &mut stream,
        json!({ "addon": "you.else", "subscribe": ["friends"] }),
    );
    assert_eq!(events["error"]["code"], "refused");
}

#[test]
fn a_restarted_launcher_serves_the_same_port_and_token() {
    let (dir, _, api) = setup();
    let server = serving(&api, &dir);
    let file = server.file();
    let left = std::fs::read(dir.path().join(FILE)).unwrap();
    drop(server);
    assert!(!dir.path().join(FILE).exists());
    let addons = vec!["you.mine".to_owned()];
    let none = Server::resume(api.clone(), dir.path(), "f1_25", addons.clone()).unwrap();
    assert!(none.is_none());
    std::fs::write(dir.path().join(FILE), left).unwrap();
    let again = Server::resume(api, dir.path(), "f1_25", addons).unwrap().unwrap();
    assert_eq!(again.file(), file);
    let (_stream, reply) = talk(file.port, &hello(&again));
    assert!(reply.is_some());
}

const SECRETS: [&str; 7] = [
    "ACCOUNT-ME",
    "ACCOUNT-FRIEND",
    "ACCOUNT-RECENT",
    "discordapp",
    "ROOM-SECRET",
    "OTHER-JOIN",
    "OTHER-TEXT",
];

fn recognisable(fake: &Fake) {
    let mut s = fake.snapshot.lock().unwrap();
    let mut friend = card("ACCOUNT-FRIEND", "Jordi");
    let presence = friend.presence.as_mut().unwrap();
    let activity = presence.activity.as_mut().unwrap();
    activity.room = Some(RoomRef {
        code: Some("ROOM-SECRET".into()),
        host: Some("ROOM-SECRET-HOST".into()),
        ..RoomRef::default()
    });
    activity.addon.as_mut().unwrap().join = Some("OTHER-JOIN".into());
    activity.addon.as_mut().unwrap().id = "you.theirs".into();
    let mut recent = card("ACCOUNT-RECENT", "Ash");
    recent.avatar = Some("https://pictures.example/ACCOUNT-RECENT.png".into());
    s.user.as_mut().unwrap().id = Some("ACCOUNT-ME".into());
    s.friends = vec![friend.clone()];
    s.recent = vec![RecentPlayer {
        user: recent,
        room_name: "ROOM-SECRET-NAME".into(),
        ..RecentPlayer::default()
    }];
    s.invites = vec![
        Invited {
            id: "mine".into(),
            from: friend.clone(),
            addon: "you.mine".into(),
            join: "my-join".into(),
            ..Invited::default()
        },
        Invited {
            id: "theirs".into(),
            from: friend,
            addon: "you.theirs".into(),
            join: "OTHER-JOIN".into(),
            text: "OTHER-TEXT".into(),
            ..Invited::default()
        },
    ];
}

fn all_changes(fake: &Fake) -> Vec<Change> {
    let s = fake.snapshot.lock().unwrap().clone();
    let mut changes = vec![Change::Friends, Change::Presence(Box::new(s.friends[0].clone()))];
    changes.extend(s.invites.into_iter().map(|i| Change::Invite(Box::new(i))));
    changes
}

/// Every call but `user`, which keeps its shape for the add-ons that use it, with the good and the bad params.
fn all_calls(api: &Api) -> Vec<HostCall> {
    let friend = api.opaque_id("you.mine", "ACCOUNT-FRIEND");
    let invite = |to: &str| HostCall::Invite {
        to: to.into(),
        join: "my-join".into(),
        text: None,
    };
    let answer = |id: &str| HostCall::AnswerInvite {
        id: id.into(),
        accept: true,
    };
    let open = |page: &str, id: &str| HostCall::Open {
        page: page.into(),
        id: Some(id.into()),
    };
    vec![
        HostCall::Friends,
        HostCall::RecentPlayers { limit: None },
        HostCall::RecentPlayers { limit: Some(99) },
        HostCall::Player { id: friend.clone() },
        HostCall::Player {
            id: api.opaque_id("you.mine", "ACCOUNT-ME"),
        },
        HostCall::Player {
            id: "ACCOUNT-FRIEND".into(),
        },
        HostCall::SetActivity {
            text: "Lobby".into(),
            join: None,
        },
        HostCall::ClearActivity,
        invite(&friend),
        invite(&friend),
        invite("ACCOUNT-RECENT"),
        HostCall::Invites,
        answer("theirs"),
        answer("mine"),
        open("chat", &friend),
        open("chat", "ACCOUNT-FRIEND"),
        HostCall::Launcher,
    ]
}

fn nothing_private(left: &str) {
    for secret in SECRETS {
        assert!(!left.contains(secret), "{secret} in {left}");
    }
}

#[test]
fn nothing_private_leaves_over_host_calls() {
    let (_dir, fake, api) = setup();
    recognisable(&fake);
    for call in all_calls(&api) {
        let left = match host(&api, caller("you.mine", true), &call) {
            Ok(result) => result.to_string(),
            Err(error) => error,
        };
        nothing_private(&left);
    }
    for change in all_changes(&fake) {
        if let Some((_, data)) = api.event("you.mine", &change) {
            nothing_private(&data.to_string());
        }
    }
}

#[test]
fn nothing_private_leaves_over_the_link() {
    let (dir, fake, api) = setup();
    recognisable(&fake);
    let server = serving(&api, &dir);
    let (mut stream, reply) = talk(server.file().port, &hello(&server));
    nothing_private(&reply.unwrap().to_string());
    let subscribe = json!({ "addon": "you.mine", "subscribe": EVENTS });
    stream.write_all(format!("{subscribe}\n").as_bytes()).unwrap();
    ask(
        &mut stream,
        json!({ "id": 0, "addon": "you.mine", "method": "launcher" }),
    );
    server.publish(&all_changes(&fake));
    let mut heard = Vec::new();
    for _ in 0..3 {
        let event = read(&stream).unwrap();
        nothing_private(&event.to_string());
        heard.push(event["event"].as_str().unwrap().to_owned());
    }
    assert_eq!(heard, ["friends", "presence", "invite"]);
    for call in all_calls(&api) {
        let mut message = serde_json::to_value(&call).unwrap();
        let params = message["params"].clone();
        message["id"] = json!(1);
        message["addon"] = json!("you.mine");
        message["by_player"] = json!(true);
        let reply = ask(&mut stream, message);
        // A refusal may not echo what was asked.
        nothing_private(&reply.to_string());
        assert!(
            reply.get("result").is_some() || reply["error"]["code"].is_string(),
            "{params}"
        );
    }
}

#[test]
fn switching_off_stops_events_at_once() {
    let (dir, fake, api) = setup();
    let server = serving(&api, &dir);
    let (mut stream, _) = talk(server.file().port, &hello(&server));
    let subscribe = json!({ "addon": "you.mine", "subscribe": ["friends", "presence", "invite"] });
    stream.write_all(format!("{subscribe}\n").as_bytes()).unwrap();
    let ping = json!({ "id": 0, "addon": "you.mine", "method": "launcher" });
    ask(&mut stream, ping.clone());
    server.publish(&[Change::Friends]);
    assert_eq!(read(&stream).unwrap()["event"], "friends");
    *fake.on.lock().unwrap() = false;
    server.publish(&all_changes(&fake));
    let next = ask(&mut stream, ping);
    assert!(next.get("event").is_none(), "{next}");
}

#[test]
fn the_api_writes_no_log_line() {
    let sources = [
        include_str!("mod.rs"),
        include_str!("link.rs"),
        include_str!("limits.rs"),
    ];
    for source in sources {
        for writer in ["println!", "eprint", "dbg!", "log::", "app_log", "diagnostics"] {
            assert!(!source.contains(writer), "{writer}");
        }
    }
}
