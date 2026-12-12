//! Friends, presence and the social notifications, as the top bar and the notification panel read them.

use gpui_kit::component::v_flex;
use gpui_kit::*;
use swofty_core::social::{Notification, NotificationKind, Status, UserCard};
use swofty_i18n::tr;

use crate::shell::{Page, Shell};
use crate::ui::scale::px;

/// The signed-in player's social state.
pub(crate) struct Social {
    status: Status,
    activity: Option<String>,
    handle: Option<String>,
    friends_online: usize,
    unread: usize,
    notifications: Vec<Notification>,
}

impl Default for Social {
    fn default() -> Self {
        let mock = cfg!(debug_assertions) && std::env::var_os("SWOFTY_SOCIAL_MOCK").is_some();
        Self {
            status: Status::Online,
            activity: mock.then(|| tr("In F1 25 \u{b7} Time Trial").to_owned()),
            handle: mock.then(|| "swofty".to_owned()),
            friends_online: if mock { 3 } else { 0 },
            unread: if mock { 3 } else { 0 },
            notifications: if mock { mock_notifications() } else { Vec::new() },
        }
    }
}

impl Social {
    /// The status the player chose.
    pub(crate) fn my_status(&self) -> Status {
        self.status
    }

    /// What the player is doing, as friends see it, while there is something to say.
    pub(crate) fn my_activity_text(&self) -> Option<String> {
        self.activity.clone()
    }

    /// The player's handle, once the server said it.
    pub(crate) fn my_handle(&self) -> Option<String> {
        self.handle.clone()
    }

    pub(crate) fn set_status(&mut self, status: Status, cx: &mut Context<Shell>) {
        self.status = status;
        cx.notify();
    }

    /// How many friends are online.
    pub(crate) fn friends_online(&self) -> usize {
        self.friends_online
    }

    /// Unread messages and incoming friend requests, the count on the Friends tab.
    pub(crate) fn unread_total(&self) -> usize {
        self.unread
    }

    /// The social notifications, newest first.
    pub(crate) fn notifications(&self) -> Vec<Notification> {
        self.notifications.clone()
    }

    pub(crate) fn accept_request(&mut self, id: &str, cx: &mut Context<Shell>) {
        self.drop_request(id);
        cx.notify();
    }

    pub(crate) fn decline_request(&mut self, id: &str, cx: &mut Context<Shell>) {
        self.drop_request(id);
        cx.notify();
    }

    pub(crate) fn decline_invite(&mut self, notification: &Notification, cx: &mut Context<Shell>) {
        self.notifications.retain(|n| n.id != notification.id);
        cx.notify();
    }

    pub(crate) fn mark_all_read(&mut self, cx: &mut Context<Shell>) {
        for n in &mut self.notifications {
            n.read = true;
        }
        cx.notify();
    }

    /// Joins the room a room invite is for and opens its page.
    pub(crate) fn join_invite(
        shell: &mut Shell,
        notification: &Notification,
        _window: &mut Window,
        cx: &mut Context<Shell>,
    ) {
        let coop = notification.data["room"]["mode"].as_str() == Some("coop");
        shell.open_page(if coop { Page::Coop } else { Page::Multiplayer }, cx);
    }

    /// Opens the addon comment a notification is about.
    pub(crate) fn open_comment(shell: &mut Shell, _notification: &Notification, cx: &mut Context<Shell>) {
        shell.open_page(Page::Browser, cx);
    }

    /// Opens the conversation with the user `user_id` on the Friends page.
    pub(crate) fn open_chat(shell: &mut Shell, _user_id: &str, cx: &mut Context<Shell>) {
        shell.open_page(Page::Friends, cx);
    }

    fn drop_request(&mut self, id: &str) {
        self.notifications.retain(|n| {
            n.kind != NotificationKind::FriendRequest || n.data["request_id"].as_str() != Some(id)
        });
    }
}

/// The Friends page.
pub(crate) fn friends_page(_: &mut Shell, _: &mut Window, _: &mut Context<Shell>) -> AnyElement {
    placeholder(tr("Friends"))
}

/// The profile page.
pub(crate) fn profile_page(_: &mut Shell, _: &mut Window, _: &mut Context<Shell>) -> AnyElement {
    placeholder(tr("Profile"))
}

fn placeholder(title: &'static str) -> AnyElement {
    v_flex()
        .size_full()
        .items_center()
        .justify_center()
        .text_size(px(22.))
        .font_weight(FontWeight::SEMIBOLD)
        .child(title)
        .into_any_element()
}

fn mock_notifications() -> Vec<Notification> {
    let now = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map_or(0, |d| d.as_secs() as i64);
    let user = |id: &str, name: &str| UserCard {
        id: id.into(),
        handle: name.to_lowercase(),
        name: name.into(),
        ..UserCard::default()
    };
    let item = |id: &str, kind, ago: i64, read, actor: Option<UserCard>, data| Notification {
        id: id.into(),
        kind,
        at: now - ago,
        read,
        actor,
        data,
    };
    vec![
        item(
            "n_1",
            NotificationKind::RoomInvite,
            40,
            false,
            Some(user("2", "Jordi")),
            serde_json::json!({"invite_id": "i_1", "room": {"code": "F1-ABC123", "mode": "race", "host": "Jordi",
                "members": 6, "seats": 10}, "expires_at": now + 560}),
        ),
        item(
            "n_2",
            NotificationKind::FriendRequest,
            300,
            false,
            Some(user("3", "Ashton")),
            serde_json::json!({"request_id": "r_1"}),
        ),
        item(
            "n_3",
            NotificationKind::CommentOnAddon,
            2_400,
            false,
            Some(user("4", "Mia")),
            serde_json::json!({"addon": "swofty.f1-1990", "addon_name": "F1 1990", "comment_id": "k_1",
                "excerpt": "The Ferrari sounds unreal, thank you!"}),
        ),
        item(
            "n_4",
            NotificationKind::FriendAccepted,
            7_200,
            true,
            Some(user("5", "Leo")),
            serde_json::json!({}),
        ),
        item(
            "n_5",
            NotificationKind::CommentReply,
            20_000,
            true,
            Some(user("6", "Kenji")),
            serde_json::json!({"addon": "swofty.progressive-career", "addon_name": "Progressive Career",
                "comment_id": "k_2", "parent_id": "k_0", "excerpt": "Same here, it works after the update."}),
        ),
        item(
            "n_6",
            NotificationKind::RoomInvite,
            90_000,
            true,
            Some(user("7", "Sam")),
            serde_json::json!({"invite_id": "i_2", "room": {"code": "F1-OLD999", "mode": "coop", "host": "Sam",
                "members": 1, "seats": 2}, "expires_at": now - 89_000}),
        ),
    ]
}
