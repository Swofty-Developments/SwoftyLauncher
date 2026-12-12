//! Room chat: the column on the right of a room's page (a drawer when the window is narrow), its grouped
//! messages and its composer.

use std::time::Duration;

use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::input::{InputEvent, Textarea, TextareaState};
use gpui_kit::component::{Disableable, Icon, Selectable, Sizable, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::online::multiplayer::types::MemberState;
use swofty_core::social::{Badge, RoomMessage, RoomUser, UserCard, mock};
use swofty_i18n::{tr, trf};

use super::profile::accent_colour;
use super::report::ReportTarget;
use crate::shell::Shell;
use crate::ui::scale::px;
use crate::ui::theme::Palette;

/// The chat column's width.
pub(crate) const WIDTH: f32 = 340.;
/// The narrowest room content that keeps the chat as a column; narrower, it is a drawer.
pub(crate) const COLUMN_MIN: f32 = 1180.;
const BODY_MAX: usize = 300;
/// From this many characters the composer shows how many are used.
const COUNT_FROM: usize = 250;
const KEPT: usize = 200;
const POLL: Duration = Duration::from_secs(4);
/// Lines from one person this close together share a name and face.
const GROUP_MS: i64 = 5 * 60 * 1000;
const FACE: f32 = 24.;
const GUTTER: f32 = 34.;

/// Why the composer is off.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum Blocked {
    Muted,
    NotMember,
    SignedOut,
}

impl Blocked {
    fn text(self) -> &'static str {
        match self {
            Self::Muted => tr("You're muted, so you can't chat for now."),
            Self::NotMember => tr("Only players in this room can chat."),
            Self::SignedOut => tr("Log in to chat with the room."),
        }
    }
}

/// What a failed send says about the composer: muted, or not in the room.
pub(crate) fn blocked_by(status: u16, message: &str) -> Option<Blocked> {
    let message = message.to_lowercase();
    match status {
        403 if message.contains("mute") => Some(Blocked::Muted),
        403 if message.contains("not_in_room") || message.contains("not in") => Some(Blocked::NotMember),
        _ => None,
    }
}

/// Where a line sits in the chat: inside a group, at its end, the player's own, from the host.
#[derive(Clone, Copy, Debug, Default)]
struct Place {
    follows: bool,
    ends: bool,
    mine: bool,
    hosting: bool,
}

/// The chat's composer, its column or drawer, and the lines of each room the player is in.
#[derive(Default)]
pub(crate) struct RoomChatView {
    draft: Option<Entity<TextareaState>>,
    /// The drawer is open, while the room is too narrow for the column.
    pub(crate) drawer: bool,
    /// The column is folded away, while the room is wide enough for it.
    pub(crate) collapsed: bool,
    /// The room and the newest line the New messages and unread counts have taken in.
    tail: Option<(String, String)>,
    /// The room being polled, and the timer that polls it.
    poll: Option<(String, Task<()>)>,
    sending: bool,
    error: Option<String>,
    /// Why the server refused the text in the composer, until the text changes.
    screened: Option<String>,
    blocked: Option<Blocked>,
    /// Lines that came in while the list was scrolled up.
    unseen: usize,
    /// Lines that came in while the chat was folded away.
    unread: usize,
    scroll: ScrollHandle,
    /// How many of a debug build's made-up later lines have come in.
    fed: usize,
    _subs: Vec<Subscription>,
}

/// Whether the room's content is wide enough to show the chat as a column.
pub(crate) fn fits_column(content_width: f32) -> bool {
    content_width >= COLUMN_MIN
}

/// Adds `new` lines to `lines`: no repeats, in time order, the newest [`KEPT`].
pub(crate) fn merge(lines: &mut Vec<RoomMessage>, new: Vec<RoomMessage>) {
    for m in new {
        if !lines.iter().any(|l| l.id == m.id) {
            lines.push(m);
        }
    }
    lines.sort_by(|a, b| a.at.cmp(&b.at).then_with(|| a.id.cmp(&b.id)));
    let over = lines.len().saturating_sub(KEPT);
    lines.drain(..over);
}

/// How many lines after the line `after` other people wrote; all of them when `after` is gone.
pub(crate) fn theirs_after(lines: &[RoomMessage], after: &str, me: &str) -> usize {
    let from = lines.iter().position(|l| l.id == after).map_or(0, |i| i + 1);
    lines[from..]
        .iter()
        .filter(|m| m.system.is_none() && m.from.as_ref().is_none_or(|f| f.id != me))
        .count()
}

