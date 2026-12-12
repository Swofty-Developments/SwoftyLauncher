//! A person's round avatar with their presence dot, as every social list draws it.

use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::social::{Status, UserCard};

use crate::shell::Shell;
use crate::ui::scale::px;
use crate::ui::theme::Palette;

/// The colour of someone's accent (`#8b7fd6`), when it reads as one.
pub(crate) fn accent(user: &UserCard) -> Option<Hsla> {
    let hex = user.accent.as_deref()?.strip_prefix('#')?;
    (hex.len() == 6)
        .then(|| u32::from_str_radix(hex, 16).ok())
        .flatten()
        .map(|v| rgb(v).into())
}

/// The dot for a status: green online, amber away, red busy, grey offline.
pub(crate) fn dot_color(status: Status, p: Palette) -> Hsla {
    match status {
        Status::Online => p.success,
        Status::Away => p.warning,
        Status::Dnd => p.error,
        Status::Invisible | Status::Offline => p.text_placeholder,
    }
}

impl Shell {
    /// `user`'s picture, else the first letter of their name on their accent colour.
    pub(crate) fn social_face(&self, user: &UserCard, size: f32, p: Palette) -> Div {
        let image = user.avatar.as_deref().and_then(|u| self.fetched_image(u));
        let face = div()
            .size(px(size))
            .flex_shrink_0()
            .rounded_full()
            .overflow_hidden();
        match image {
            Some(image) => face.child(img(image).size_full().rounded_full()),
            None => {
                let c = accent(user).unwrap_or(crate::ui::face_color(&user.id, p));
                let name = if user.name.is_empty() {
                    &user.handle
                } else {
                    &user.name
                };
                let letter: String = name.trim().chars().take(1).flat_map(char::to_uppercase).collect();
                face.flex()
                    .items_center()
                    .justify_center()
                    .bg(c)
                    .text_color(hsla(0., 0., 1., 0.95))
                    .text_size(px(size * 0.44))
                    .font_weight(FontWeight::SEMIBOLD)
                    .child(letter)
            }
        }
    }

    /// [`Shell::social_face`] with the presence dot at its bottom right, ringed in `ring` (the colour behind it).
    pub(crate) fn social_face_dot(&self, user: &UserCard, size: f32, ring: Hsla, p: Palette) -> Div {
        let status = super::state::status_of(user);
        let dot = (size * 0.3).clamp(9., 16.);
        let border = (dot * 0.2).max(2.);
        div()
            .relative()
            .flex_shrink_0()
            .size(px(size))
            .child(self.social_face(user, size, p))
            .when(user.presence.is_some(), |d| {
                d.child(
                    div()
                        .absolute()
                        .right(px(-1.))
                        .bottom(px(-1.))
                        .size(px(dot))
                        .rounded_full()
                        .border(px(border))
                        .border_color(ring)
                        .bg(dot_color(status, p)),
                )
            })
    }
}
