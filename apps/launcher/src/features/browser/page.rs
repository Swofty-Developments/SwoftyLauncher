use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::input::Input;
use gpui_kit::component::{Disableable, Icon, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_i18n::tr;

use super::Browser;
use super::authors::View;
use crate::features::ads::Unit;
use crate::shell::Shell;
use crate::ui::PageHeader;
use crate::ui::scale::{Hit, px};
use crate::ui::theme::Palette;

/// The widest the search field in Discover's header grows.
const SEARCH_W: f32 = 560.;
/// How far the top bar's sub-row reaches down over the top of the page.
const SUB_ROW_OVERLAP: f32 = 20.;
/// The narrowest page that names the star sync beside its icon.
const STARS_TEXT_MIN: f32 = 1400.;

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
        let filters_open = grid && self.browser.filters_open;
        v_flex()
            .size_full()
            .children(band.map(|band| div().pt(px(SUB_ROW_OVERLAP)).child(band)))
            .child(
                v_flex()
                    .flex_1()
                    .min_h_0()
                    .relative()
                    .child(self.discover_header(grid, p, cx))
                    .when(grid, |d| d.children(self.active_filters(p, cx)))
                    .children(self.trouble_banner(p, cx))
                    .children(back)
                    .child(content)
                    .when(self.browser.activity_open, |d| {
                        d.child(self.activity_panel(p, cx))
                    })
                    .when(filters_open, |d| d.child(self.filters_popover(p, cx))),
            )
            .into_any_element()
    }

    /// Discover's title row: the title and count on the left, the search centred, and the filters and icon
    /// buttons on the right. Only All addons searches and filters.
    fn discover_header(&self, grid: bool, p: Palette, cx: &mut Context<Self>) -> PageHeader {
        let search = grid.then(|| {
            div().flex_1().max_w(px(SEARCH_W)).min_w(px(180.)).child(
                Input::new(&self.browser.search).cleanable(true).prefix(
                    Icon::new(IconName::Search)
                        .size(px(14.))
                        .text_color(p.text_placeholder),
                ),
            )
        });
        let icon = |id: &'static str, icon: IconName, tip: &'static str, on: bool| {
            Button::new(id)
                .map(|b| if on { b.outline() } else { b.ghost() })
                .tap_sm()
                .icon(icon)
                .tooltip(tip)
        };
        let actions = h_flex()
            .gap(px(6.))
            .when(grid, |d| d.child(self.filters_button(p, cx)))
            .child(self.stars_status(self.layout.content_width >= STARS_TEXT_MIN, p, cx))
            .child(
                icon(
                    "browser-creators",
                    IconName::Users,
                    tr("Creators"),
                    *self.browser.trail.view() == View::Creators,
                )
                .on_click(cx.listener(|this, _, _, cx| this.browse_creators(cx))),
            )
            .child(
                icon(
                    "browser-activity",
                    IconName::Activity,
                    tr("Activity"),
                    self.browser.activity_open,
                )
                .on_click(cx.listener(|this, _, _, cx| {
                    this.browser.activity_open = !this.browser.activity_open;
                    cx.notify();
                })),
            )
            .child(
                icon("browser-refresh", IconName::RefreshCw, tr("Refresh"), false)
                    .loading(self.browser.feed.fetching)
                    .disabled(self.browser.feed.fetching)
                    .on_click(cx.listener(|this, _, _, cx| Browser::fetch_catalog(this, cx))),
            );
        self.header(tr("Discover"), self.browser.subtitle(), actions, p)
            .middle(search)
    }
}
