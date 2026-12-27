//! The launcher's side of the add-on API (`swofty_core::launcher_api`): what it already holds about friends, the
//! player's Friends switches, and the link while F1 25 runs.

use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex, MutexGuard, RwLock};
use std::time::{Duration, Instant};

use gpui_kit::*;
use swofty_core::addon_social::{ApiError, ErrorCode};
use swofty_core::addons::builtin::CORE_ID;
use swofty_core::game::GameId;
use swofty_core::launcher::LauncherUser;
use swofty_core::launcher_api::{
    self, Api, FRIENDS_DEFAULT, Invited, Page as ApiPage, Reach, Snapshot, link,
};
use swofty_core::online::server::sign_in::Session;
use swofty_core::social::client::{Client, SocialError};
use swofty_core::social::{Friendship, Notification, NotificationKind, RecentPlayer};
use swofty_core::time::now_secs;

use super::{Data, Load, Social};
use crate::shell::{Page, Shell};

/// The feature a server lists when it takes add-on activity and invites.
const FEATURE: &str = "addon_social";
/// How long an add-on found to be the Addon Browser's counts as that before its files are read again.
const LISTED_FOR: Duration = Duration::from_secs(300);
/// The same for one that isn't, which the player may have installed from there since.
const UNLISTED_FOR: Duration = Duration::from_secs(30);

enum Action {
    Asked(String),
    Answer { id: String, accept: bool },
    Open { page: ApiPage, id: Option<String> },
}

#[derive(Default)]
pub(crate) struct Bridge {
    snapshot: RwLock<Arc<Snapshot>>,
    switches: RwLock<BTreeMap<String, bool>>,
    token: RwLock<Option<String>>,
    actions: Mutex<Vec<Action>>,
    /// The launcher's data folder, once the API runs.
    root: RwLock<Option<PathBuf>>,
    /// Whether each add-on that asked is the Addon Browser's, and when that was looked up.
    listed: RwLock<BTreeMap<String, (bool, Instant)>>,
}

impl Bridge {
    fn actions(&self) -> MutexGuard<'_, Vec<Action>> {
        self.actions.lock().unwrap_or_else(|e| e.into_inner())
    }

    fn token(&self) -> Option<String> {
        self.token.read().unwrap_or_else(|e| e.into_inner()).clone()
    }

    pub(crate) fn set_switches(&self, switches: BTreeMap<String, bool>) {
        *self.switches.write().unwrap_or_else(|e| e.into_inner()) = switches;
    }

    fn set_root(&self, root: &Path) {
        *self.root.write().unwrap_or_else(|e| e.into_inner()) = Some(root.to_path_buf());
    }

    fn known_listed(&self, addon: &str) -> Option<(bool, Instant)> {
        self.listed
            .read()
            .unwrap_or_else(|e| e.into_inner())
            .get(addon)
            .copied()
    }

    fn stale(&self, addon: &str) -> bool {
        self.known_listed(addon).is_none_or(|(listed, at)| {
            at.elapsed()
                >= match listed {
                    true => LISTED_FOR,
                    false => UNLISTED_FOR,
                }
        })
    }

    /// Looks up whether `addon` is the Addon Browser's. It reads the add-on's files, so never on the UI thread.
    fn look_up(&self, addon: &str) {
        let root = self.root.read().unwrap_or_else(|e| e.into_inner()).clone();
        let Some(root) = root else { return };
        let listed = launcher_api::browser::from_browser(&root, addon);
        self.listed
            .write()
            .unwrap_or_else(|e| e.into_inner())
            .insert(addon.to_owned(), (listed, Instant::now()));
    }

    /// The add-ons with a switch whose place in the Addon Browser has to be looked up again.
    fn to_look_up(&self) -> Vec<String> {
        let switches = self.switches.read().unwrap_or_else(|e| e.into_inner());
        switches.keys().filter(|id| self.stale(id)).cloned().collect()
    }
}

impl launcher_api::Social for Bridge {
    fn snapshot(&self) -> Arc<Snapshot> {
        self.snapshot.read().unwrap_or_else(|e| e.into_inner()).clone()
    }

    fn is_from_browser(&self, addon: &str) -> bool {
        self.known_listed(addon).is_some_and(|(listed, _)| listed)
    }

    fn friends_allowed(&self, addon: &str) -> bool {
        let switches = self.switches.read().unwrap_or_else(|e| e.into_inner());
        switches.get(addon).copied().unwrap_or(FRIENDS_DEFAULT)
    }

