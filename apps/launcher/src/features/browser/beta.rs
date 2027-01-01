//! Discover's In Beta Testing row: the addons Supporter+ members can test before they come out.

use gpui_kit::assets::IconName;
use gpui_kit::component::{h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::game::GameId;
use swofty_core::online::server::support::{Preview, format_date};
use swofty_i18n::{tr, trf};

use super::featured::{arrows, rail_card};
use super::tiles::colored_head;
use super::*;
use crate::features::store::{PLUS_NAME, web_link};
use crate::shell::{Page, Shell};
use crate::ui::kit::{Btn, Look};
use crate::ui::scale::{font_px, line_px, px};
use crate::ui::theme::Palette;

const ID: &str = "browser-row-beta";

/// The previews of `game`'s addons, in the order the server sent them.
fn of_game(previews: &[Preview], game: GameId) -> impl Iterator<Item = &Preview> {
    previews.iter().filter(move |x| x.game_id() == Some(game))
}

/// Whether Discover carries the row. A catalog that is empty, loading or out of reach shows its own view with
/// Retry instead, as a search or a filter shows only what it found.
fn carries(listed: usize, searching: bool, narrowed: bool, previews: bool) -> bool {
    listed > 0 && !searching && !narrowed && previews
}

/// Where a card leads: anyone but a Supporter+ to the Donate page, a Supporter+ to the post in Discord.
#[derive(Debug, PartialEq, Eq)]
enum Way {
    Donate,
    Discord(String),
    Nowhere,
}

fn way(plus: bool, link: Option<&str>) -> Way {
    match plus {
        false => Way::Donate,
        true => web_link(link).map_or(Way::Nowhere, Way::Discord),
    }
}

/// A card's highlights, else its summary.
fn about(x: &Preview) -> Option<String> {
    let highlights: Vec<&str> = x
        .highlights
        .iter()
        .map(|h| h.trim())
        .filter(|h| !h.is_empty())
        .take(3)
        .collect();
    match highlights.is_empty() {
        false => Some(highlights.join(" · ")),
        true => Some(x.summary.trim().to_owned()).filter(|s| !s.is_empty()),
    }
}

impl Shell {
    /// Whether Discover shows the row: on a home without a search or filters, when the game has previews.
    pub(super) fn beta_here(&self, searching: bool) -> bool {
        let b = &self.browser;
        let narrowed =
            !b.landing || b.section.is_some() || b.tab.is_some() || !b.facets.is_empty() || b.hide_code;
        let previews = of_game(&self.store_page.previews, b.game).next().is_some();
        carries(b.addons.len(), searching, narrowed, previews)
    }

    pub(super) fn beta_row(&mut self, width: f32, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let plus = self.store_page.plus();
        let rail = self.browser.beta_rail.clone();
        let card_w = rail_card(width);
        let cards = h_flex().items_stretch().gap(px(GAP)).children(
            of_game(&self.store_page.previews, self.browser.game)
                .enumerate()
                .map(|(i, x)| self.beta_card(i, x, plus, card_w, p, cx)),
        );
        let lilac: Hsla = rgb(PLUS_NAME).into();
        let donate = (way(plus, None) == Way::Donate).then(|| {
            Btn::new("browser-beta-donate", tr("Go to Donate"), p)
                .small()
                .look(Look::Tint(lilac.opacity(0.16), lilac))
                .on_click(cx.listener(|this, _, _, cx| this.open_page(Page::Store, cx)))
        });
        let end = h_flex()
            .flex_shrink_0()
            .gap(px(14.))
            .items_center()
            .children(donate)
            .child(arrows(ID, &rail, p, cx));
        v_flex()
            .w(px(width - 1.))
            .flex_shrink_0()
            .pb(px(GAP))
            .child(colored_head(
                tr("In Beta Testing (Supporter+)"),
                Some(lilac),
                None,
                Some(end.into_any_element()),
            ))
            .child(rail.row(ID, cards, f32::from(px(card_w + GAP)), cx))
            .into_any_element()
    }

    fn beta_card(
        &self,
        i: usize,
        x: &Preview,
        plus: bool,
        width: f32,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> AnyElement {
        let author = x.author.as_deref().map(str::trim).filter(|a| !a.is_empty());
        let posted = x.posted.map(|at| format_date(&serde_json::Value::from(at)));
        let (to_donate, link) = match way(plus, x.link.as_deref()) {
            Way::Donate => (true, None),
            Way::Discord(url) => (false, Some(url)),
            Way::Nowhere => (false, None),
        };
        let link = link.map(|url| {
            Btn::new(
                SharedString::from(format!("browser-beta-link-{i}")),
                tr("View in Discord"),
                p,
            )
            .small()
            .icon(IconName::MessageCircle)
            .on_click(move |_, _, cx| cx.open_url(&url))
        });
        v_flex()
            .id(SharedString::from(format!("browser-beta-{i}")))
            .w(px(width))
            .min_h(px(236.))
            .flex_none()
            .p(px(16.))
            .gap(px(10.))
            .rounded(px(12.))
            .bg(p.surface)
            .when(to_donate, |d| {
                d.cursor_pointer()
                    .hover(move |s| s.bg(p.hover))
                    .on_click(cx.listener(|this, _, _, cx| this.open_page(Page::Store, cx)))
            })
            .child(
                h_flex()
                    .gap(px(11.))
                    .items_start()
                    .child(self.preview_icon(x, 48., p))
                    .child(
                        v_flex()
                            .flex_1()
                            .min_w_0()
                            .gap(px(3.))
                            .child(
                                div()
                                    .text_size(font_px(16.))
                                    .font_weight(FontWeight::SEMIBOLD)
                                    .line_height(line_px(21.))
                                    .text_color(p.text)
                                    .line_clamp(2)
                                    .text_ellipsis()
                                    .child(x.title.clone()),
                            )
                            .children(author.map(|a| {
                                div()
                                    .text_size(font_px(13.5))
                                    .text_color(p.text_muted)
                                    .truncate()
                                    .child(trf!("by {name}", name = a))
                            })),
                    ),
            )
            .children(about(x).map(|line| {
                div()
                    .text_size(font_px(14.))
                    .line_height(line_px(21.))
                    .text_color(p.text_muted)
                    .line_clamp(3)
                    .text_ellipsis()
                    .child(line)
            }))
            .child(div().flex_1().min_h(px(4.)))
            .child(
                h_flex()
                    .flex_wrap()
                    .gap(px(10.))
                    .items_center()
                    .justify_between()
                    .min_h(px(32.))
                    .child(
                        div()
                            .text_size(font_px(13.))
                            .text_color(p.text_placeholder)
                            .children(posted.map(|date| trf!("posted {date}", date = date))),
                    )
                    .children(link.map(|link| div().ml_auto().child(link))),
            )
            .into_any_element()
    }
}

#[cfg(test)]
mod tests {
    use super::{GameId, Preview, Way, about, carries, of_game, way};

    fn preview(json: serde_json::Value) -> Preview {
        serde_json::from_value(json).unwrap()
    }

    #[test]
    fn a_game_shows_its_own_previews_and_one_without_a_game_is_f1_25() {
        let all = [
            preview(serde_json::json!({ "id": "old" })),
            preview(serde_json::json!({ "id": "oc", "game": "overcooked_2" })),
            preview(serde_json::json!({ "id": "f1m", "game": "f1_manager_24" })),
            preview(serde_json::json!({ "id": "new", "game": "f1_25" })),
        ];
        let ids = |game: &str| -> Vec<&str> {
            of_game(&all, GameId::parse(game).unwrap())
                .map(|x| x.id.as_str())
                .collect()
        };
        assert_eq!(ids("f1_25"), ["old", "new"]);
        assert_eq!(ids("overcooked_2"), ["oc"]);
        assert_eq!(ids("f1_manager_24"), ["f1m"]);
    }

    #[test]
    fn an_empty_or_unreachable_catalog_keeps_its_own_view() {
        assert!(!carries(0, false, false, true));
        assert!(carries(3, false, false, true));
        assert!(!carries(3, true, false, true));
        assert!(!carries(3, false, true, true));
        assert!(!carries(3, false, false, false));
    }

    #[test]
    fn a_member_is_led_to_discord_and_anyone_else_to_donate() {
        let post = Some("https://discord.com/channels/1/2/3");
        assert_eq!(way(false, post), Way::Donate);
        assert_eq!(way(false, None), Way::Donate);
        assert_eq!(
            way(true, post),
            Way::Discord("https://discord.com/channels/1/2/3".to_owned())
        );
        assert_eq!(way(true, Some("file:///c:/x.exe")), Way::Nowhere);
        assert_eq!(way(true, None), Way::Nowhere);
    }

    #[test]
    fn a_card_says_its_highlights_else_its_summary() {
        let both = preview(serde_json::json!({ "summary": "Early", "highlights": ["KERS", " ", "HUD"] }));
        assert_eq!(about(&both).as_deref(), Some("KERS · HUD"));
        let summary = preview(serde_json::json!({ "summary": " Early " }));
        assert_eq!(about(&summary).as_deref(), Some("Early"));
        assert_eq!(about(&preview(serde_json::json!({}))), None);
    }
}
