//! Room invites: the room header's Invite friends popover, sending an invite, and joining a room from one.

use std::collections::{HashMap, HashSet};
use std::time::{Duration, Instant};

use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::{Disableable, Selectable, Sizable, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use serde_json::json;
use swofty_core::social::{Friend, Friends, Friendship, Presence, Status, UserCard};
use swofty_i18n::{tr, trf};

use super::profile::presence_line;
use crate::shell::notices::Notification;
use crate::shell::{Page, Shell};
use crate::ui::label;
use crate::ui::scale::px;
use crate::ui::theme::{Palette, SCROLLBAR_GAP, ScrollArea};

/// How long an invited friend's button stays on "Invited".
const COOLDOWN: Duration = Duration::from_secs(60);
const WIDTH: f32 = 320.;

/// The invite popover and who was invited when.
#[derive(Default)]
pub(crate) struct Invites {
    /// The room the popover invites to, while it is open.
    pub(crate) open: Option<String>,
    sent: HashMap<String, Instant>,
    /// The player's friends, until the social state keeps them.
    pub(crate) friends: Vec<Friend>,
    /// The people the player asked to be friends with here.
    requested: HashSet<String>,
    loaded: bool,
    error: Option<String>,
}

impl Invites {
    /// Follows a friendship change made elsewhere.
    pub(crate) fn followed(&mut self, user: &str, after: Friendship) {
        if after != Friendship::Friends {
            self.friends.retain(|f| f.user.id != user);
        }
        match after {
            Friendship::Outgoing => self.requested.insert(user.to_owned()),
            _ => self.requested.remove(user),
        };
    }

    pub(crate) fn requested(&self, user: &str) -> bool {
        self.requested.contains(user)
    }

    pub(crate) fn is_friend(&self, user: &str) -> bool {
        self.friends.iter().any(|f| f.user.id == user)
    }

    fn invited(&self, user: &str, now: Instant) -> bool {
        self.sent
            .get(user)
            .is_some_and(|at| now.duration_since(*at) < COOLDOWN)
    }
}

/// Whether someone with `presence` can be invited now: they show as online, away or busy.
fn reachable(presence: Option<&Presence>) -> bool {
    presence.is_some_and(|p| matches!(p.status, Status::Online | Status::Away | Status::Dnd))
}

/// The friends the popover lists, online first and by name, leaving out who is in the room already.
pub(crate) fn invite_lists<'a>(
    friends: &'a [Friend],
    in_room: &[&str],
) -> (Vec<&'a Friend>, Vec<&'a Friend>) {
    let mut listed: Vec<&Friend> = friends
        .iter()
        .filter(|f| !in_room.contains(&f.user.id.as_str()))
        .collect();
    listed.sort_by_key(|f| f.user.name.to_lowercase());
    listed
        .into_iter()
        .partition(|f| reachable(f.user.presence.as_ref()))
}

impl Shell {
    /// Opens the Invite friends popover for the room with `code`, or closes it when it is open.
    pub(crate) fn open_for(&mut self, code: String, cx: &mut Context<Self>) {
        let invites = &mut self.social.invites;
        invites.open = match invites.open {
            Some(_) => None,
            None => Some(code),
        };
        self.load_friends(cx);
        cx.notify();
    }

    /// Fetches the player's friends once, for invites and the room's player list.
    pub(crate) fn load_friends(&mut self, cx: &mut Context<Self>) {
        if self.social.invites.loaded {
            return;
        }
        self.social.invites.loaded = true;
        if super::mock() {
            self.social.invites.friends = mock_friends();
            return;
        }
        let Some(api) = super::api(self) else {
            return;
        };
        cx.spawn(async move |this, cx| {
            let got = cx
                .background_executor()
                .spawn(async move { api.get_json::<Friends>("/v1/social/friends") })
                .await;
            this.update(cx, |s, cx| {
                match got {
                    Ok(friends) => {
                        let urls = friends
                            .friends
                            .iter()
                            .filter_map(|f| f.user.avatar.clone())
                            .collect();
                        s.social.invites.friends = friends.friends;
                        crate::features::multiplayer::Multiplayer::load_faces(s, urls, cx);
                    }
                    Err(e) => s.social.invites.error = Some(e.message),
                }
                cx.notify();
            })
            .ok();
        })
        .detach();
    }

