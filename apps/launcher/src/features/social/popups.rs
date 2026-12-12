//! Which social events pop up a card, and posting it: new messages, friend requests and acceptances, room
//! invites, comments and friends coming online, each behind its Settings › Notifications switch, all held back
//! while the player is busy.

use gpui_kit::*;
use swofty_core::session::SocialPopups;
use swofty_core::social::{NotificationKind, UserCard};
use swofty_i18n::{tr, trf};

use super::Social;
use super::state::Arrived;
use crate::shell::Shell;
use crate::shell::notices::{Notification, post as post_notice};

/// What a popup's button does.
#[derive(Debug, Clone, PartialEq)]
pub(crate) enum Act {
    /// Opens the conversation with this friend.
    Reply(String),
    Accept(String),
    Join(swofty_core::social::Notification),
    Comment(swofty_core::social::Notification),
    None,
}

/// A popup card: its title (who it is about), its line, and its button.
#[derive(Debug, Clone, PartialEq)]
pub(crate) struct Popup {
    pub(crate) title: String,
    pub(crate) body: String,
    pub(crate) act: Act,
}

fn name_of(user: Option<&UserCard>) -> String {
    user.map(|u| {
        if u.name.is_empty() {
            u.handle.clone()
        } else {
            u.name.clone()
        }
    })
    .unwrap_or_default()
}

/// The popup for what arrived, if any: none while `quiet` (do not disturb, or the game is running with popups
/// muted), none for a message in the conversation on screen, none for a kind switched off.
pub(crate) fn popup_for(
    arrived: &Arrived,
    prefs: &SocialPopups,
    quiet: bool,
    open: Option<&str>,
) -> Option<Popup> {
    if quiet {
        return None;
    }
    match arrived {
        Arrived::Dm { from, message } => {
            if !prefs.messages || open == Some(from.id.as_str()) {
                return None;
            }
            Some(Popup {
                title: name_of(Some(from)),
                body: if prefs.previews {
                    message.body.clone()
                } else {
                    tr("Sent you a message").to_owned()
                },
                act: Act::Reply(from.id.clone()),
            })
        }
        Arrived::FriendOnline(user) => prefs.online.then(|| Popup {
            title: name_of(Some(user)),
            body: tr("is online").to_owned(),
            act: Act::Reply(user.id.clone()),
        }),
        Arrived::Notification(n) => {
            let actor = n.actor.as_ref();
            let who = name_of(actor);
            let text = |key: &str| {
                n.data
                    .get(key)
                    .and_then(serde_json::Value::as_str)
                    .unwrap_or_default()
                    .to_owned()
            };
            let (on, body, act) = match n.kind {
                NotificationKind::FriendRequest => (
                    prefs.requests,
                    tr("Sent you a friend request").to_owned(),
                    Act::Accept(text("request_id")),
                ),
                NotificationKind::FriendAccepted => (
                    prefs.requests,
                    tr("Accepted your friend request").to_owned(),
                    actor.map_or(Act::None, |a| Act::Reply(a.id.clone())),
                ),
                NotificationKind::RoomInvite => (
                    prefs.invites,
                    tr("Invited you to their room").to_owned(),
                    Act::Join(n.clone()),
                ),
                NotificationKind::CommentOnAddon => (
                    prefs.comments,
                    trf!("Commented on {addon}", addon = text("addon_name")),
                    Act::Comment(n.clone()),
                ),
                NotificationKind::CommentReply => (
                    prefs.replies,
                    trf!("Replied to your comment on {addon}", addon = text("addon_name")),
                    Act::Comment(n.clone()),
                ),
                NotificationKind::CommentPinned => (
                    prefs.comments,
                    trf!("Pinned your comment on {addon}", addon = text("addon_name")),
                    Act::Comment(n.clone()),
                ),
                NotificationKind::System | NotificationKind::Other => return None,
            };
            on.then(|| Popup {
                title: who,
                body,
                act,
            })
        }
    }
}

/// Shows `popup` as a launcher notice with its button.
pub(crate) fn post(popup: Popup, cx: &mut Context<Shell>) {
    let shell = cx.entity().downgrade();
    let note = Notification::info(popup.body).title(popup.title);
    let note = match popup.act {
        Act::None => note,
        Act::Reply(id) => note.action(tr("Reply"), move |_, cx| {
            shell.update(cx, |s, cx| Social::open_chat(s, &id, cx)).ok();
        }),
        Act::Accept(id) => note.action(tr("Accept"), move |_, cx| {
            shell.update(cx, |s, cx| s.social.accept_request(&id, cx)).ok();
        }),
        Act::Join(n) => note.action(tr("Join"), move |window, cx| {
            shell
                .update(cx, |s, cx| Social::join_invite(s, &n, window, cx))
                .ok();
        }),
        Act::Comment(n) => note.action(tr("View"), move |_, cx| {
            shell.update(cx, |s, cx| Social::open_comment(s, &n, cx)).ok();
        }),
    };
    post_notice(note, cx);
}
