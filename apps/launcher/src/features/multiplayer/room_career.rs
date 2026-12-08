//! What the create form and the room page draw for a career room. What they say is worked out in
//! [`super::career`].

use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::{Disableable, Icon, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::online::multiplayer::types::{Career, RoomMode, SessionState};
use swofty_i18n::tr;

use super::career::{CareerCard, Pick, career_meta, career_title};
use super::room_dialog::join_step;
use crate::shell::Shell;
use crate::ui::scale::{Hit, px};
use crate::ui::theme::{Palette, ScrollArea};
use crate::ui::{Callout, Field, Segmented, badge, label, selectable_row};

/// The rows the create form's career list shows before it scrolls: a new career and three saved ones, which
/// keeps the whole form in a window of the launcher's first size.
const LIST_ROWS: usize = 4;
const ROW_HEIGHT: f32 = 52.;
const ROW_GAP: f32 = 2.;
const LIST_PAD: f32 = 4.;
/// The room the list leaves its scrollbar once it scrolls.
const SCROLLBAR_PAD: f32 = 12.;

/// The height of [`LIST_ROWS`] rows with their gaps and the list's padding.
fn list_height() -> f32 {
    let rows = LIST_ROWS as f32;
    rows * ROW_HEIGHT + (rows - 1.) * ROW_GAP + 2. * LIST_PAD
}

impl Shell {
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
            .item(tr("Two Player Career"), career, pick(RoomMode::Career));
        Some(Field::new(tr("Room type"), h_flex().child(choice)))
    }

    /// The create form's career: a new one, or one of the player's saved careers. A saved career the player
    /// started has its delete button.
    pub(super) fn room_career_picker(&self, p: Palette, cx: &mut Context<Self>) -> Field {
        let careers = &self.rooms.careers;
        let now = crate::services::game::now_secs() as u64;
        let fresh = careers.pick == Pick::New;
        let new = selectable_row("mp-career-new", fresh, p)
            .h(px(ROW_HEIGHT))
            .flex_shrink_0()
            .cursor_pointer()
            .when(!fresh, |d| d.hover(move |s| s.bg(p.hover)))
            .child(career_icon(IconName::Plus, fresh, p))
            .child(career_text(
                tr("New career").to_owned(),
                tr("You create it in F1 25, and your partner joins it there.").to_owned(),
                p,
            ))
            .on_click(cx.listener(|this, _, _, cx| this.room_pick_career(Pick::New, cx)));
        let saved: Vec<Stateful<Div>> = careers
            .list
            .iter()
            .map(|c| self.room_career_row(c, now, p, cx))
            .collect();
        let none = saved.is_empty().then(|| {
            div()
                .px(px(8.))
                .py(px(6.))
                .text_size(px(12.))
                .text_color(p.text_placeholder)
                .child(tr("You have no saved careers yet."))
        });
        let scrolls = saved.len() + 1 > LIST_ROWS;
        let list = div()
            .rounded(px(8.))
            .border_1()
            .border_color(p.border)
            .overflow_hidden()
            .child(
                v_flex()
                    .max_h(px(list_height()))
                    .scroll_y("mp-careers")
                    .gap(px(ROW_GAP))
                    .p(px(LIST_PAD))
                    .when(scrolls, |d| d.pr(px(SCROLLBAR_PAD)))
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

    /// A saved career in the create form's list. The room server says which ones the player started, and only
    /// those have a delete button; it refuses anyone else whatever the launcher offers.
    fn room_career_row(
        &self,
        career: &Career,
        now: u64,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> Stateful<Div> {
        let careers = &self.rooms.careers;
        let id = career.career_id.as_str();
        let selected = careers.pick == Pick::Saved(id.to_owned());
        let pick = id.to_owned();
        let delete = career.owned.then(|| {
            let ask = id.to_owned();
            let button = Button::new(SharedString::from(format!("mp-career-delete-{id}")))
                .ghost()
                .tap_sm()
                .icon(IconName::Trash)
                .tooltip(tr("Delete this career"))
                .loading(careers.deleting.as_deref() == Some(id))
                .disabled(careers.deleting.is_some())
                .on_click(cx.listener(move |this, _, window, cx| {
                    this.room_delete_career(ask.clone(), window, cx);
                }));
            // The button's clicks don't pick the row around it.
            div()
                .id(SharedString::from(format!("mp-career-delete-hold-{id}")))
                .flex_shrink_0()
                .on_click(|_, _, cx| cx.stop_propagation())
                .child(button)
        });
        selectable_row(SharedString::from(format!("mp-career-{id}")), selected, p)
            .h(px(ROW_HEIGHT))
            .flex_shrink_0()
            .cursor_pointer()
            .when(!selected, |d| d.hover(move |s| s.bg(p.hover)))
            .child(career_icon(IconName::Trophy, selected, p))
            .child(career_text(career_title(career), career_meta(career, now), p))
            .children(delete)
            .on_click(cx.listener(move |this, _, _, cx| {
                this.room_pick_career(Pick::Saved(pick.clone()), cx);
            }))
    }

    /// A career room's career on its page: which one it is, who it is with, and what the player does in F1 25
    /// to get into it.
    pub(super) fn room_career_card(&self, state: &SessionState, p: Palette) -> Option<Div> {
        let now = crate::services::game::now_secs() as u64;
        let card = CareerCard::of(state, &self.rooms.careers, now)?;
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
                    .children(card.lines.into_iter().map(line)),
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
                .child(self.section_head(tr("TWO PLAYER CAREER"), p))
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
                .line_height(px(20.))
                .font_weight(FontWeight::MEDIUM)
                .truncate()
                .child(title),
        )
        .when(!meta.is_empty(), |d| {
            d.child(
                div()
                    .text_size(px(12.))
                    .line_height(px(16.))
                    .text_color(p.text_muted)
                    .truncate()
                    .child(meta),
            )
        })
}
