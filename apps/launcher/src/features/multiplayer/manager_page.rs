//! F1 Manager 2024's Multiplayer page and its popups, built from the rooms pages' parts.

use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::input::Input;
use gpui_kit::component::{Disableable, Icon, Sizable, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::game::GameId;
use swofty_core::games::f1_manager_24::career::names;
use swofty_core::games::f1_manager_24::multiplayer::{Link, Listed, Room};
use swofty_i18n::{tr, trf};

use super::manager::{
    Access, Create, Dialog, Join, Mood, Pick, Work, can_get_addons, can_update_addons, link_line,
    missing_line, sentence, standing_word, synced_line,
};
use super::room_dialog::dialog_card;
use super::rooms::{action_card, list_loading, list_note};
use crate::features::save_editor::describe;
use crate::features::social::people::Person;
use crate::shell::{Page, Shell};
use crate::ui::scale::{Hit, px};
use crate::ui::theme::Palette;
use crate::ui::tokens::space::GUTTER;
use crate::ui::{Callout, EmptyState, Field, Overlay, PageHeader, badge, label, tag};

/// The widest the page's column grows.
const COLUMN_MAX: f32 = 980.;

fn mood_colour(mood: Mood, p: Palette) -> Hsla {
    match mood {
        Mood::Good => p.success,
        Mood::Waiting => p.warning,
        Mood::Muted => p.text_muted,
    }
}

fn note_line(text: &'static str, p: Palette) -> Div {
    div()
        .text_size(px(13.))
        .line_height(px(19.))
        .text_color(p.text_muted)
        .child(text)
}

/// A pickable row of a popup's list, lit while it is the pick.
fn pick_row(id: SharedString, on: bool, title: String, detail: String, p: Palette) -> Stateful<Div> {
    h_flex()
        .id(id)
        .px(px(14.))
        .py(px(10.))
        .gap(px(12.))
        .items_center()
        .rounded(px(8.))
        .border_1()
        .border_color(if on { p.accent } else { p.border })
        .when(on, |d| d.bg(p.selected))
        .cursor_pointer()
        .hover(move |s| s.border_color(p.accent))
        .child(
            v_flex()
                .flex_1()
                .min_w_0()
                .gap(px(2.))
                .child(
                    div()
                        .text_size(px(14.))
                        .font_weight(FontWeight::SEMIBOLD)
                        .truncate()
                        .child(title),
                )
                .child(
                    div()
                        .text_size(px(12.))
                        .text_color(p.text_muted)
                        .truncate()
                        .child(detail),
                ),
        )
        .when(on, |d| {
            d.child(
                Icon::new(IconName::CircleCheck)
                    .size(px(16.))
                    .text_color(p.accent),
            )
        })
}

impl Shell {
    /// F1 Manager 2024's Multiplayer page: the room this launcher is in, or the ways into one and the open rooms.
    pub(crate) fn manager_page(&mut self, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let header = PageHeader::new(tr("Multiplayer")).subtitle(tr(
            "Play one F1 Manager 2024 career together: each player manages a team, the host's game runs the career, and the launcher keeps everyone's saves in step.",
        ));
        let body = match self.manager_access() {
            Access::SignedOut => EmptyState::new(IconName::Lock, tr("Sign in to play multiplayer"))
                .body(tr(
                    "Rooms need your Swofty account, so the players know who manages which team.",
                ))
                .action(
                    Button::new("f1m-mp-log-in")
                        .primary()
                        .label(tr("Log in"))
                        .on_click(cx.listener(|this, _, _, cx| this.open_login_sheet(cx))),
                )
                .into_any_element(),
            Access::Denied => EmptyState::new(IconName::Lock, tr("No multiplayer access"))
                .body(self.manager_denied())
                .into_any_element(),
            Access::Open => self.manager_body(p, cx),
        };
        v_flex().size_full().child(header).child(body).into_any_element()
    }

    fn manager_body(&mut self, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let m = &self.manager;
        let room = m.view.room.clone();
        let running = self.manager_running();
        let running_note = match room.is_some() {
            true => tr(
                "F1 Manager 2024 is running. The launcher sends what you save as you play, and takes a new version in once the game is closed, or from the game's SWOFTY menu at its main menu.",
            ),
            false => tr(
                "F1 Manager 2024 is running. Close it to create or join a room: the launcher writes career saves only while the game is closed.",
            ),
        };
        let error = m.error.clone().filter(|_| m.dialog.is_none());
        let refused = m.refused.clone().filter(|_| room.is_none());
        let main = match &room {
            Some(room) => self.manager_room(room, p, cx),
            None => self.manager_lobby(p, cx),
        };
        let column = v_flex()
            .id("f1m-mp")
            .px(px(GUTTER))
            .pb(px(24.))
            .gap(px(16.))
            .w_full()
            .max_w(px(COLUMN_MAX))
            .when(running, |d| {
                d.child(Callout::info(running_note).icon(IconName::Gamepad2))
            })
            .children(refused.map(Callout::error))
            .children(error.map(Callout::error))
            .child(main)
            .child(self.manager_notes(p));
        self.manager
            .smooth
            .area("f1m-mp-scroll", column, &self.manager.scroll, cx)
            .into_any_element()
    }

    fn manager_lobby(&self, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let m = &self.manager;
        let blocked = m.working.is_some() || self.manager_running() || m.refused.is_some();
        let actions = h_flex()
            .gap(px(12.))
            .flex_wrap()
            .child(
                action_card(
                    "f1m-mp-create-open",
                    IconName::Plus,
                    tr("Create room"),
                    Some(tr("Host one of your careers")),
                    (true, blocked),
                    p,
                )
                .when(!blocked, |d| {
                    d.on_click(cx.listener(|this, _, _, cx| this.manager_open_create(cx)))
                }),
            )
            .child(
                action_card(
                    "f1m-mp-code-open",
                    IconName::KeyRound,
                    tr("Join with code"),
                    Some(tr("Join a room with its invite code")),
                    (false, blocked),
                    p,
                )
                .when(!blocked, |d| {
                    d.on_click(cx.listener(|this, _, _, cx| this.manager_open_join(cx)))
                }),
            );
        let title = match m.rooms_loaded {
            true => trf!("OPEN ROOMS \u{00b7} {count}", count = m.rooms.len()),
            false => tr("OPEN ROOMS").to_owned(),
        };
        let list = if !m.rooms_loaded {
            list_loading(tr("Loading rooms\u{2026}"), p)
        } else if m.rooms.is_empty() {
            let body = match m.rooms_failed && m.refused.is_none() {
                true => tr("The room list didn't load. It tries again in a few seconds."),
                false => tr("Create one, or join a private room with its invite code."),
            };
            list_note(IconName::Users, tr("No open rooms").to_owned(), body, p)
        } else {
            v_flex()
                .rounded(px(6.))
                .border_1()
                .border_color(p.border)
                .overflow_hidden()
                .children(
                    m.rooms
                        .iter()
                        .enumerate()
                        .map(|(i, r)| self.manager_room_row(r, i == 0, blocked, p, cx)),
                )
                .into_any_element()
        };
        v_flex()
            .gap(px(16.))
            .child(actions)
            .child(
                v_flex()
                    .gap(px(8.))
                    .child(self.section_head(title, p))
                    .child(list),
            )
            .into_any_element()
    }

    fn manager_room_row(
        &self,
        r: &Listed,
        first: bool,
        blocked: bool,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> AnyElement {
        let code = r.code.clone();
        let name = match r.name.trim().is_empty() {
            true => tr("Room").to_owned(),
            false => r.name.clone(),
        };
        let host = r
            .host
            .as_ref()
            .map(|h| trf!("Hosted by {host}", host = h.name))
            .unwrap_or_default();
        h_flex()
            .px(px(16.))
            .py(px(12.))
            .gap(px(12.))
            .items_center()
            .when(!first, |d| d.border_t_1().border_color(p.border_variant))
            .child(badge(IconName::Users, 32., p))
            .child(
                v_flex()
                    .flex_1()
                    .min_w_0()
                    .gap(px(2.))
                    .child(
                        div()
                            .text_size(px(14.))
                            .font_weight(FontWeight::SEMIBOLD)
                            .truncate()
                            .child(name),
                    )
                    .child(
                        div()
                            .text_size(px(13.))
                            .text_color(p.text_muted)
                            .truncate()
                            .child(host),
                    ),
            )
            .child(div().text_size(px(13.)).text_color(p.text_muted).child(format!(
                "{}/{}",
                r.members,
                r.max_members.max(r.members)
            )))
            .child(
                Button::new(SharedString::from(format!("f1m-mp-join-{}", r.code)))
                    .outline()
                    .tap_sm()
                    .icon(IconName::LogIn)
                    .label(tr("Join"))
                    .disabled(blocked)
                    .on_click(cx.listener(move |this, _, _, cx| this.manager_look(code.clone(), cx))),
            )
            .into_any_element()
    }

    fn manager_room(&self, room: &Room, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let m = &self.manager;
        let v = &m.view;
        let now = crate::services::game::now_secs() as i64;
        let role = match (room.host, room.team) {
            (true, _) => tr("You host this career").to_owned(),
            (false, Some(team)) => trf!(
                "You manage {team}",
                team = room.team_name.clone().unwrap_or_else(|| team.to_string())
            ),
            (false, None) => tr("You haven't picked a team yet").to_owned(),
        };
        let name = match room.name.trim().is_empty() {
            true => tr("Room").to_owned(),
            false => room.name.clone(),
        };
        let closed = matches!(v.link, Some(Link::Closed(_)));
        let link = v.link.as_ref().and_then(link_line);
        let leaving = m.working == Some(Work::Leave);
        let code = room.code.clone();
        let career = match (room.version, room.day) {
            (0, _) => tr("The host hasn't shared the career yet.").to_owned(),
            (version, Some(day)) => trf!(
                "Version {version} \u{00b7} {date}",
                version = version,
                date = names::date(day)
            ),
            (version, None) => trf!("Version {version}", version = version),
        };
        let head = h_flex()
            .gap(px(14.))
            .items_center()
            .child(badge(IconName::Users, 44., p))
            .child(
                v_flex()
                    .flex_1()
                    .min_w_0()
                    .gap(px(2.))
                    .child(
                        div()
                            .text_size(px(18.))
                            .font_weight(FontWeight::SEMIBOLD)
                            .truncate()
                            .child(name),
                    )
                    .child(div().text_size(px(13.)).text_color(p.text_muted).child(role)),
            )
            .child(
                v_flex()
                    .items_end()
                    .gap(px(2.))
                    .child(label(tr("INVITE CODE"), p))
                    .child(
                        h_flex()
                            .gap(px(6.))
                            .items_center()
                            .child(
                                div()
                                    .text_size(px(16.))
                                    .font_weight(FontWeight::SEMIBOLD)
                                    .child(room.code.clone()),
                            )
                            .child(
                                Button::new("f1m-mp-copy-code")
                                    .ghost()
                                    .tap_xs()
                                    .icon(IconName::Copy)
                                    .on_click(move |_, _, cx| {
                                        cx.write_to_clipboard(ClipboardItem::new_string(code.clone()));
                                    }),
                            ),
                    ),
            );
        let status = v_flex()
            .gap(px(4.))
            .child(div().text_size(px(14.)).child(synced_line(room, now)))
            .child(div().text_size(px(13.)).text_color(p.text_muted).child(career))
            .children(link.map(|(text, mood)| {
                div()
                    .text_size(px(13.))
                    .text_color(mood_colour(mood, p))
                    .child(text)
            }));
        let in_room: Vec<&str> = room
            .members
            .iter()
            .filter(|m| v.online.get(&m.user) == Some(&true))
            .map(|m| m.user.as_str())
            .chain([room.user.as_str()])
            .collect();
        let invite = (!closed).then(|| self.invite_button(room.code.clone(), &in_room, p, cx));
        let buttons = h_flex()
            .gap(px(8.))
            .child(
                Button::new("f1m-mp-sync")
                    .primary()
                    .h(px(36.))
                    .px(px(16.))
                    .icon(IconName::RefreshCw)
                    .label(tr("Sync now"))
                    .loading(v.busy)
                    .disabled(closed || v.busy || m.working.is_some())
                    .on_click(cx.listener(|this, _, _, cx| this.manager_sync_now(cx))),
            )
            .children(can_update_addons(room).then(|| {
                Button::new("f1m-mp-update-addons")
                    .ghost()
                    .h(px(36.))
                    .px(px(14.))
                    .icon(IconName::Package)
                    .label(tr("Update room addons"))
                    .tooltip(tr(
                        "Make the addons you have on now the room's, between sessions. The players get them before the \
                         next one.",
                    ))
                    .loading(m.working == Some(Work::UpdateAddons))
                    .disabled(closed || m.working.is_some() || self.manager_running())
                    .on_click(cx.listener(|this, _, _, cx| this.manager_update_room_addons(cx)))
            }))
            .child(div().flex_1())
            .children(invite)
            .child(
                Button::new("f1m-mp-leave")
                    .ghost()
                    .h(px(36.))
                    .px(px(14.))
                    .icon(IconName::LogOut)
                    .label(tr("Leave room"))
                    .loading(leaving)
                    .disabled(m.working.is_some())
                    .on_click(cx.listener(|this, _, _, cx| this.manager_leave(cx))),
            );
        let reopen = closed.then(|| {
            let (text, button) = match room.host {
                true => (
                    tr("Open the room again for this career. It gets a new invite code to share with the players."),
                    Button::new("f1m-mp-reopen")
                        .primary()
                        .tap_sm()
                        .label(tr("Open again"))
                        .loading(m.working == Some(Work::Reopen))
                        .disabled(m.working.is_some())
                        .on_click(cx.listener(|this, _, _, cx| this.manager_reopen(cx))),
                ),
                false => (
                    tr("Join the host's new room with its invite code. Your team and your save stay."),
                    Button::new("f1m-mp-rejoin")
                        .primary()
                        .tap_sm()
                        .label(tr("Join new room"))
                        .disabled(m.working.is_some())
                        .on_click(cx.listener(|this, _, _, cx| this.manager_open_rejoin(cx))),
                ),
            };
            Callout::warning(text).actions(button)
        });
        let warnings = room
            .warnings
            .iter()
            .filter(|_| room.host)
            .map(|w| Callout::warning(sentence(w)));
        let edited = room.edits.last().filter(|_| !room.host).map(|e| {
            Callout::info(match e.summary.trim() {
                "" => tr("The host edited the career.").to_owned(),
                s => trf!("The host edited the career: {summary}", summary = sentence(s)),
            })
        });
        let editing = room.editing.filter(|_| room.host).map(|_| {
            Callout::info(tr(
                "The career is open in your DB Editor. Players' changes wait until you close it there.",
            ))
        });
        let missing = (!m.missing.is_empty()).then(|| {
            Callout::warning(trf!(
                "This room plays with addons you don't have at its versions: {list}. Room sessions turn on exactly the \
                 room's addons, and your own come back after.",
                list = missing_line(&m.missing)
            ))
            .actions(
                Button::new("f1m-mp-get-addons")
                    .primary()
                    .tap_sm()
                    .label(tr("Get room addons"))
                    .loading(m.working == Some(Work::GetAddons))
                    .disabled(m.working.is_some())
                    .on_click(cx.listener(|this, _, _, cx| this.manager_get_room_addons(cx))),
            )
        });
        let card = self.room_card(p).child(head).child(status).child(buttons);
        v_flex()
            .gap(px(16.))
            .child(card)
            .children(reopen)
            .children(missing)
            .children(editing)
            .children(edited)
            .children(warnings)
            .child(
                v_flex()
                    .gap(px(8.))
                    .child(self.section_head(trf!("PLAYERS \u{00b7} {count}", count = room.members.len()), p))
                    .child(self.manager_players(room, p, cx)),
            )
            .into_any_element()
    }

    fn manager_players(&self, room: &Room, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        if room.members.is_empty() {
            return list_note(
                IconName::Users,
                tr("No players yet").to_owned(),
                tr("Share the invite code. Players pick their team when they join."),
                p,
            );
        }
        let online = &self.manager.view.online;
        v_flex()
            .rounded(px(6.))
            .border_1()
            .border_color(p.border)
            .overflow_hidden()
            .children(room.members.iter().enumerate().map(|(i, seat)| {
                let who = Person {
                    id: seat.user.clone(),
                    name: seat.name.clone(),
                    avatar: None,
                    host: seat.host,
                    friend: false,
                    me: seat.user == room.user,
                };
                let (word, mood) = standing_word(seat.standing);
                let team = seat.team_name.clone().unwrap_or_default();
                let dot = online.get(&seat.user).map(|on| {
                    div()
                        .size(px(8.))
                        .rounded_full()
                        .bg(if *on { p.success } else { p.text_placeholder })
                });
                h_flex()
                    .px(px(16.))
                    .py(px(12.))
                    .gap(px(12.))
                    .items_center()
                    .when(i > 0, |d| d.border_t_1().border_color(p.border_variant))
                    .child(self.person_avatar("f1m-mp-seat", &who, 32., p, cx))
                    .child(
                        v_flex()
                            .flex_1()
                            .min_w_0()
                            .gap(px(2.))
                            .child(
                                h_flex()
                                    .gap(px(8.))
                                    .items_center()
                                    .child(
                                        self.person_name("f1m-mp-seat", &who, (14., p.text), p, cx)
                                            .font_weight(FontWeight::MEDIUM),
                                    )
                                    .children(dot)
                                    .when(seat.host, |d| d.child(tag(tr("Host"), p)))
                                    .when(who.me, |d| d.child(tag(tr("You"), p))),
                            )
                            .child(div().text_size(px(13.)).text_color(p.text_muted).child(team)),
                    )
                    .child(
                        div()
                            .text_size(px(13.))
                            .text_color(mood_colour(mood, p))
                            .child(word),
                    )
            }))
            .into_any_element()
    }

    fn manager_notes(&self, p: Palette) -> Div {
        v_flex()
            .gap(px(6.))
            .pt(px(4.))
            .child(label(tr("BEFORE YOU PLAY"), p))
            .child(note_line(
                tr("Save in game before you quit: the launcher sends what you saved, and what you managed after the game's last save is lost."),
                p,
            ))
            .child(note_line(
                tr("Continue loads your newest save, which after a sync is the multiplayer career."),
                p,
            ))
            .child(note_line(
                tr("Steam Cloud uploads the room's save when the game exits, and may ask about a conflict if another computer changed it."),
                p,
            ))
            .child(note_line(
                tr("The host's game runs the career, so its difficulty and created team are the host's. A seat is fixed once the career moves past the day it was taken."),
                p,
            ))
    }

    /// The popup over the page: creating a room, joining one with the team pick, or joining the host's new room.
    pub(crate) fn manager_dialog(&mut self, p: Palette, cx: &mut Context<Self>) -> Option<impl IntoElement> {
        if self.games.active != GameId::F1Manager24 || self.navigation.page != Page::Multiplayer {
            return None;
        }
        let card = match self.manager.dialog.clone()? {
            Dialog::Create(c) => self.manager_create_dialog(&c, p, cx),
            Dialog::Join(j) => self.manager_join_dialog(&j, p, cx),
            Dialog::Rejoin => self.manager_rejoin_dialog(p, cx),
        };
        let shell = cx.entity().downgrade();
        Some(
            Overlay::new("f1m-mp-dialog")
                .below_title_bar()
                .scrolls()
                .on_dismiss(move |_, cx| {
                    shell.update(cx, |s, cx| s.manager_close_dialog(cx)).ok();
                })
                .child(card),
        )
    }

    fn manager_create_dialog(&self, c: &Create, p: Palette, cx: &mut Context<Self>) -> Div {
        let working = self.manager.working;
        let create = Button::new("f1m-mp-create")
            .primary()
            .h(px(38.))
            .px(px(18.))
            .icon(IconName::Plus)
            .label(tr("Create room"))
            .loading(working == Some(Work::Create))
            .disabled(c.pick.is_none() || working.is_some())
            .on_click(cx.listener(|this, _, _, cx| this.manager_create(cx)));
        let mut rows: Vec<AnyElement> = Vec::new();
        for (i, l) in c.saves.iter().enumerate() {
            let (manager, team, when) = describe(l);
            let pick = Pick::Save(l.path.clone());
            let on = c.pick.as_ref() == Some(&pick);
            let title = [manager, team]
                .into_iter()
                .filter(|s| !s.is_empty())
                .collect::<Vec<_>>()
                .join(" \u{00b7} ");
            rows.push(
                pick_row(
                    SharedString::from(format!("f1m-mp-save-{i}")),
                    on,
                    title,
                    format!("{when} \u{00b7} {}", l.name),
                    p,
                )
                .on_click(cx.listener(move |this, _, _, cx| this.manager_pick(pick.clone(), cx)))
                .into_any_element(),
            );
        }
        for career in &c.careers {
            let pick = Pick::Career(career.career_id.clone());
            let on = c.pick.as_ref() == Some(&pick);
            let text = |k: &str| {
                career
                    .meta
                    .get(k)
                    .and_then(|v| v.as_str())
                    .unwrap_or("")
                    .to_owned()
            };
            let title = [text("label"), text("team")]
                .into_iter()
                .filter(|s| !s.is_empty())
                .collect::<Vec<_>>()
                .join(" \u{00b7} ");
            let title = match title.is_empty() {
                true => tr("Shared career").to_owned(),
                false => title,
            };
            rows.push(
                pick_row(
                    SharedString::from(format!("f1m-mp-career-{}", career.career_id)),
                    on,
                    title,
                    trf!(
                        "On the server \u{00b7} version {version}",
                        version = career.version
                    ),
                    p,
                )
                .on_click(cx.listener(move |this, _, _, cx| this.manager_pick(pick.clone(), cx)))
                .into_any_element(),
            );
        }
        let careers: AnyElement = if c.loading {
            list_loading(tr("Reading your saves\u{2026}"), p)
        } else if rows.is_empty() {
            list_note(
                IconName::Database,
                tr("No career saves yet").to_owned(),
                tr("Start a career in F1 Manager 2024 and save it, then create the room."),
                p,
            )
        } else {
            v_flex().gap(px(8.)).children(rows).into_any_element()
        };
        let choice = |public: bool, icon: IconName, title: &'static str, body: &'static str| {
            let on = c.public == public;
            v_flex()
                .id(if public { "f1m-mp-public" } else { "f1m-mp-private" })
                .flex_1()
                .min_w_0()
                .gap(px(6.))
                .p(px(14.))
                .rounded(px(10.))
                .border_1()
                .border_color(if on { p.accent } else { p.border })
                .when(on, |d| d.bg(p.selected))
                .cursor_pointer()
                .hover(move |s| s.border_color(p.accent))
                .child(
                    h_flex()
                        .gap(px(8.))
                        .items_center()
                        .child(Icon::new(icon).size(px(16.)).text_color(if on {
                            p.accent
                        } else {
                            p.text_muted
                        }))
                        .child(
                            div()
                                .text_size(px(14.))
                                .font_weight(FontWeight::SEMIBOLD)
                                .child(title),
                        ),
                )
                .child(
                    div()
                        .text_size(px(12.))
                        .line_height(px(17.))
                        .text_color(p.text_muted)
                        .child(body),
                )
                .on_click(cx.listener(move |this, _, _, cx| this.manager_public(public, cx)))
        };
        let who = h_flex()
            .gap(px(10.))
            .child(choice(
                false,
                IconName::Lock,
                tr("Private"),
                tr("Players join with the invite code."),
            ))
            .child(choice(
                true,
                IconName::Globe,
                tr("Public"),
                tr("Listed for every F1 Manager 2024 player."),
            ));
        dialog_card(600., p)
            .child(self.dialog_head(
                badge(IconName::Users, 44., p).into_any_element(),
                tr("Create a room").to_owned(),
                Some(tr("Pick the career the room plays. It goes into a save slot of its own, so your other saves are never written.").to_owned()),
                p,
                cx,
            ))
            .child(Field::new(tr("Career"), careers))
            .child(Field::new(tr("Who can join"), who))
            .children(self.manager.error.clone().map(Callout::error))
            .child(self.dialog_foot(create, cx))
    }

    fn manager_join_dialog(&self, j: &Join, p: Palette, cx: &mut Context<Self>) -> Div {
        let working = self.manager.working;
        let Some(look) = &j.look else {
            let find = Button::new("f1m-mp-find")
                .primary()
                .h(px(38.))
                .px(px(18.))
                .icon(IconName::Search)
                .label(tr("Find room"))
                .loading(working == Some(Work::Look))
                .disabled(working.is_some())
                .on_click(cx.listener(|this, _, _, cx| {
                    let code = this.manager.code.read(cx).value().to_string();
                    this.manager_look(code, cx);
                }));
            return dialog_card(480., p)
                .child(self.dialog_head(
                    badge(IconName::KeyRound, 44., p).into_any_element(),
                    tr("Join with code").to_owned(),
                    Some(tr("Ask the host for the room's invite code. You pick your team next.").to_owned()),
                    p,
                    cx,
                ))
                .child(Field::new(
                    tr("Invite code"),
                    Input::new(&self.manager.code).large().disabled(working.is_some()),
                ))
                .children(self.manager.error.clone().map(Callout::error))
                .child(self.dialog_foot(find, cx));
        };
        let blocked = !look.problems.is_empty();
        let join = Button::new("f1m-mp-join")
            .primary()
            .h(px(38.))
            .px(px(18.))
            .icon(IconName::LogIn)
            .label(tr("Join room"))
            .loading(working == Some(Work::Join))
            .disabled(j.team.is_none() || blocked || working.is_some())
            .on_click(cx.listener(|this, _, _, cx| this.manager_join(cx)));
        let teams = h_flex()
            .flex_wrap()
            .gap(px(8.))
            .children(look.choices.iter().cloned().map(|choice| {
                let on = j.team == Some(choice.team);
                let free = choice.taken.is_none();
                let detail = match &choice.taken {
                    Some(who) => trf!("Managed by {who}", who = who),
                    None => tr("Free").to_owned(),
                };
                let team = choice.team;
                pick_row(
                    SharedString::from(format!("f1m-mp-team-{team}")),
                    on,
                    choice.name,
                    detail,
                    p,
                )
                .w(px(250.))
                .when(!free, |d| d.opacity(0.5).cursor_default())
                .when(free, |d| {
                    d.on_click(cx.listener(move |this, _, _, cx| this.manager_pick_team(team, cx)))
                })
            }));
        let name = match look.name.trim().is_empty() {
            true => tr("Room").to_owned(),
            false => look.name.clone(),
        };
        let problems = blocked.then(|| {
            Callout::error(
                look.problems
                    .iter()
                    .map(|s| sentence(s))
                    .collect::<Vec<_>>()
                    .join(" "),
            )
            .title(tr("Your game can't play this career"))
        });
        let problems = problems.map(|c| match can_get_addons(look) {
            true => c.actions(
                Button::new("f1m-mp-join-get-addons")
                    .primary()
                    .tap_sm()
                    .label(tr("Get room addons"))
                    .loading(working == Some(Work::GetAddons))
                    .disabled(working.is_some())
                    .on_click(cx.listener(|this, _, _, cx| this.manager_get_room_addons(cx))),
            ),
            false => c,
        });
        dialog_card(560., p)
            .child(self.dialog_head(
                badge(IconName::Users, 44., p).into_any_element(),
                name,
                Some(trf!("Hosted by {host} \u{00b7} pick the team you manage", host = look.host)),
                p,
                cx,
            ))
            .children(problems)
            .children((!look.shared).then(|| {
                Callout::info(tr(
                    "The host hasn't shared the career yet. Pick your team, and the career comes when they do.",
                ))
            }))
            .child(Field::new(tr("Team"), teams))
            .children(self.manager.error.clone().map(Callout::error))
            .child(self.dialog_foot(join, cx))
    }

    fn manager_rejoin_dialog(&self, p: Palette, cx: &mut Context<Self>) -> Div {
        let working = self.manager.working;
        let join = Button::new("f1m-mp-rejoin-code")
            .primary()
            .h(px(38.))
            .px(px(18.))
            .icon(IconName::LogIn)
            .label(tr("Join room"))
            .loading(working == Some(Work::Rejoin))
            .disabled(working.is_some())
            .on_click(cx.listener(|this, _, _, cx| {
                let code = this.manager.code.read(cx).value().to_string();
                this.manager_rejoin(code, cx);
            }));
        dialog_card(480., p)
            .child(self.dialog_head(
                badge(IconName::KeyRound, 44., p).into_any_element(),
                tr("Join the host's new room").to_owned(),
                Some(tr("The room closed. Ask the host for the new invite code: your team and your save stay.").to_owned()),
                p,
                cx,
            ))
            .child(Field::new(
                tr("Invite code"),
                Input::new(&self.manager.code).large().disabled(working.is_some()),
            ))
            .children(self.manager.error.clone().map(Callout::error))
            .child(self.dialog_foot(join, cx))
    }
}
