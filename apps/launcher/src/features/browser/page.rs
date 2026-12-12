use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::v_flex;
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_i18n::tr;

use super::Browser;
use super::authors::View;
use crate::features::ads::Unit;
use crate::shell::Shell;
use crate::ui::scale::{Hit, px};
use crate::ui::theme::Palette;
use crate::ui::tokens::space::GUTTER;

/// The widest the search field in Discover's header grows.
const SEARCH_W: f32 = 680.;
/// The narrowest the search field gets beside the title.
const SEARCH_MIN: f32 = 420.;
/// Content narrower than this puts the search on its own row under the title.
const SEARCH_ROW_MIN: f32 = 1240.;
/// How far the top bar's sub-row reaches down over the top of the page.
const SUB_ROW_OVERLAP: f32 = 20.;

impl Shell {
    pub(crate) fn browser_page(&mut self, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let rooms = self
            .account
            .session
            .as_ref()
            .filter(|s| s.coop)
            .map(|s| s.token.as_str());
        if self.browser.follow_rooms(rooms) || self.browser.stale() {
            Browser::fetch_catalog(self, cx);
        }
        if !self.coop_shown() {
            self.browser.facets.remove(&super::Facet::Coop);
        }
        let page = match self.browser.trail.view().clone() {
            View::Addon(id) if self.browser.find(&id).is_some() => Some(self.browser_detail(&id, p, cx)),
            View::Author(id) => Some(self.author_page(&id, p, cx)),
            View::Creators => Some(self.creators_page(p, cx)),
            _ => None,
        };
        let grid = page.is_none();
        let (band, back, content) = match page {
            Some(page) => (None, Some(self.back_bar(p, cx)), page),
            None => (
                self.ad_band(Unit::Discover, self.layout.content_width, p),
                None,
                self.browser_grid(p, cx),
            ),
        };
        let banded = band.is_some();
        let header = self.discover_header(grid, p, cx);
        let filters = grid.then(|| self.filter_row(p, cx));
        v_flex()
            .size_full()
            .children(band.map(|band| div().pt(px(SUB_ROW_OVERLAP)).child(band)))
            .child(
                v_flex()
                    .flex_1()
                    .min_h_0()
                    .relative()
                    .when(grid && !banded, |d| d.pt(px(SUB_ROW_OVERLAP)))
                    .child(header)
                    .children(filters)
                    .children(back)
                    .child(content)
                    .when(self.browser.activity_open, |d| {
                        d.child(self.activity_panel(p, cx))
                    }),
            )
            .into_any_element()
    }

    /// The count line under the title: how many addons the filters show while any are on.
    fn discover_count(&self) -> String {
        let b = &self.browser;
        let shown = b.grid_cache.as_ref().and_then(|cache| {
            let filtering = !cache.query.is_empty() || !b.facets.is_empty() || b.tab.is_some() || b.hide_code;
            filtering.then_some(cache.shown.len())
        });
        b.subtitle(shown)
    }

    /// Discover's title row: the title and count on the left, the search centred and Creators on the right. On a
    /// narrow page the search takes its own row under them. Only All addons searches.
    fn discover_header(&mut self, grid: bool, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let creators = Button::new("browser-creators")
            .map(|b| {
                if *self.browser.trail.view() == View::Creators {
                    b.outline()
                } else {
                    b.ghost()
                }
            })
            .tap_sm()
            .icon(IconName::Users)
            .label(tr("Creators"))
            .on_click(cx.listener(|this, _, _, cx| this.browse_creators(cx)));
        let count = self.discover_count();
        let header = self.header(tr("Discover"), count, creators, p);
        if !grid {
            return header.into_any_element();
        }
        let search = self.discover_search(p, cx);
        if self.layout.content_width >= SEARCH_ROW_MIN {
            return header
                .middle(Some(
                    div()
                        .w(px(SEARCH_W))
                        .flex_shrink(1.)
                        .min_w(px(SEARCH_MIN))
                        .child(search),
                ))
                .into_any_element();
        }
        v_flex()
            .flex_shrink_0()
            .child(header)
            .child(div().px(px(GUTTER)).pb(px(12.)).child(search))
            .into_any_element()
    }
}
