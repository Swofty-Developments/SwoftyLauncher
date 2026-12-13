use gpui_kit::component::{h_flex, v_flex};
use gpui_kit::*;

use crate::ui::scale::px;
use crate::ui::seat_strip;
use crate::ui::theme::palette;
use crate::ui::{Pill, label};

/// An open room in a lobby's grid: its name and host, a strip of its seats with how many are taken, a few chips, and
/// the way in.
#[derive(IntoElement)]
pub(crate) struct RoomTile {
    id: SharedString,
    title: SharedString,
    host: Option<AnyElement>,
    seats: Vec<Option<Hsla>>,
    count: SharedString,
    chips: Vec<SharedString>,
    action: Option<AnyElement>,
}

impl RoomTile {
    pub(crate) fn new(id: impl Into<SharedString>, title: impl Into<SharedString>) -> Self {
        Self {
            id: id.into(),
            title: title.into(),
            host: None,
            seats: Vec::new(),
            count: SharedString::default(),
            chips: Vec::new(),
            action: None,
        }
    }

    pub(crate) fn host(mut self, host: impl IntoElement) -> Self {
        self.host = Some(host.into_any_element());
        self
    }

    /// The room's seats, each the colour of the team in it or open, and how they read in words.
    pub(crate) fn seats(mut self, seats: Vec<Option<Hsla>>, count: impl Into<SharedString>) -> Self {
        self.seats = seats;
        self.count = count.into();
        self
    }

    pub(crate) fn chip(mut self, chip: impl Into<SharedString>) -> Self {
        self.chips.push(chip.into());
        self
    }

    pub(crate) fn action(mut self, action: impl IntoElement) -> Self {
        self.action = Some(action.into_any_element());
        self
    }
}

impl RenderOnce for RoomTile {
    fn render(self, _: &mut Window, cx: &mut App) -> impl IntoElement {
        let p = palette(cx);
        v_flex()
            .id(self.id)
            .min_w_0()
            .p(px(16.))
            .gap(px(12.))
            .rounded(px(8.))
            .border_1()
            .border_color(p.border)
            .bg(p.surface)
            .hover(move |s| s.border_color(p.text_placeholder))
            .child(
                v_flex()
                    .gap(px(6.))
                    .child(
                        div()
                            .truncate()
                            .text_size(px(15.))
                            .font_weight(FontWeight::SEMIBOLD)
                            .child(self.title),
                    )
                    .children(self.host),
            )
            .child(
                v_flex()
                    .gap(px(6.))
                    .child(seat_strip(&self.seats, p))
                    .child(label(self.count, p)),
            )
            .child(
                h_flex()
                    .gap(px(6.))
                    .items_center()
                    .children(self.chips.into_iter().map(Pill::new))
                    .child(div().flex_1())
                    .children(self.action),
            )
    }
}