    fn asked(&self, addon: &str) {
        if !self.is_from_browser(addon) && self.stale(addon) {
            self.look_up(addon);
        }
        if !self.is_from_browser(addon) {
            return;
        }
        let known = self
            .switches
            .read()
            .unwrap_or_else(|e| e.into_inner())
            .contains_key(addon);
        if !known {
            self.actions().push(Action::Asked(addon.to_owned()));
        }
    }

    fn send_invite(
        &self,
        to: &str,
        game: &str,
        addon: &str,
        join: &str,
        text: &str,
    ) -> Result<String, ApiError> {
        let token = self
            .token()
            .ok_or_else(|| ApiError::new(ErrorCode::SignedOut, "nobody is signed in"))?;
        Client::new(&token)
            .addon_invite(to, game, addon, join, text)
            .map_err(|e| {
                let code = match (&e, e.status()) {
                    (SocialError::Unavailable, _) => ErrorCode::Unavailable,
                    (_, 429) => ErrorCode::Busy,
                    (_, 400 | 403 | 422) => ErrorCode::Refused,
                    _ => ErrorCode::Unavailable,
                };
                let mut error = ApiError::new(code, "the invite was not sent");
                error.retry_after = (code == ErrorCode::Busy).then_some(30);
                error
            })
    }

    fn answer_invite(&self, id: &str, accept: bool) {
        self.actions().push(Action::Answer {
            id: id.to_owned(),
            accept,
        });
    }

    fn open(&self, page: ApiPage, id: Option<String>) {
        self.actions().push(Action::Open { page, id });
    }
}

fn invited(n: &Notification, now: i64) -> Option<Invited> {
    if n.kind != NotificationKind::AddonInvite || n.data["expires_at"].as_i64().is_some_and(|at| at <= now) {
        return None;
    }
    let addon = &n.data["addon"];
    Some(Invited {
        id: n.data["invite_id"].as_str()?.to_owned(),
        from: n.actor.clone()?,
        addon: addon["id"].as_str()?.to_owned(),
        join: addon["join"].as_str()?.to_owned(),
        text: addon["text"].as_str().unwrap_or_default().to_owned(),
        at: n.at,
        expires_at: n.data["expires_at"].as_i64(),
    })
}

/// The signed-in player as `user` gives them: never the token or the email.
fn launcher_user(session: &Session) -> LauncherUser {
    LauncherUser {
        id: session.id.clone(),
        name: session.name.clone(),
        avatar_url: session.avatar.clone(),
    }
}

/// What the API may see of the social data: friends, recent players and add-on invites, without anyone blocked.
/// Requests, messages and room chat are left out.
fn held(data: &Data, recent: &[RecentPlayer], now: i64) -> Snapshot {
    let blocked = |id: &str| data.blocked.iter().any(|b| b.id == id);
    Snapshot {
        friends: data
            .friends
            .iter()
            .map(|f| f.user.clone())
            .filter(|u| !blocked(&u.id))
            .collect(),
        recent: recent
            .iter()
            .filter(|r| r.friendship != Friendship::Blocked && !blocked(&r.user.id))
            .cloned()
            .collect(),
        invites: data
            .notifications
            .iter()
            .filter_map(|n| invited(n, now))
            .filter(|i| !blocked(&i.from.id))
            .collect(),
        ..Snapshot::default()
    }
}

impl Shell {
    fn addon_snapshot(&self, addon_social: bool) -> Snapshot {
        let social = &self.social;
        Snapshot {
            reach: match (&social.load, social.offline) {
                (Load::Off | Load::Banned(_), _) => Reach::SignedOut,
                (Load::Ready, false) => Reach::Ready,
                _ => Reach::Unavailable,
            },
            user: self.account.session.as_ref().map(launcher_user),
            addon_social,
            ..held(
                &social.data,
                social.recent.as_deref().unwrap_or_default(),
                now_secs(),
            )
        }
    }

    /// Whether the player turned `addon`'s Friends switch on; none until the add-on is known to use it, and none for
    /// one that isn't the Addon Browser's.
    pub(crate) fn addon_friends(&self, addon: &str) -> Option<bool> {
        launcher_api::Social::is_from_browser(&*self.social.addon_bridge, addon)
            .then(|| self.store.config().addon_friends.get(addon).copied())
            .flatten()
    }