/// Whether `m` continues the group `before` started: same person, both said, close in time.
pub(crate) fn continues(before: &RoomMessage, m: &RoomMessage) -> bool {
    before.system.is_none()
        && m.system.is_none()
        && before.from.as_ref().map(|f| &f.id) == m.from.as_ref().map(|f| &f.id)
        && m.at - before.at < GROUP_MS
}

/// The sentence a system line shows: the server's, else one made from who it is about.
pub(crate) fn system_text(m: &RoomMessage) -> String {
    if !m.body.trim().is_empty() {
        return m.body.clone();
    }
    let name = m.from.as_ref().map_or("", |f| f.name.as_str());
    match m.system.as_deref() {
        Some("joined") => trf!("{name} joined", name = name),
        Some("left") => trf!("{name} left", name = name),
        Some("host") => trf!("{name} is the host now", name = name),
        Some("kicked") => trf!("{name} was removed", name = name),
        _ => String::new(),
    }
}

fn at_bottom(scroll: &ScrollHandle) -> bool {
    let max = scroll.max_offset().y;
    max <= px(1.) || scroll.offset().y <= -max + px(24.)
}

fn mock_muted() -> bool {
    super::mock() && std::env::var("SWOFTY_SOCIAL_MOCK").as_deref() == Ok("muted")
}

/// A debug build's room where nobody has said anything yet.
fn mock_quiet() -> bool {
    super::mock() && std::env::var("SWOFTY_SOCIAL_MOCK").as_deref() == Ok("quiet")
}

impl Shell {
    /// Makes the chat's composer and keeps the room's lines polled while the player is in a room; the room pages
    /// call it.
    pub(crate) fn room_chat_prepare(&mut self, window: &mut Window, cx: &mut Context<Self>) {
        let Some(code) = self.chat_room_code() else {
            self.social.room_chat.poll = None;
            return;
        };
        if self.social.room_chat.draft.is_none() {
            let draft = cx.new(|cx| {
                TextareaState::new(window, cx)
                    .placeholder(tr("Message the room"))
                    .auto_grow(1, 4)
                    .submit_on_enter(true)
            });
            let sub = cx.subscribe_in(
                &draft,
                window,
                |this: &mut Shell, _, e: &InputEvent, window, cx| match e {
                    InputEvent::Change => {
                        this.social.room_chat.screened = None;
                        cx.notify();
                    }
                    InputEvent::PressEnter { shift: false, .. } => this.room_chat_send(window, cx),
                    _ => {}
                },
            );
            self.social.room_chat.draft = Some(draft);
            self.social.room_chat._subs = vec![sub];
        }
        self.room_chat_take_in(&code);
        let visible = self.room_chat_visible();
        let chat = &mut self.social.room_chat;
        if at_bottom(&chat.scroll) {
            chat.unseen = 0;
        }
        if visible {
            chat.unread = 0;
        }
        if chat.poll.as_ref().is_none_or(|(room, _)| *room != code) {
            if chat.blocked != Some(Blocked::Muted) {
                chat.blocked = None;
            }
            self.room_chat_fetch(code.clone(), cx);
            let room = code.clone();
            let task = cx.spawn(async move |this, cx| {
                loop {
                    cx.background_executor().timer(POLL).await;
                    let polled = this.update(cx, |s, cx| {
                        if s.chat_room_code().as_deref() == Some(room.as_str()) {
                            s.room_chat_fetch(room.clone(), cx);
                        }
                    });
                    if polled.is_err() {
                        break;
                    }
                }
            });
            self.social.room_chat.poll = Some((code, task));
        }
    }

    fn chat_room_code(&self) -> Option<String> {
        self.rooms.room_code()
    }

    fn my_room_id(&self) -> String {
        self.social
            .data
            .me_id()
            .map(str::to_owned)
            .or_else(|| self.account.session.as_ref().and_then(|s| s.id.clone()))
            .or_else(|| super::mock().then(|| mock::ME.to_owned()))
            .unwrap_or_default()
    }

    /// Counts the lines that came in since the last look, from a fetch or from the events poll: follows the
    /// newest while the list is at the bottom, else counts them for the New messages pill, and counts them for
    /// the Chat button while the chat is folded away.
    fn room_chat_take_in(&mut self, code: &str) {
        let me = self.my_room_id();
        let visible = self.room_chat_visible();
        let lines = self
            .social
            .data
            .room_chat
            .get(code)
            .map(Vec::as_slice)
            .unwrap_or_default();
        let newest = lines.last().map(|m| m.id.clone());
        let chat = &mut self.social.room_chat;
        match (&chat.tail, &newest) {
            (Some((room, seen)), Some(last)) if room == code && seen != last => {
                let theirs = theirs_after(lines, seen, &me);
                if at_bottom(&chat.scroll) {
                    chat.scroll.scroll_to_bottom();
                } else {
                    chat.unseen += theirs;
                }
                if !visible {
                    chat.unread += theirs;
                }
            }
            (Some((room, _)), _) if room == code => {}
            _ => chat.scroll.scroll_to_bottom(),
        }
        chat.tail = newest.map(|last| (code.to_owned(), last));
    }