    /// Invites the friend `user` to the room with `code`.
    pub(crate) fn invite(&mut self, user: String, code: String, cx: &mut Context<Self>) {
        let now = Instant::now();
        if self.social.invites.invited(&user, now) {
            return;
        }
        self.social.invites.sent.insert(user.clone(), now);
        self.forget_invite_later(user.clone(), cx);
        cx.notify();
        if super::mock() {
            return;
        }
        let Some(api) = super::api(self) else {
            return;
        };
        cx.spawn(async move |this, cx| {
            let body = json!({ "to": user, "room_code": code });
            let done = cx
                .background_executor()
                .spawn(async move { api.post_value("/v1/social/invites", &body) })
                .await;
            this.update(cx, |s, cx| {
                if let Err(e) = done {
                    if e.status != 429 {
                        s.social.invites.sent.remove(&user);
                    }
                    s.account.toasts.push(Notification::warning(e.message));
                    cx.notify();
                }
            })
            .ok();
        })
        .detach();
    }

    fn forget_invite_later(&mut self, user: String, cx: &mut Context<Self>) {
        cx.spawn(async move |this, cx| {
            cx.background_executor().timer(COOLDOWN).await;
            this.update(cx, |s, cx| {
                if !s.social.invites.invited(&user, Instant::now()) {
                    s.social.invites.sent.remove(&user);
                    cx.notify();
                }
            })
            .ok();
        })
        .detach();
    }

    /// Joins the room an invite names, through the same flow as typing its code, and opens its page.
    pub(crate) fn join_from_invite(
        &mut self,
        code: String,
        coop: bool,
        window: &mut Window,
        cx: &mut Context<Self>,
    ) {
        self.open_page(if coop { Page::Coop } else { Page::Multiplayer }, cx);
        self.room_join_by_code(code, window, cx);
    }

    /// The room header's Invite friends button, with its popover under it while it is open.
    pub(crate) fn invite_button(
        &self,
        code: String,
        in_room: &[&str],
        p: Palette,
        cx: &mut Context<Self>,
    ) -> AnyElement {
        let open = self.social.invites.open.is_some();
        let toggle = code.clone();
        let button = Button::new("room-invite")
            .outline()
            .icon(IconName::UserPlus)
            .label(tr("Invite friends"))
            .selected(open)
            .on_click(cx.listener(move |this, _, _, cx| this.open_for(toggle.clone(), cx)));
        div()
            .relative()
            .child(button)
            .when(open, |d| {
                d.child(
                    div().absolute().top_full().right_0().child(
                        deferred(
                            anchored()
                                .anchor(Anchor::TopRight)
                                .snap_to_window_with_margin(px(8.))
                                .child(self.invite_panel(&code, in_room, p, cx)),
                        )
                        .with_priority(1),
                    ),
                )
            })
            .into_any_element()
    }

    fn invite_panel(
        &self,
        code: &str,
        in_room: &[&str],
        p: Palette,
        cx: &mut Context<Self>,
    ) -> Stateful<Div> {
        let invites = &self.social.invites;
        let (online, offline) = invite_lists(&invites.friends, in_room);
        let now = Instant::now();
        let row = |f: &Friend, reachable: bool, cx: &mut Context<Self>| {
            let id = f.user.id.clone();
            let invited = invites.invited(&id, now);
            let (user, code) = (id.clone(), code.to_owned());
            h_flex()
                .pl(px(12.))
                .pr(px(SCROLLBAR_GAP + 4.))
                .py(px(8.))
                .gap(px(10.))
                .items_center()
                .when(!reachable, |d| d.opacity(0.5))
                .child(self.card_face(&f.user, 30., p.elevated, p))
                .child(
                    v_flex()
                        .flex_1()
                        .min_w_0()
                        .child(
                            div()
                                .text_size(px(13.))
                                .font_weight(FontWeight::MEDIUM)
                                .truncate()
                                .child(f.user.name.clone()),
                        )
                        .child(
                            div()
                                .text_size(px(12.))
                                .text_color(p.text_muted)
                                .truncate()
                                .child(
                                    f.user
                                        .presence
                                        .as_ref()
                                        .map_or_else(|| tr("Offline").to_owned(), presence_line),
                                ),
                        ),
                )
                .child(
                    Button::new(SharedString::from(format!("invite-{id}")))
                        .when_else(invited, |b| b.ghost().icon(IconName::Check), |b| b.primary())
                        .xsmall()
                        .label(if invited { tr("Invited") } else { tr("Invite") })
                        .disabled(invited || !reachable)
                        .on_click(
                            cx.listener(move |this, _, _, cx| this.invite(user.clone(), code.clone(), cx)),
                        ),
                )
                .into_any_element()
        };
        let online_rows: Vec<AnyElement> = online.iter().map(|f| row(f, true, cx)).collect();
        let offline_rows: Vec<AnyElement> = offline.iter().map(|f| row(f, false, cx)).collect();
        let head = |text: String| div().px(px(12.)).pt(px(10.)).pb(px(4.)).child(label(text, p));
        let empty = online_rows.is_empty() && offline_rows.is_empty();
        v_flex()
            .id("invite-panel")
            .mt(px(6.))
            .w(px(WIDTH))
            .max_h(px(420.))
            .rounded(px(8.))
            .border_1()
            .border_color(p.border)
            .bg(p.elevated)
            .shadow_lg()
            .occlude()
            .on_mouse_down_out(cx.listener(|this, _, _, cx| {
                this.social.invites.open = None;
                cx.notify();
            }))
            .child(
                h_flex()
                    .px(px(12.))
                    .py(px(10.))
                    .border_b_1()
                    .border_color(p.border_variant)
                    .child(div().flex_1().text_size(px(14.)).font_weight(FontWeight::SEMIBOLD).child(tr("Invite friends")))
                    .child(div().text_size(px(12.)).text_color(p.text_muted).child(code.to_owned())),
            )
            .child(
                v_flex()
                    .flex_1()
                    .min_h_0()
                    .scroll_y("invite-panel-scroll")
                    .pb(px(6.))
                    .when(empty, |d| {
                        d.child(
                            div()
                                .px(px(12.))
                                .py(px(18.))
                                .text_size(px(13.))
                                .text_color(p.text_muted)
                                .child(invites.error.clone().unwrap_or_else(|| {
                                    tr("No friends to invite yet. Add friends from their profile or the Friends page.")
                                        .to_owned()
                                })),
                        )
                    })
                    .when(!online_rows.is_empty(), |d| {
                        d.child(head(trf!("ONLINE · {count}", count = online_rows.len())))
                            .children(online_rows)
                    })
                    .when(!offline_rows.is_empty(), |d| {
                        d.child(head(trf!("OFFLINE · {count}", count = offline_rows.len())))
                            .children(offline_rows)
                    }),
            )
    }
}