    pub(crate) fn set_addon_friends(&mut self, addon: &str, on: bool, cx: &mut Context<Self>) {
        let mut config = self.store.config();
        config.addon_friends.insert(addon.to_owned(), on);
        self.social
            .addon_bridge
            .set_switches(config.addon_friends.clone());
        if let Err(e) = self.store.save_config(&config) {
            crate::app::app_log::action("save settings").failed(&e);
        }
        cx.notify();
    }

    fn addon_actions(&mut self, cx: &mut Context<Self>) {
        let actions = std::mem::take(&mut *self.social.addon_bridge.actions());
        for action in actions {
            match action {
                Action::Asked(addon) => {
                    if !self.store.config().addon_friends.contains_key(&addon) {
                        self.set_addon_friends(&addon, FRIENDS_DEFAULT, cx);
                    }
                }
                Action::Answer { id, accept } => {
                    let notification = self
                        .social
                        .data
                        .notifications
                        .iter()
                        .find(|n| n.data["invite_id"].as_str() == Some(id.as_str()))
                        .cloned();
                    if let Some(n) = notification {
                        match accept {
                            true => self.social.read_notification(&n.id, cx),
                            false => self.social.decline_invite(&n, cx),
                        }
                    }
                }
                Action::Open { page, id } => {
                    self.social.on_shell(cx, |_, window, _| window.activate_window());
                    match (page, id) {
                        (ApiPage::Friends, _) => self.open_page(Page::Friends, cx),
                        (ApiPage::Chat, Some(id)) => Social::open_chat(self, &id, cx),
                        (ApiPage::Profile, Some(id)) => self.social_view_profile(&id, cx),
                        (ApiPage::Profile, None) => self.open_profile(None, cx),
                        (ApiPage::Chat, None) => {}
                    }
                }
            }
        }
    }

    /// Opens and closes F1 25's link with the game.
    fn addon_link(&mut self, served: &mut bool) {
        let Some(install) = self.game.install.clone() else {
            return;
        };
        let native = link::native_dir(&install.dir);
        let ours = self.launching.launch.is_some();
        let running = !self.game.processes.is_empty();
        if !ours && !running {
            if *served {
                link::disarm(&native);
                if let Some(api) = launcher_api::current() {
                    api.game_stopped(GameId::F1_25.id());
                }
                *served = false;
            }
            return;
        }
        let addons: Vec<String> = self
            .library
            .profile
            .enabled()
            .filter(|id| *id != CORE_ID)
            .map(str::to_owned)
            .collect();
        let root = &self.store.root;
        let done = match ours {
            true => link::arm(root, &native, GameId::F1_25.id(), addons),
            false => link::relink(root, &native, GameId::F1_25.id(), addons),
        };
        match done {
            Ok(()) => *served = true,
            Err(e) => crate::app::app_log::action("open the add-on link").failed(&e),
        }
    }

    /// Keeps the add-on API up to date with what the launcher holds, once a second.
    pub(crate) fn addon_api_ticker(cx: &mut Context<Self>) -> Task<()> {
        cx.spawn(async move |this, cx| {
            let mut served = false;
            let mut asked: Option<String> = None;
            let mut addon_social = false;
            loop {
                cx.background_executor().timer(Duration::from_secs(1)).await;
                let Ok((fetch, bridge)) = this.update(cx, |shell, cx| {
                    let bridge = shell.social.addon_bridge.clone();
                    if launcher_api::current().is_none() {
                        bridge.set_switches(shell.store.config().addon_friends);
                        bridge.set_root(&shell.store.root);
                        match Api::new(&shell.store.root, bridge.clone()) {
                            Ok(api) => launcher_api::install(Arc::new(api)),
                            Err(e) => crate::app::app_log::action("start the add-on API").failed(&e),
                        }
                    }
                    let token = shell.social.token.clone().filter(|_| !shell.social.mock);
                    *bridge.token.write().unwrap_or_else(|e| e.into_inner()) = token.clone();
                    if token != asked {
                        addon_social = false;
                    }
                    let snapshot = shell.addon_snapshot(addon_social);
                    let changes = launcher_api::changes(&launcher_api::Social::snapshot(&*bridge), &snapshot);
                    *bridge.snapshot.write().unwrap_or_else(|e| e.into_inner()) = Arc::new(snapshot);
                    link::publish(&changes);
                    shell.addon_actions(cx);
                    shell.addon_link(&mut served);
                    let ready = shell.social.load == Load::Ready;
                    (token.filter(|t| ready && asked.as_ref() != Some(t)), bridge)
                }) else {
                    break;
                };
                let due = bridge.to_look_up();
                if !due.is_empty() {
                    cx.background_executor()
                        .spawn(async move { due.iter().for_each(|id| bridge.look_up(id)) })
                        .await;
                    this.update(cx, |_, cx| cx.notify()).ok();
                }
                if let Some(token) = fetch {
                    let client = Client::new(&token);
                    let me = cx.background_executor().spawn(async move { client.me() }).await;
                    if let Ok(me) = me {
                        addon_social = me.features.iter().any(|f| f == FEATURE);
                        asked = Some(token);
                    }
                }
            }
        })
    }
}