    /// Whether the chat is on screen: the column while the room is wide, else the drawer.
    pub(crate) fn room_chat_visible(&self) -> bool {
        let chat = &self.social.room_chat;
        if fits_column(self.layout.content_width) {
            !chat.collapsed
        } else {
            chat.drawer
        }
    }

    fn room_chat_blocked(&self) -> Option<Blocked> {
        if mock_muted() {
            return Some(Blocked::Muted);
        }
        if self.account.session.is_none() && !super::mock() {
            return Some(Blocked::SignedOut);
        }
        self.social.room_chat.blocked
    }

    fn room_chat_fetch(&mut self, code: String, cx: &mut Context<Self>) {
        if mock_quiet() {
            return;
        }
        if super::mock() {
            let now = swofty_core::catalog::now_secs();
            let first = self.social.data.room_chat.get(&code).is_none_or(Vec::is_empty);
            let new = if first {
                let mut lines = mock::room_chat(&code, now).messages;
                lines.extend(mock_extra(&code, now));
                lines
            } else {
                let fed = self.social.room_chat.fed;
                self.social.room_chat.fed += 1;
                mock_feed(&code, fed, now).into_iter().collect()
            };
            if !new.is_empty() {
                self.room_chat_arrive(code, new, cx);
            }
            return;
        }
        let Some(client) = super::client(self) else {
            return;
        };
        let after = self
            .social
            .data
            .room_chat
            .get(&code)
            .and_then(|l| l.last())
            .map(|m| m.id.clone());
        cx.spawn(async move |this, cx| {
            let room = code.clone();
            let got = cx
                .background_executor()
                .spawn(async move { client.room_chat(&room, after.as_deref()) })
                .await;
            this.update(cx, |s, cx| match got {
                Ok(chat) if !chat.messages.is_empty() => {
                    let urls = chat
                        .messages
                        .iter()
                        .filter_map(|m| m.from.as_ref().and_then(|f| f.avatar.clone()))
                        .collect();
                    s.room_chat_arrive(code, chat.messages, cx);
                    crate::features::multiplayer::Multiplayer::load_faces(s, urls, cx);
                }
                Err(e) => {
                    if let Some(blocked) = blocked_by(e.status(), &e.to_string()) {
                        s.social.room_chat.blocked = Some(blocked);
                        cx.notify();
                    }
                }
                Ok(_) => {}
            })
            .ok();
        })
        .detach();
    }

    /// Keeps lines from the server with the room's chat; the next render counts them in.
    fn room_chat_arrive(&mut self, code: String, new: Vec<RoomMessage>, cx: &mut Context<Self>) {
        merge(self.social.data.room_chat.entry(code).or_default(), new);
        cx.notify();
    }