fn friend(id: &str, handle: &str, name: &str, accent: &str, presence: Option<Presence>) -> Friend {
    Friend {
        user: UserCard {
            id: id.into(),
            handle: handle.into(),
            name: name.into(),
            accent: Some(accent.into()),
            presence,
            ..UserCard::default()
        },
        since: 1_741_000_000,
        ..Friend::default()
    }
}

fn seen(status: Status, text: &str) -> Option<Presence> {
    Some(Presence {
        status,
        activity: (!text.is_empty()).then(|| swofty_core::social::Activity {
            text: text.into(),
            ..Default::default()
        }),
        since: 1_765_500_000,
    })
}

/// The friends a debug build shows with `SWOFTY_SOCIAL_MOCK`.
pub(crate) fn mock_friends() -> Vec<Friend> {
    vec![
        friend(
            "u_jordi",
            "jordi",
            "Jordi",
            "#4fd1b4",
            seen(Status::Online, "In a race room · 6/10"),
        ),
        friend(
            "u_kenji",
            "kenji",
            "Kenji",
            "#7ba6ff",
            seen(Status::Online, "In F1 25 · Time Trial"),
        ),
        friend("u_lena", "lena", "Lena", "#ff8a3d", seen(Status::Away, "")),
        friend("u_priya", "priya", "Priya", "#e64980", seen(Status::Dnd, "")),
        friend("u_tom", "tom", "Tom", "#6bcf86", seen(Status::Offline, "")),
        friend("u_oscar", "oscar", "Oscar", "#f4b942", seen(Status::Offline, "")),
    ]
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn lists_put_reachable_friends_first_and_skip_the_room() {
        let friends = mock_friends();
        let (online, offline) = invite_lists(&friends, &["u_jordi"]);
        let names = |v: &[&Friend]| v.iter().map(|f| f.user.name.clone()).collect::<Vec<_>>();
        assert_eq!(names(&online), ["Kenji", "Lena", "Priya"]);
        assert_eq!(names(&offline), ["Oscar", "Tom"]);
    }

    #[test]
    fn an_invite_holds_for_a_minute() {
        let mut invites = Invites::default();
        let at = Instant::now();
        invites.sent.insert("u".into(), at);
        assert!(invites.invited("u", at + Duration::from_secs(59)));
        assert!(!invites.invited("u", at + Duration::from_secs(61)));
        assert!(!invites.invited("v", at));
    }

    #[test]
    fn a_friend_who_is_removed_leaves_the_list() {
        let mut invites = Invites {
            friends: mock_friends(),
            ..Invites::default()
        };
        invites.followed("u_tom", Friendship::None);
        assert!(!invites.is_friend("u_tom"));
        assert!(invites.is_friend("u_jordi"));
        invites.followed("u_new", Friendship::Outgoing);
        assert!(invites.requested("u_new"));
    }
}
