//! What the create form and the room page draw for a career room. What they say is worked out in
//! [`super::career`].

use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::{Disableable, Icon, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::online::multiplayer::types::{CAREER_PLAYERS, Career, RoomMode, SessionState};
use swofty_i18n::{tr, trn};

use super::career::{CareerCard, Pick, career_meta, career_title, owns};
use super::room_dialog::join_step;
use crate::shell::Shell;
use crate::ui::scale::{Hit, px};
use crate::ui::theme::{Palette, ScrollArea};
use crate::ui::{Callout, Field, Segmented, badge, label, selectable_row};

impl Shell {
    /// The player's own name, which tells their place in a saved career.
    fn room_own_name(&self) -> Option<&str> {
        self.account.session.as_ref().map(|m| m.name.as_str())
    }

    /// The create form's choice between a race room and a career room. `None` from a session module or a room
    /// server without career rooms, whose form creates race rooms as before.
    pub(super) fn room_mode_choice(&self, p: Palette, cx: &mut Context<Self>) -> Option<Field> {
        let careers = &self.rooms.careers;
        if !careers.available() {
            return None;
        }
        let career = careers.chosen();
        let shell = cx.entity().downgrade();
        let pick = |mode: RoomMode| {
            let shell = shell.clone();
            move |_: &mut Window, cx: &mut App| {
                shell.update(cx, |s, cx| s.room_set_mode(mode, cx)).ok();
            }
        };
        let choice = Segmented::new("mp-mode", p)
            .item(tr("Race"), !career, pick(RoomMode::Race))
            .item(tr("2-Player Career"), career, pick(RoomMode::Career));
        Some(Field::new(tr("Room type"), h_flex().child(choice)))
    }

    /// The create form's career: a new one, or one of the player's saved careers. A saved career the player
    /// started has its delete button.
    pub(super) fn room_career_picker(&self, p: Palette, cx: &mut Context<Self>) -> Field {
        let careers = &self.rooms.careers;
        let me = careers.own_id(self.room_own_name());
        let now = crate::services::game::now_secs() as u64;
        let fresh = careers.pick == Pick::New;
        let new = selectable_row("mp-career-new", fresh, p)
            .cursor_pointer()
            .when(!fresh, |d| d.hover(move |s| s.bg(p.hover)))
            .child(career_icon(IconName::Plus, fresh, p))
            .child(career_text(
                tr("New career").to_owned(),
                tr("You create it in F1 25, and your partner joins it there.").to_owned(),
                p,
            ))
            .on_click(cx.listener(|this, _, _, cx| this.room_pick_career(Pick::New, cx)));
        let saved: Vec<Div> = careers
            .list
            .iter()
            .map(|c| self.room_career_row(c, me.as_deref(), now, p, cx))
            .collect();
        let none = saved.is_empty().then(|| {
            div()
                .px(px(8.))
                .py(px(6.))
                .text_size(px(12.))
                .text_color(p.text_placeholder)
                .child(tr("You have no saved careers yet."))
        });
        let list = div()
            .rounded(px(8.))
            .border_1()
            .border_color(p.border)
            .overflow_hidden()
            .child(
                v_flex()
                    .max_h(px(236.))
                    .scroll_y("mp-careers")
                    .gap(px(2.))
                    .p(px(4.))
                    .pr(px(12.))
                    .child(new)
                    .children(saved)
                    .children(none),
            );
        Field::new(
            tr("Career"),
            v_flex()
                .gap(px(10.))
                .child(list)
                .children(careers.error.clone().map(Callout::error)),
        )
    }

    fn room_career_row(
        &self,
        career: &Career,
        me: Option<&str>,
        now: u64,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> Div {
        let careers = &self.rooms.careers;
        let id = career.career_id.as_str();
        let selected = careers.pick == Pick::Saved(id.to_owned());
        let pick = id.to_owned();
        let row = selectable_row(SharedString::from(format!("mp-career-{id}")), selected, p)
            .flex_1()
            .min_w_0()
            .cursor_pointer()
            .when(!selected, |d| d.hover(move |s| s.bg(p.hover)))
            .child(career_icon(IconName::Trophy, selected, p))
            .child(career_text(career_title(career, me), career_meta(career, now), p))
            .on_click(cx.listener(move |this, _, _, cx| {
                this.room_pick_career(Pick::Saved(pick.clone()), cx);
            }));
        let delete = owns(career, me).then(|| {
            let ask = id.to_owned();
            Button::new(SharedString::from(format!("mp-career-delete-{id}")))
                .ghost()
                .tap_sm()
                .icon(IconName::Trash)
                .tooltip(tr("Delete this career"))
                .loading(careers.deleting.as_deref() == Some(id))
                .disabled(careers.deleting.is_some())
                .on_click(cx.listener(move |this, _, window, cx| {
                    this.room_delete_career(ask.clone(), window, cx);
                }))
        });
        h_flex().gap(px(4.)).items_center().child(row).children(delete)
    }

    /// A career room's two places, in the create form where a race room picks its size.
    pub(super) fn room_career_players(&self) -> Button {
        Button::new("mp-max-career")
            .outline()
            .w(px(180.))
            .label(trn(
                usize::from(CAREER_PLAYERS),
                "{count} player",
                "{count} players",
            ))
            .disabled(true)
    }

    /// A career room's career on its page: which one it is, who it is with, and what the player does in F1 25
    /// to get into it.
    pub(super) fn room_career_card(&self, state: &SessionState, p: Palette) -> Option<Div> {
        let now = crate::services::game::now_secs() as u64;
        let card = CareerCard::of(state, &self.rooms.careers, self.room_own_name(), now)?;
        let line = |text: String| div().text_size(px(13.)).text_color(p.text_muted).child(text);
        let head = h_flex()
            .gap(px(12.))
            .items_center()
            .child(badge(IconName::Trophy, 36., p))
            .child(
                v_flex()
                    .flex_1()
                    .min_w_0()
                    .gap(px(2.))
                    .child(
                        div()
                            .text_size(px(15.))
                            .font_weight(FontWeight::SEMIBOLD)
                            .child(card.title),
                    )
                    .child(line(card.detail))
                    .children(card.saved.map(line)),
            );
        let steps = (!card.steps.is_empty()).then(|| {
            v_flex()
                .gap(px(12.))
                .pt(px(4.))
                .child(label(tr("WHAT TO DO IN F1 25"), p))
                .children(card.steps.iter().enumerate().map(|(i, s)| join_step(i + 1, s, p)))
        });
        Some(
            v_flex()
                .gap(px(8.))
                .child(self.section_head(tr("2-PLAYER CAREER"), p))
                .child(self.room_card(p).child(head).children(steps)),
        )
    }
}

fn career_icon(icon: IconName, selected: bool, p: Palette) -> Icon {
    Icon::new(icon)
        .size(px(16.))
        .flex_shrink_0()
        .text_color(if selected { p.accent } else { p.text_muted })
}

/// A career's two lines in the create form's list.
fn career_text(title: String, meta: String, p: Palette) -> Div {
    v_flex()
        .flex_1()
        .min_w_0()
        .gap(px(1.))
        .child(
            div()
                .text_size(px(14.))
                .font_weight(FontWeight::MEDIUM)
                .truncate()
                .child(title),
        )
        .when(!meta.is_empty(), |d| {
            d.child(
                div()
                    .text_size(px(12.))
                    .text_color(p.text_muted)
                    .truncate()
                    .child(meta),
            )
        })
}