    fn room_chat_send(&mut self, window: &mut Window, cx: &mut Context<Self>) {
        let (Some(code), Some(draft)) = (self.chat_room_code(), self.social.room_chat.draft.clone()) else {
            return;
        };
        if self.room_chat_blocked().is_some() || self.social.room_chat.sending {
            return;
        }
        let body = draft.read(cx).value().trim().to_owned();
        if body.is_empty() || body.chars().count() > BODY_MAX {
            return;
        }
        let chat = &mut self.social.room_chat;
        chat.error = None;
        chat.screened = None;
        let nonce = format!("n{}", rand_seed());
        if super::mock() {
            if body.contains("BLOCKME") {
                self.social.room_chat.screened = Some(
                    tr("This breaks the community rules (slurs or threats), so it wasn't sent.").to_owned(),
                );
                cx.notify();
                return;
            }
            draft.update(cx, |d, cx| d.set_value("", window, cx));
            let chat = &mut self.social.room_chat;
            chat.unseen = 0;
            chat.scroll.scroll_to_bottom();
            let me = self.my_room_id();
            let lines = self.social.data.room_chat.entry(code).or_default();
            let at = lines
                .last()
                .map_or(0, |l| l.at + 1)
                .max(swofty_core::catalog::now_secs() * 1000);
            let line = RoomMessage {
                id: format!("c_local_{at}"),
                from: mock::card(&me).map(|c| RoomUser {
                    id: c.id,
                    name: c.name,
                    handle: c.handle,
                    avatar: c.avatar,
                }),
                body,
                at,
                system: None,
            };
            merge(lines, vec![line]);
            cx.notify();
            return;
        }
        let Some(client) = super::client(self) else {
            return;
        };
        self.social.room_chat.sending = true;
        cx.notify();
        cx.spawn_in(window, async move |this, cx| {
            let room = code.clone();
            let sent = cx
                .background_executor()
                .spawn(async move { client.send_room_chat(&room, &body, &nonce) })
                .await;
            this.update_in(cx, |s, window, cx| {
                s.social.room_chat.sending = false;
                match sent {
                    Ok(line) => {
                        merge(s.social.data.room_chat.entry(code).or_default(), vec![line]);
                        draft.update(cx, |d, cx| d.set_value("", window, cx));
                        let chat = &mut s.social.room_chat;
                        chat.screened = None;
                        chat.unseen = 0;
                        chat.scroll.scroll_to_bottom();
                    }
                    Err(e) if e.status() == 422 => s.social.room_chat.screened = Some(e.to_string()),
                    Err(e) => match blocked_by(e.status(), &e.to_string()) {
                        Some(blocked) => s.social.room_chat.blocked = Some(blocked),
                        None => s.social.room_chat.error = Some(e.to_string()),
                    },
                }
                cx.notify();
            })
            .ok();
        })
        .detach();
    }

    /// The room header's Chat button, while the chat is a drawer or folded away, with how many lines came in
    /// meanwhile.
    pub(crate) fn room_chat_toggle(&self, cx: &mut Context<Self>) -> Option<AnyElement> {
        let wide = fits_column(self.layout.content_width);
        let chat = &self.social.room_chat;
        if wide && !chat.collapsed {
            return None;
        }
        let p = crate::ui::theme::palette(cx);
        let unread = chat.unread;
        let button = Button::new("room-chat-toggle")
            .outline()
            .icon(IconName::MessageSquare)
            .label(tr("Chat"))
            .selected(!wide && chat.drawer)
            .on_click(cx.listener(move |this, _, _, cx| {
                let chat = &mut this.social.room_chat;
                if wide {
                    chat.collapsed = false;
                } else {
                    chat.drawer = !chat.drawer;
                }
                chat.unread = 0;
                chat.scroll.scroll_to_bottom();
                cx.notify();
            }));
        Some(
            div()
                .relative()
                .child(button)
                .when(unread > 0, |d| {
                    d.child(
                        div()
                            .absolute()
                            .top(px(-6.))
                            .right(px(-6.))
                            .min_w(px(18.))
                            .h(px(18.))
                            .px(px(5.))
                            .flex()
                            .items_center()
                            .justify_center()
                            .rounded(px(9.))
                            .bg(p.accent)
                            .border_2()
                            .border_color(p.background)
                            .text_size(px(10.))
                            .font_weight(FontWeight::BOLD)
                            .text_color(p.on_accent)
                            .child(if unread > 99 {
                                "99+".to_owned()
                            } else {
                                unread.to_string()
                            }),
                    )
                })
                .into_any_element(),
        )
    }

    /// Someone the launcher knows more about than the chat says: a friend, or a debug build's made-up person.
    fn known_card(&self, id: &str) -> Option<UserCard> {
        let data = &self.social.data;
        data.friend(id)
            .map(|f| f.user.clone())
            .or_else(|| data.profiles.get(id).map(|p| p.user.clone()))
            .or_else(|| {
                data.me
                    .as_ref()
                    .filter(|p| p.user.id == id)
                    .map(|p| p.user.clone())
            })
            .or_else(|| super::mock().then(|| mock::card(id)).flatten())
    }

