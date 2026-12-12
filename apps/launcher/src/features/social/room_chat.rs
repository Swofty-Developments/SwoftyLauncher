//! Room chat: the column on the right of a room's page (a drawer when the window is narrow), its lines and its
//! composer.

use std::collections::HashMap;
use std::time::{Duration, Instant};

use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::input::{Input, InputEvent, InputState};
use gpui_kit::component::{Disableable, Icon, Selectable, Sizable, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use serde_json::json;
use swofty_core::social::{RoomChat, RoomMessage, RoomUser};
use swofty_i18n::{tr, trf};

use super::report::ReportTarget;
use crate::shell::Shell;
use crate::ui::scale::px;
use crate::ui::theme::Palette;

/// The chat column's width.
pub(crate) const WIDTH: f32 = 320.;
/// The narrowest room content that keeps the chat as a column; narrower, it is a drawer.
pub(crate) const COLUMN_MIN: f32 = 1180.;
const BODY_MAX: usize = 300;
const KEPT: usize = 200;
const POLL: Duration = Duration::from_secs(4);

/// The chat's composer, its drawer, and the lines of each room the player is in.
#[derive(Default)]
pub(crate) struct RoomChatView {
    draft: Option<Entity<InputState>>,
    /// The drawer is open, while the room is too narrow for the column.
    pub(crate) drawer: bool,
    /// Lines by room code, oldest first, until the social state keeps them.
    pub(crate) lines: HashMap<String, Vec<RoomMessage>>,
    fetched: Option<(String, Instant)>,
    sending: bool,
    error: Option<String>,
    scroll: ScrollHandle,
    _subs: Vec<Subscription>,
}

/// Whether the room's content is wide enough to show the chat as a column.
pub(crate) fn fits_column(content_width: f32) -> bool {
    content_width >= COLUMN_MIN
}

/// Adds `new` lines to `lines`: no repeats, in id order, the newest [`KEPT`].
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

impl Shell {
    /// Makes the chat's composer and fetches the room's lines when they are stale; the room pages call it.
    pub(crate) fn room_chat_prepare(&mut self, window: &mut Window, cx: &mut Context<Self>) {
        let Some(code) = self.chat_room_code() else {
            return;
        };
        self.load_friends(cx);
        if self.social.room_chat.draft.is_none() {
            let draft = cx.new(|cx| InputState::new(window, cx).placeholder(tr("Message the room")));
            let sub = cx.subscribe_in(
                &draft,
                window,
                |this: &mut Shell, _, e: &InputEvent, window, cx| match e {
                    InputEvent::Change => cx.notify(),
                    InputEvent::PressEnter { .. } => this.room_chat_send(window, cx),
                    _ => {}
                },
            );
            self.social.room_chat.draft = Some(draft);
            self.social.room_chat._subs = vec![sub];
        }
        let stale = self
            .social
            .room_chat
            .fetched
            .as_ref()
            .is_none_or(|(room, at)| *room != code || at.elapsed() >= POLL);
        if stale {
            self.room_chat_fetch(code, cx);
        }
    }

    fn chat_room_code(&self) -> Option<String> {
        self.rooms.room_code()
    }

    fn my_room_id(&self) -> String {
        self.account
            .session
            .as_ref()
            .and_then(|s| s.id.clone())
            .unwrap_or_else(|| MOCK_ME.to_owned())
    }

    fn room_chat_fetch(&mut self, code: String, cx: &mut Context<Self>) {
        self.social.room_chat.fetched = Some((code.clone(), Instant::now()));
        if super::mock() {
            let lines = self.social.room_chat.lines.entry(code).or_default();
            if lines.is_empty() {
                merge(lines, mock_lines());
                self.social.room_chat.scroll.scroll_to_bottom();
            }
            return;
        }
        let Some(api) = super::api(self) else {
            return;
        };
        let after = self
            .social
            .room_chat
            .lines
            .get(&code)
            .and_then(|l| l.last())
            .map(|m| format!("?after={}", m.id))
            .unwrap_or_default();
        cx.spawn(async move |this, cx| {
            let path = format!("/v1/mp/lobbies/{code}/chat{after}");
            let got = cx
                .background_executor()
                .spawn(async move { api.get_json::<RoomChat>(&path) })
                .await;
            this.update(cx, |s, cx| {
                if let Ok(chat) = got
                    && !chat.messages.is_empty()
                {
                    let urls = chat
                        .messages
                        .iter()
                        .filter_map(|m| m.from.as_ref().and_then(|f| f.avatar.clone()))
                        .collect();
                    merge(s.social.room_chat.lines.entry(code).or_default(), chat.messages);
                    s.social.room_chat.scroll.scroll_to_bottom();
                    crate::features::multiplayer::Multiplayer::load_faces(s, urls, cx);
                    cx.notify();
                }
            })
            .ok();
        })
        .detach();
    }

    fn room_chat_send(&mut self, window: &mut Window, cx: &mut Context<Self>) {
        let (Some(code), Some(draft)) = (self.chat_room_code(), self.social.room_chat.draft.clone()) else {
            return;
        };
        let body = draft.read(cx).value().trim().to_owned();
        if body.is_empty() || body.chars().count() > BODY_MAX || self.social.room_chat.sending {
            return;
        }
        draft.update(cx, |d, cx| d.set_value("", window, cx));
        self.social.room_chat.error = None;
        let nonce = format!("n{}", rand_seed());
        if super::mock() {
            let me = self.my_room_id();
            let name = self.account.display_name().unwrap_or_else(|| "Swofty".into());
            let lines = self.social.room_chat.lines.entry(code).or_default();
            let at = lines.last().map_or(0, |l| l.at + 1);
            let line = RoomMessage {
                id: format!("c_local_{at}"),
                from: Some(RoomUser {
                    id: me,
                    name,
                    ..RoomUser::default()
                }),
                body,
                at,
                system: None,
            };
            merge(lines, vec![line]);
            self.social.room_chat.scroll.scroll_to_bottom();
            cx.notify();
            return;
        }
        let Some(api) = super::api(self) else {
            return;
        };
        self.social.room_chat.sending = true;
        cx.notify();
        cx.spawn(async move |this, cx| {
            let path = format!("/v1/mp/lobbies/{code}/chat");
            let sent = cx
                .background_executor()
                .spawn(async move { api.post_value(&path, &json!({ "body": body, "nonce": nonce })) })
                .await;
            this.update(cx, |s, cx| {
                s.social.room_chat.sending = false;
                match sent.map(|v| {
                    serde_json::from_value::<RoomMessage>(v.get("message").cloned().unwrap_or_default())
                }) {
                    Ok(Ok(line)) => {
                        merge(s.social.room_chat.lines.entry(code).or_default(), vec![line]);
                        s.social.room_chat.scroll.scroll_to_bottom();
                    }
                    Ok(Err(_)) => {}
                    Err(e) => s.social.room_chat.error = Some(e.message),
                }
                cx.notify();
            })
            .ok();
        })
        .detach();
    }

    /// The room header's Chat button, while the chat is a drawer.
    pub(crate) fn room_chat_toggle(&self, cx: &mut Context<Self>) -> Button {
        let open = self.social.room_chat.drawer;
        Button::new("room-chat-toggle")
            .outline()
            .icon(IconName::MessageSquare)
            .label(tr("Chat"))
            .selected(open)
            .on_click(cx.listener(|this, _, _, cx| {
                this.social.room_chat.drawer = !this.social.room_chat.drawer;
                cx.notify();
            }))
    }

    /// The room chat panel: its header, its lines and the composer. `drawer` adds a close button.
    pub(crate) fn room_chat_panel(
        &self,
        members: usize,
        drawer: bool,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> Div {
        let chat = &self.social.room_chat;
        let code = self.chat_room_code().unwrap_or_default();
        let lines = chat.lines.get(&code).map(Vec::as_slice).unwrap_or_default();
        let me = self.my_room_id();
        let head = h_flex()
            .h(px(48.))
            .flex_shrink_0()
            .px(px(14.))
            .gap(px(8.))
            .items_center()
            .border_b_1()
            .border_color(p.border_variant)
            .child(
                Icon::new(IconName::MessageSquare)
                    .size(px(15.))
                    .text_color(p.text_muted),
            )
            .child(
                div()
                    .text_size(px(14.))
                    .font_weight(FontWeight::SEMIBOLD)
                    .child(tr("Room chat")),
            )
            .child(
                div()
                    .text_size(px(12.))
                    .text_color(p.text_muted)
                    .child(trf!("· {count} here", count = members)),
            )
            .child(div().flex_1())
            .when(drawer, |d| {
                d.child(
                    Button::new("room-chat-close")
                        .ghost()
                        .xsmall()
                        .icon(IconName::X)
                        .on_click(cx.listener(|this, _, _, cx| {
                            this.social.room_chat.drawer = false;
                            cx.notify();
                        })),
                )
            });
        let rows: Vec<AnyElement> = lines
            .iter()
            .enumerate()
            .map(|(i, m)| {
                let follows = i > 0
                    && lines[i - 1].system.is_none()
                    && m.system.is_none()
                    && lines[i - 1].from.as_ref().map(|f| &f.id) == m.from.as_ref().map(|f| &f.id);
                self.chat_line(m, follows, m.from.as_ref().is_some_and(|f| f.id == me), p, cx)
            })
            .collect();
        let list = v_flex()
            .id("room-chat-lines")
            .flex_1()
            .min_h_0()
            .overflow_y_scroll()
            .track_scroll(&chat.scroll)
            .px(px(12.))
            .py(px(10.))
            .gap(px(2.))
            .when(rows.is_empty(), |d| {
                d.child(
                    div()
                        .pt(px(24.))
                        .text_center()
                        .text_size(px(13.))
                        .text_color(p.text_placeholder)
                        .child(tr("No messages yet. Say hi to the room.")),
                )
            })
            .children(rows);
        let typed = chat
            .draft
            .as_ref()
            .map_or(0, |d| d.read(cx).value().chars().count());
        let composer = v_flex()
            .flex_shrink_0()
            .p(px(10.))
            .gap(px(6.))
            .border_t_1()
            .border_color(p.border_variant)
            .children(
                chat.error
                    .clone()
                    .map(|e| div().text_size(px(12.)).text_color(p.error).child(e)),
            )
            .child(
                h_flex()
                    .gap(px(6.))
                    .items_center()
                    .children(chat.draft.as_ref().map(|d| {
                        div()
                            .flex_1()
                            .min_w_0()
                            .child(Input::new(d).disabled(chat.sending))
                    }))
                    .child(
                        Button::new("room-chat-send")
                            .primary()
                            .small()
                            .icon(IconName::SendHorizontal)
                            .disabled(chat.sending || typed == 0 || typed > BODY_MAX)
                            .on_click(cx.listener(|this, _, window, cx| this.room_chat_send(window, cx))),
                    ),
            )
            .when(typed > BODY_MAX - 50, |d| {
                d.child(
                    div()
                        .text_size(px(11.))
                        .text_color(if typed > BODY_MAX {
                            p.error
                        } else {
                            p.text_placeholder
                        })
                        .child(format!("{typed}/{BODY_MAX}")),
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
            .child(list)
            .child(composer)
    }

    fn chat_line(
        &self,
        m: &RoomMessage,
        follows: bool,
        mine: bool,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> AnyElement {
        if m.system.is_some() {
            return div()
                .w_full()
                .py(px(6.))
                .text_center()
                .text_size(px(12.))
                .text_color(p.text_placeholder)
                .child(system_text(m))
                .into_any_element();
        }
        let from = m.from.clone().unwrap_or_default();
        let open = from.id.clone();
        let report = ReportTarget::room_message(&m.id, &from.name);
        let name_colour = if mine { p.accent } else { p.text };
        h_flex()
            .id(SharedString::from(format!("room-chat-{}", m.id)))
            .group("chat-line")
            .w_full()
            .gap(px(8.))
            .items_start()
            .pt(px(if follows { 0. } else { 8. }))
            .child(if follows {
                div().w(px(22.)).flex_shrink_0().into_any_element()
            } else {
                div()
                    .id(SharedString::from(format!("room-chat-face-{}", m.id)))
                    .cursor_pointer()
                    .child(self.person_face(&from.id, &from.name, from.avatar.as_deref(), None, 22., p))
                    .on_click(cx.listener({
                        let open = open.clone();
                        move |this, _, _, cx| this.open_profile(Some(open.clone()), cx)
                    }))
                    .into_any_element()
            })
            .child(
                v_flex()
                    .flex_1()
                    .min_w_0()
                    .when(!follows, |d| {
                        d.child(
                            div()
                                .id(SharedString::from(format!("room-chat-name-{}", m.id)))
                                .text_size(px(12.))
                                .font_weight(FontWeight::SEMIBOLD)
                                .text_color(name_colour)
                                .cursor_pointer()
                                .hover(|s| s.underline())
                                .child(from.name.clone())
                                .on_click(cx.listener(move |this, _, _, cx| {
                                    this.open_profile(Some(open.clone()), cx)
                                })),
                        )
                    })
                    .child(
                        div()
                            .text_size(px(13.))
                            .line_height(px(18.))
                            .text_color(p.text)
                            .child(m.body.clone()),
                    ),
            )
            .when(!mine, |d| {
                d.child(
                    div().invisible().group_hover("chat-line", |s| s.visible()).child(
                        Button::new(SharedString::from(format!("room-chat-report-{}", m.id)))
                            .ghost()
                            .xsmall()
                            .icon(IconName::Flag)
                            .tooltip(tr("Report"))
                            .on_click(cx.listener(move |this, _, window, cx| {
                                this.open_report(report.clone(), window, cx)
                            })),
                    ),
                )
            })
            .into_any_element()
    }
}

/// A seed that differs between sends, for message nonces.
fn rand_seed() -> u64 {
    std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map_or(0, |d| d.as_nanos() as u64)
}

/// The player's id in a debug build's made-up room chat.
const MOCK_ME: &str = "873815509097918504";

fn said(id: &str, from: (&str, &str), body: &str, at: i64, system: Option<&str>) -> RoomMessage {
    RoomMessage {
        id: id.into(),
        from: Some(RoomUser {
            id: from.0.into(),
            name: from.1.into(),
            ..RoomUser::default()
        }),
        body: body.into(),
        at,
        system: system.map(str::to_owned),
    }
}

/// The room chat a debug build shows with `SWOFTY_SOCIAL_MOCK`.
pub(crate) fn mock_lines() -> Vec<RoomMessage> {
    let jordi = ("u_jordi", "Jordi");
    let kenji = ("u_kenji", "Kenji");
    let me = (MOCK_ME, "Swofty");
    vec![
        said("c_01", jordi, "", 1, Some("joined")),
        said("c_02", jordi, "evening all", 2, None),
        said("c_03", kenji, "", 3, Some("joined")),
        said("c_04", kenji, "Monza again? 😅", 4, None),
        said("c_05", kenji, "fine, but 50% race please", 5, None),
        said("c_06", me, "50% it is. Wet or dry?", 6, None),
        said("c_07", jordi, "wet. always wet.", 7, None),
        said("c_08", ("u_ashton", "Ashton"), "", 8, Some("joined")),
        said(
            "c_09",
            ("u_ashton", "Ashton"),
            "hey, first time in a room, anything I need to install?",
            9,
            None,
        ),
        said(
            "c_10",
            me,
            "The launcher sorts the addons for you. Hit Ready when it's done.",
            10,
            None,
        ),
    ]
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn merge_skips_repeats_and_keeps_order() {
        let mut lines = mock_lines();
        let before = lines.len();
        merge(
            &mut lines,
            vec![
                mock_lines()[3].clone(),
                said("c_11", ("u", "U"), "late", 11, None),
            ],
        );
        assert_eq!(lines.len(), before + 1);
        assert_eq!(lines.last().map(|l| l.id.as_str()), Some("c_11"));
    }

    #[test]
    fn merge_keeps_the_newest_two_hundred() {
        let mut lines = Vec::new();
        let many = (0..250)
            .map(|i| said(&format!("c_{i:03}"), ("u", "U"), "x", i, None))
            .collect();
        merge(&mut lines, many);
        assert_eq!(lines.len(), KEPT);
        assert_eq!(lines[0].id, "c_050");
    }

    #[test]
    fn system_lines_read_as_sentences() {
        let joined = said("c", ("u", "Jordi"), "", 0, Some("joined"));
        assert_eq!(system_text(&joined), "Jordi joined");
        let host = said("c", ("u", "Jordi"), "", 0, Some("host"));
        assert_eq!(system_text(&host), "Jordi is the host now");
        let told = said("c", ("u", "Jordi"), "Jordi left the room", 0, Some("left"));
        assert_eq!(system_text(&told), "Jordi left the room");
    }

    #[test]
    fn the_chat_folds_into_a_drawer_when_narrow() {
        assert!(fits_column(1240.));
        assert!(!fits_column(1100.));
    }
}
