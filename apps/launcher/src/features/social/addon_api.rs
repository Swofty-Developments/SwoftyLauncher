//! The launcher's side of the add-on API (`swofty_core::launcher_api`): what it already holds about friends, the
//! player's Friends switches, and the link while F1 25 runs.

use std::collections::BTreeMap;
use std::sync::{Arc, Mutex, MutexGuard, RwLock};
use std::time::Duration;

use gpui_kit::*;
use swofty_core::addon_social::{ApiError, ErrorCode};
use swofty_core::addons::builtin::CORE_ID;
use swofty_core::game::GameId;
use swofty_core::launcher::LauncherUser;
use swofty_core::launcher_api::{
    self, Api, FRIENDS_DEFAULT, Invited, Page as ApiPage, Reach, Snapshot, link,
};
use swofty_core::social::client::{Client, SocialError};
use swofty_core::social::{Friendship, Notification, NotificationKind};
use swofty_core::time::now_secs;

use super::{Load, Social};
use crate::shell::{Page, Shell};

/// The feature a server lists when it takes add-on activity and invites.
const FEATURE: &str = "addon_social";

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
}

impl launcher_api::Social for Bridge {
    fn snapshot(&self) -> Arc<Snapshot> {
        self.snapshot.read().unwrap_or_else(|e| e.into_inner()).clone()
    }

    fn friends_allowed(&self, addon: &str) -> bool {
        let switches = self.switches.read().unwrap_or_else(|e| e.into_inner());
        switches.get(addon).copied().unwrap_or(FRIENDS_DEFAULT)
    }

    fn asked(&self, addon: &str) {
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

impl Shell {
    fn addon_snapshot(&self, addon_social: bool) -> Snapshot {
        let social = &self.social;
        let now = now_secs();
        let blocked = |id: &str| social.data.blocked.iter().any(|b| b.id == id);
        Snapshot {
            reach: match (&social.load, social.offline) {
                (Load::Off | Load::Banned(_), _) => Reach::SignedOut,
                (Load::Ready, false) => Reach::Ready,
                _ => Reach::Unavailable,
            },
            user: self.account.session.as_ref().map(|s| LauncherUser {
                id: s.id.clone(),
                name: s.name.clone(),
                avatar_url: s.avatar.clone(),
            }),
            addon_social,
            friends: social
                .data
                .friends
                .iter()
                .map(|f| f.user.clone())
                .filter(|u| !blocked(&u.id))
                .collect(),
            recent: social
                .recent
                .iter()
                .flatten()
                .filter(|r| r.friendship != Friendship::Blocked && !blocked(&r.user.id))
                .cloned()
                .collect(),
            invites: social
                .data
                .notifications
                .iter()
                .filter_map(|n| invited(n, now))
                .collect(),
        }
    }

    /// Whether the player turned `addon`'s Friends switch on; none until the add-on is known to use it.
    pub(crate) fn addon_friends(&self, addon: &str) -> Option<bool> {
        self.store.config().addon_friends.get(addon).copied()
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
                    if self.addon_friends(&addon).is_none() {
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
                let Ok(fetch) = this.update(cx, |shell, cx| {
                    let bridge = shell.social.addon_bridge.clone();
                    if launcher_api::current().is_none() {
                        bridge.set_switches(shell.store.config().addon_friends);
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
                    token.filter(|t| ready && asked.as_ref() != Some(t))
                }) else {
                    break;
                };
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