    /// The room chat panel: its header, its lines and the composer. `drawer` closes it instead of folding it.
    pub(crate) fn room_chat_panel(
        &self,
        members: &[MemberState],
        drawer: bool,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> Div {
        let chat = &self.social.room_chat;
        let code = self.chat_room_code().unwrap_or_default();
        let lines = self
            .social
            .data
            .room_chat
            .get(&code)
            .map(Vec::as_slice)
            .unwrap_or_default();
        let me = self.my_room_id();
        let online = members.iter().filter(|m| m.connected).count();
        let host = lines
            .iter()
            .rev()
            .find(|m| m.system.as_deref() == Some("host"))
            .and_then(|m| m.from.as_ref().map(|f| f.id.clone()))
            .or_else(|| members.iter().find(|m| m.host).map(|m| m.id.clone()));
        let head = h_flex()
            .h(px(52.))
            .flex_shrink_0()
            .pl(px(16.))
            .pr(px(10.))
            .gap(px(8.))
            .items_center()
            .border_b_1()
            .border_color(p.border_variant)
            .child(
                Icon::new(IconName::MessageSquare)
                    .size(px(16.))
                    .text_color(p.text_muted),
            )
            .child(
                div()
                    .text_size(px(14.))
                    .font_weight(FontWeight::SEMIBOLD)
                    .child(tr("Room chat")),
            )
            .child(
                h_flex()
                    .gap(px(5.))
                    .items_center()
                    .text_size(px(12.))
                    .text_color(p.text_muted)
                    .child(div().size(px(6.)).rounded_full().bg(p.success))
                    .child(trf!("{count} online", count = online)),
            )
            .child(div().flex_1())
            .child(
                Button::new("room-chat-fold")
                    .ghost()
                    .small()
                    .icon(
                        Icon::new(if drawer {
                            IconName::X
                        } else {
                            IconName::PanelRightClose
                        })
                        .size(px(16.)),
                    )
                    .tooltip(if drawer { tr("Close") } else { tr("Hide chat") })
                    .on_click(cx.listener(move |this, _, _, cx| {
                        let chat = &mut this.social.room_chat;
                        if drawer {
                            chat.drawer = false;
                        } else {
                            chat.collapsed = true;
                        }
                        cx.notify();
                    })),
            );
        let rows: Vec<AnyElement> = lines
            .iter()
            .enumerate()
            .map(|(i, m)| {
                let from = m.from.as_ref().map(|f| f.id.as_str());
                let place = Place {
                    follows: i > 0 && continues(&lines[i - 1], m),
                    ends: lines.get(i + 1).is_none_or(|next| !continues(m, next)),
                    mine: from == Some(me.as_str()),
                    hosting: from.is_some() && from == host.as_deref(),
                };
                self.chat_line(m, place, p, cx)
            })
            .collect();
        let empty = rows.is_empty();
        let list = v_flex()
            .id("room-chat-lines")
            .size_full()
            .overflow_y_scroll()
            .track_scroll(&chat.scroll)
            .on_scroll(cx.listener(|_, _, _, cx| cx.notify()))
            .px(px(8.))
            .py(px(10.))
            .when(empty, |d| d.justify_center().child(empty_chat(p)))
            .children(rows);
        let pill = (chat.unseen > 0).then(|| {
            div()
                .absolute()
                .bottom(px(12.))
                .left_0()
                .right_0()
                .flex()
                .justify_center()
                .child(
                    h_flex()
                        .id("room-chat-new")
                        .h(px(28.))
                        .px(px(12.))
                        .gap(px(6.))
                        .items_center()
                        .rounded(px(14.))
                        .bg(p.accent)
                        .shadow_md()
                        .cursor_pointer()
                        .text_size(px(12.))
                        .font_weight(FontWeight::SEMIBOLD)
                        .text_color(p.on_accent)
                        .child(tr("New messages"))
                        .child(
                            Icon::new(IconName::ArrowDown)
                                .size(px(13.))
                                .text_color(p.on_accent),
                        )
                        .on_click(cx.listener(|this, _, _, cx| {
                            let chat = &mut this.social.room_chat;
                            chat.unseen = 0;
                            chat.scroll.scroll_to_bottom();
                            cx.notify();
                        })),
                )
        });
        v_flex()
            .w(px(WIDTH))
            .h_full()
            .flex_shrink_0()
            .bg(p.chrome)
            .border_l_1()
            .border_color(p.border_variant)
            .child(head)
            .child(div().relative().flex_1().min_h_0().child(list).children(pill))
            .child(self.room_chat_composer(p, cx))
    }

    fn room_chat_composer(&self, p: Palette, cx: &mut Context<Self>) -> Div {
        let chat = &self.social.room_chat;
        let bar = v_flex()
            .flex_shrink_0()
            .px(px(12.))
            .pt(px(10.))
            .pb(px(12.))
            .gap(px(6.))
            .border_t_1()
            .border_color(p.border_variant);
        if let Some(blocked) = self.room_chat_blocked() {
            return bar.child(
                h_flex()
                    .min_h(px(38.))
                    .px(px(12.))
                    .gap(px(8.))
                    .items_center()
                    .rounded(px(8.))
                    .bg(p.surface)
                    .border_1()
                    .border_color(p.border_variant)
                    .text_size(px(12.))
                    .text_color(p.text_muted)
                    .child(
                        Icon::new(match blocked {
                            Blocked::Muted => IconName::MessageSquareOff,
                            Blocked::NotMember | Blocked::SignedOut => IconName::Lock,
                        })
                        .size(px(14.))
                        .flex_shrink_0()
                        .text_color(p.text_placeholder),
                    )
                    .child(div().flex_1().min_w_0().child(blocked.text())),
            );
        }
        let typed = chat
            .draft
            .as_ref()
            .map_or(0, |d| d.read(cx).value().trim().chars().count());
        bar.children(
            chat.error
                .clone()
                .map(|e| div().text_size(px(12.)).text_color(p.error).child(e)),
        )
        .child(
            h_flex()
                .gap(px(6.))
                .items_end()
                .children(chat.draft.as_ref().map(|d| {
                    div()
                        .flex_1()
                        .min_w_0()
                        .child(Textarea::new(d).disabled(chat.sending))
                }))
                .child(
                    Button::new("room-chat-send")
                        .primary()
                        .icon(IconName::SendHorizontal)
                        .tooltip(tr("Send"))
                        .disabled(chat.sending || typed == 0 || typed > BODY_MAX)
                        .on_click(cx.listener(|this, _, window, cx| this.room_chat_send(window, cx))),
                ),
        )
        .children(chat.screened.clone().map(|why| {
            h_flex()
                .gap(px(6.))
                .items_start()
                .text_size(px(12.))
                .line_height(px(16.))
                .text_color(p.error)
                .child(
                    Icon::new(IconName::CircleAlert)
                        .size(px(13.))
                        .mt(px(1.5))
                        .flex_shrink_0()
                        .text_color(p.error),
                )
                .child(div().flex_1().min_w_0().child(why))
        }))
        .child(
            h_flex()
                .gap(px(8.))
                .text_size(px(11.))
                .text_color(p.text_placeholder)
                .child(
                    div()
                        .flex_1()
                        .min_w_0()
                        .truncate()
                        .child(tr("Enter to send, Shift+Enter for a new line")),
                )
                .when(typed >= COUNT_FROM, |d| {
                    d.child(
                        div()
                            .flex_shrink_0()
                            .font_weight(FontWeight::SEMIBOLD)
                            .text_color(if typed > BODY_MAX { p.error } else { p.warning })
                            .child(format!("{typed}/{BODY_MAX}")),
                    )
                }),
        )
    }

    fn chat_line(&self, m: &RoomMessage, place: Place, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        if m.system.is_some() {
            return h_flex()
                .w_full()
                .py(px(8.))
                .px(px(12.))
                .gap(px(8.))
                .items_center()
                .text_size(px(11.))
                .text_color(p.text_placeholder)
                .child(div().flex_1().h(px(1.)).bg(p.border_variant))
                .child(div().flex_shrink_0().child(system_text(m)))
                .child(div().flex_1().h(px(1.)).bg(p.border_variant))
                .into_any_element();
        }
        let from = m.from.clone().unwrap_or_default();
        let known = self.known_card(&from.id);
        let accent = known.as_ref().and_then(|c| c.accent.clone());
        let staff = known.as_ref().is_some_and(|c| c.badges.contains(&Badge::Staff));
        let name_colour = match &accent {
            Some(_) => accent_colour(accent.as_deref(), p),
            None => crate::ui::face_color(&from.id, p),
        };
        let time = super::format::clock_time(m.at);
        let open = from.id.clone();
        let report = ReportTarget::room_message(&m.id, &from.name);
        let gutter = if place.follows {
            div()
                .w(px(GUTTER))
                .flex_shrink_0()
                .pt(px(2.))
                .text_size(px(10.))
                .text_color(p.text_placeholder)
                .invisible()
                .group_hover("chat-line", |s| s.visible())
                .child(time.clone())
                .into_any_element()
        } else {
            div()
                .w(px(GUTTER))
                .flex_shrink_0()
                .pt(px(2.))
                .child(
                    div()
                        .id(SharedString::from(format!("room-chat-face-{}", m.id)))
                        .size(px(FACE))
                        .cursor_pointer()
                        .child(self.person_face(
                            &from.id,
                            &from.name,
                            from.avatar.as_deref(),
                            accent.as_deref(),
                            FACE,
                            p,
                        ))
                        .on_click(cx.listener({
                            let open = open.clone();
                            move |this, _, _, cx| this.open_profile(Some(open.clone()), cx)
                        })),
                )
                .into_any_element()
        };
        let chip = |text: &'static str, icon: IconName, colour: Hsla| {
            h_flex()
                .h(px(16.))
                .px(px(5.))
                .gap(px(3.))
                .items_center()
                .flex_shrink_0()
                .rounded(px(4.))
                .bg(colour.opacity(0.14))
                .text_size(px(10.))
                .font_weight(FontWeight::SEMIBOLD)
                .text_color(colour)
                .child(Icon::new(icon).size(px(10.)).text_color(colour))
                .child(text)
        };
        let name_row = h_flex()
            .gap(px(6.))
            .items_center()
            .min_w_0()
            .child(
                div()
                    .id(SharedString::from(format!("room-chat-name-{}", m.id)))
                    .min_w_0()
                    .truncate()
                    .text_size(px(13.))
                    .font_weight(FontWeight::SEMIBOLD)
                    .text_color(name_colour)
                    .cursor_pointer()
                    .hover(|s| s.underline())
                    .child(from.name.clone())
                    .on_click(cx.listener(move |this, _, _, cx| this.open_profile(Some(open.clone()), cx))),
            )
            .when(place.hosting, |d| {
                d.child(chip(tr("Host"), IconName::Crown, p.warning))
            })
            .when(staff, |d| {
                d.child(chip(tr("Staff"), IconName::ShieldCheck, p.error))
            })
            .child(div().flex_1())
            .child(
                div()
                    .flex_shrink_0()
                    .text_size(px(11.))
                    .text_color(p.text_placeholder)
                    .child(time),
            );
        let flag = (!place.mine).then(|| {
            div()
                .absolute()
                .top(px(if place.follows { -2. } else { 26. }))
                .right(px(2.))
                .invisible()
                .group_hover("chat-line", |s| s.visible())
                .child(
                    Button::new(SharedString::from(format!("room-chat-report-{}", m.id)))
                        .ghost()
                        .xsmall()
                        .icon(IconName::Flag)
                        .tooltip(tr("Report"))
                        .on_click(cx.listener(move |this, _, window, cx| {
                            this.open_report(report.clone(), window, cx)
                        })),
                )
        });
        h_flex()
            .id(SharedString::from(format!("room-chat-{}", m.id)))
            .group("chat-line")
            .relative()
            .w_full()
            .px(px(6.))
            .pt(px(if place.follows { 1. } else { 10. }))
            .pb(px(if place.ends { 2. } else { 1. }))
            .rounded(px(6.))
            .items_start()
            .hover(move |s| s.bg(p.hover.opacity(0.5)))
            .child(gutter)
            .child(
                v_flex()
                    .flex_1()
                    .min_w_0()
                    .gap(px(2.))
                    .when(!place.follows, |d| d.child(name_row))
                    .child(div().pr(px(18.)).child(self.message_body(
                        &format!("room-chat-text-{}", m.id),
                        &m.body,
                        p.text,
                        p,
                        cx,
                    ))),
            )
            .children(flag)
            .into_any_element()
    }
}