#[cfg(test)]
mod tests {
    use serde_json::json;
    use swofty_core::online::server::sign_in::Session;
    use swofty_core::social::{Notification, RecentPlayer};

    // Named one by one: a glob would bring in gpui's own `test` attribute.
    use std::time::Instant;

    use swofty_core::launcher_api::Social as _;

    use super::{Bridge, Data, held, invited, launcher_user};

    fn read<T: serde::de::DeserializeOwned>(value: serde_json::Value) -> T {
        serde_json::from_value(value).unwrap()
    }

    #[test]
    fn requests_messages_room_chat_and_blocked_people_stay_in_the_launcher() {
        let card = |id: &str| json!({ "id": id, "name": id });
        let mut data = Data {
            friends: vec![read(card("friend")), read(card("BLOCKED-friend"))],
            blocked: vec![read(card("BLOCKED-friend")), read(card("BLOCKED-recent"))],
            incoming: vec![read(json!({ "id": "r1", "user": card("REQUEST-in") }))],
            outgoing: vec![read(json!({ "id": "r2", "user": card("REQUEST-out") }))],
            ..Data::default()
        };
        data.conversation("friend").add(read(
            json!({ "id": "m1", "from": "friend", "body": "MESSAGE-direct" }),
        ));
        data.room_chat.insert(
            "ROOM-code".into(),
            vec![read(json!({ "id": "c1", "body": "MESSAGE-room" }))],
        );
        data.notifications = vec![read(json!({
            "id": "n1", "kind": "addon_invite", "actor": card("BLOCKED-friend"),
            "data": { "invite_id": "i1", "addon": { "id": "you.mine", "join": "BLOCKED-join" } }
        }))];
        let recent: Vec<RecentPlayer> = vec![read(card("BLOCKED-recent")), read(card("recent"))];
        let seen = format!("{:?}", held(&data, &recent, 0));
        for private in ["BLOCKED", "REQUEST", "MESSAGE", "ROOM"] {
            assert!(!seen.contains(private), "{private}");
        }
        assert!(seen.contains("friend") && seen.contains("recent"));
    }

    #[test]
    fn the_session_token_and_email_stay_in_the_launcher() {
        let session: Session = read(json!({
            "token": "SECRET-token", "name": "Me", "allowed": true, "email": "SECRET@example.org"
        }));
        assert!(!format!("{:?}", launcher_user(&session)).contains("SECRET"));
    }

    #[test]
    fn an_addon_that_is_not_the_browsers_gets_no_switch_and_is_looked_up_again() {
        let bridge = Bridge::default();
        bridge.asked("you.mine");
        assert!(!bridge.is_from_browser("you.mine"), "nothing is known yet");
        assert!(bridge.actions().is_empty());
        bridge.set_switches([("you.mine".to_owned(), true)].into());
        assert_eq!(bridge.to_look_up(), ["you.mine"]);
        let found = |listed| {
            let mut all = bridge.listed.write().unwrap();
            all.insert("you.mine".into(), (listed, Instant::now()));
        };
        found(false);
        assert!(!bridge.is_from_browser("you.mine") && bridge.to_look_up().is_empty());
        found(true);
        assert!(bridge.is_from_browser("you.mine") && bridge.friends_allowed("you.mine"));
    }

    #[test]
    fn an_expired_invite_is_never_taken_up() {
        let n: Notification = read(json!({
            "id": "n1", "kind": "addon_invite", "actor": { "id": "friend" },
            "data": { "invite_id": "i1", "expires_at": 10, "addon": { "id": "you.mine", "join": "j" } }
        }));
        assert!(invited(&n, 9).is_some());
        assert!(invited(&n, 10).is_none());
    }
}
