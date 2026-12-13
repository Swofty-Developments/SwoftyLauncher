//! Small cards for a track and a round, shared by the DB Editor's Calendar, the Play question about a career whose
//! track is off, and any page that shows a track: a pill, a flag, a track photo, a mini round card.

use std::sync::Arc;

use gpui_kit::assets::IconName;
use gpui_kit::component::{Icon, h_flex, v_flex};
use gpui_kit::*;
use swofty_i18n::trf;

use super::scale::px;
use super::theme::Palette;

/// A small chip: `text` on a filled pill.
pub(crate) fn pill(text: String, colour: Hsla, p: Palette) -> Div {
    div()
        .px(px(6.))
        .py(px(1.))
        .rounded(px(4.))
        .bg(colour.opacity(0.9))
        .text_size(px(10.))
        .font_weight(FontWeight::SEMIBOLD)
        .text_color(p.on_accent)
        .child(text)
}

/// A country flag of width `w`.
pub(crate) fn flag_box(flag: Option<Arc<Image>>, w: f32, p: Palette) -> Div {
    div()
        .w(px(w))
        .h(px(w * 2. / 3.))
        .flex_shrink_0()
        .rounded(px(2.))
        .overflow_hidden()
        .bg(p.hover)
        .children(flag.map(|f| img(f).size_full().object_fit(ObjectFit::Cover)))
}

/// A track's photo filling its width, `h` tall, or a flag icon when there is none.
pub(crate) fn photo_box(photo: Option<Arc<Image>>, h: f32, p: Palette) -> Div {
    div()
        .w_full()
        .h(px(h))
        .flex_shrink_0()
        .overflow_hidden()
        .bg(p.hover)
        .flex()
        .items_center()
        .justify_center()
        .child(match photo {
            Some(photo) => img(photo)
                .size_full()
                .object_fit(ObjectFit::Cover)
                .into_any_element(),
            None => Icon::new(IconName::Flag)
                .size(px(22.))
                .text_color(p.text_placeholder)
                .into_any_element(),
        })
}

/// A small rounded picture `w` by `h`.
pub(crate) fn thumb(photo: Option<Arc<Image>>, w: f32, h: f32, p: Palette) -> Div {
    div()
        .w(px(w))
        .h(px(h))
        .flex_shrink_0()
        .rounded(px(6.))
        .overflow_hidden()
        .child(photo_box(photo, h, p))
}

/// A mini round card: the track's picture with an optional badge over it, its round (or `when` in words when there
/// is no round) and its name.
pub(crate) fn track_tile(
    name: &str,
    photo: Option<Arc<Image>>,
    round: Option<i64>,
    when: &str,
    badge: Option<(&str, Hsla)>,
    p: Palette,
) -> Div {
    h_flex()
        .gap(px(10.))
        .items_center()
        .p(px(8.))
        .flex_1()
        .min_w_0()
        .rounded(px(8.))
        .border_1()
        .border_color(p.border_variant)
        .bg(p.background)
        .child(div().relative().child(thumb(photo, 72., 44., p)).children(
            badge.map(|(text, colour)| {
                div()
                    .absolute()
                    .top(px(3.))
                    .left(px(3.))
                    .child(pill(text.to_owned(), colour, p))
            }),
        ))
        .child(
            v_flex()
                .min_w_0()
                .child(
                    div()
                        .text_size(px(11.))
                        .text_color(p.text_placeholder)
                        .child(match round {
                            Some(r) => trf!("Round {round}", round = r),
                            None => when.to_owned(),
                        }),
                )
                .child(
                    div()
                        .text_size(px(13.))
                        .font_weight(FontWeight::MEDIUM)
                        .truncate()
                        .child(name.to_owned()),
                ),
        )
}

/// `before` an arrow and `after`, side by side.
pub(crate) fn before_after(before: Div, after: Div, p: Palette) -> Div {
    h_flex()
        .gap(px(10.))
        .items_center()
        .child(before)
        .child(
            Icon::new(IconName::ArrowRight)
                .size(px(18.))
                .flex_shrink_0()
                .text_color(p.text_muted),
        )
        .child(after)
}