fn empty_chat(p: Palette) -> Div {
    v_flex()
        .w_full()
        .px(px(24.))
        .gap(px(10.))
        .items_center()
        .child(
            div()
                .size(px(44.))
                .flex()
                .items_center()
                .justify_center()
                .rounded_full()
                .bg(p.accent.opacity(0.14))
                .child(
                    Icon::new(IconName::MessageSquare)
                        .size(px(20.))
                        .text_color(p.accent),
                ),
        )
        .child(
            div()
                .text_size(px(14.))
                .font_weight(FontWeight::SEMIBOLD)
                .text_color(p.text)
                .child(tr("Say hi to the room")),
        )
        .child(
            div()
                .text_size(px(12.))
                .text_center()
                .text_color(p.text_muted)
                .child(tr("Messages stay here while the room is open.")),
        )
}

/// A seed that differs between sends, for message nonces.
fn rand_seed() -> u64 {
    std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map_or(0, |d| u64::try_from(d.as_nanos()).unwrap_or(u64::MAX))
}

fn mock_line(code: &str, n: &str, who: &str, body: &str, at: i64, system: Option<&str>) -> RoomMessage {
    RoomMessage {
        id: format!("c_{code}_{n}"),
        from: mock::card(who).map(|c| RoomUser {
            id: c.id,
            name: c.name,
            handle: c.handle,
            avatar: c.avatar,
        }),
        body: body.into(),
        at: at * 1000,
        system: system.map(str::to_owned),
    }
}

/// A debug build's lines after the shared made-up chat: a long message with a link, and a removed player.
fn mock_extra(code: &str, now: i64) -> Vec<RoomMessage> {
    vec![
        mock_line(
            code,
            "x01",
            "miacodes",
            "quick question before we start: do I need the 2026 cars pack for this room, or is the base game \
             enough? the setup guide at https://launcher.swofty.net/docs/rooms says the host picks, so I wasn't sure.",
            now - 50,
            None,
        ),
        mock_line(
            code,
            "x02",
            "lap_spammer",
            "Free Coins was removed",
            now - 40,
            Some("kicked"),
        ),
    ]
}

/// The `n`th of a debug build's lines that come in later, one each poll, so the pill and the badge can be seen.
fn mock_feed(code: &str, n: usize, now: i64) -> Option<RoomMessage> {
    let lines = [
        ("jordi", "base game is fine, the launcher builds the rest"),
        ("jordi", "and yes, wet. obviously."),
        ("ashton_r", "can someone set the race to 50%? it's on 25%"),
        ("kenji", "Kenji joined"),
        ("kenji", "made it, one sec, updating"),
        ("miacodes", "thanks! ready when you are"),
    ];
    let (who, body) = lines.get(n)?;
    let system = (n == 3).then_some("joined");
    Some(mock_line(code, &format!("f{n:02}"), who, body, now, system))
}

#[cfg(test)]
mod tests {
    use super::*;
    use core::prelude::v1::test;

    fn said(id: &str, from: &str, body: &str, at: i64, system: Option<&str>) -> RoomMessage {
        RoomMessage {
            id: id.into(),
            from: Some(RoomUser {
                id: from.into(),
                name: from.into(),
                ..RoomUser::default()
            }),
            body: body.into(),
            at,
            system: system.map(str::to_owned),
        }
    }

    #[test]
    fn merge_skips_repeats_and_keeps_order() {
        let mut lines = vec![said("c_2", "a", "hi", 2, None)];
        merge(
            &mut lines,
            vec![
                said("c_2", "a", "hi", 2, None),
                said("c_1", "me", "first", 1, None),
                said("c_3", "b", "", 3, Some("joined")),
            ],
        );
        let ids: Vec<&str> = lines.iter().map(|l| l.id.as_str()).collect();
        assert_eq!(ids, ["c_1", "c_2", "c_3"]);
    }

    #[test]
    fn only_other_peoples_words_count_as_new() {
        let lines = vec![
            said("c_1", "a", "hi", 1, None),
            said("c_2", "me", "mine", 2, None),
            said("c_3", "b", "", 3, Some("joined")),
            said("c_4", "b", "hello", 4, None),
        ];
        assert_eq!(theirs_after(&lines, "c_1", "me"), 1);
        assert_eq!(theirs_after(&lines, "c_4", "me"), 0);
        assert_eq!(theirs_after(&lines, "gone", "me"), 2);
    }

    #[test]
    fn merge_keeps_the_newest_two_hundred() {
        let mut lines = Vec::new();
        let many = (0..250)
            .map(|i| said(&format!("c_{i:03}"), "u", "x", i, None))
            .collect();
        merge(&mut lines, many);
        assert_eq!(lines.len(), KEPT);
        assert_eq!(lines[0].id, "c_050");
    }

    #[test]
    fn lines_group_by_person_and_time() {
        let a = said("1", "a", "one", 0, None);
        assert!(continues(&a, &said("2", "a", "two", 60_000, None)));
        assert!(!continues(&a, &said("2", "b", "two", 60_000, None)));
        assert!(!continues(&a, &said("2", "a", "late", GROUP_MS, None)));
        assert!(!continues(&a, &said("2", "a", "", 1, Some("left"))));
    }

    #[test]
    fn system_lines_read_as_sentences() {
        let joined = said("c", "Jordi", "", 0, Some("joined"));
        assert_eq!(system_text(&joined), "Jordi joined");
        let host = said("c", "Jordi", "", 0, Some("host"));
        assert_eq!(system_text(&host), "Jordi is the host now");
        let kicked = said("c", "Jordi", "", 0, Some("kicked"));
        assert_eq!(system_text(&kicked), "Jordi was removed");
        let told = said("c", "Jordi", "Jordi left the room", 0, Some("left"));
        assert_eq!(system_text(&told), "Jordi left the room");
    }

    #[test]
    fn send_errors_say_why_the_composer_is_off() {
        assert_eq!(blocked_by(403, "muted"), Some(Blocked::Muted));
        assert_eq!(blocked_by(403, "not_in_room"), Some(Blocked::NotMember));
        assert_eq!(blocked_by(429, "slow down"), None);
    }

    #[test]
    fn the_chat_folds_into_a_drawer_when_narrow() {
        assert!(fits_column(1240.));
        assert!(!fits_column(1100.));
    }
}
