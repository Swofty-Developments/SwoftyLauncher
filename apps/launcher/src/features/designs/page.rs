//! The Car Designs page under Discover: the search, the filters and sort, the pictures in a grid with paging, and
//! a design's own page with what it holds, its description and its actions.

use gpui_kit::assets::IconName;
use gpui_kit::component::button::Button;
use gpui_kit::component::input::Input;
use gpui_kit::component::menu::{DropdownMenu, PopupMenuItem};
use gpui_kit::component::{Disableable, Icon, h_flex, v_flex};
use std::sync::Arc;

use gpui_kit::*;
use swofty_core::games::f1_25::designs::{Design, Kind, Sort};
use swofty_i18n::{tr, trf, trn};

use super::jobs::CarDesigner;
use super::{Hand, kind_counts, kind_label, seasons_of, sort_label};
use crate::shell::notices::Notify;
use crate::shell::{Page, Shell};
use crate::ui::facet::{FILTERS_W, facet_row};
use crate::ui::kit::{Btn, DisplayText};
use crate::ui::label;
use crate::ui::scale::{Hit, font_px, px};
use crate::ui::theme::Palette;
use crate::ui::tokens::space::GUTTER;

const CARD_W: f32 = 300.;
const GAP: f32 = 18.;

/// How many design cards fit in `width`, at most `most`, and how wide each one is.
pub(super) fn card_fit(width: f32, most: usize) -> (usize, f32) {
    let columns = (((width + GAP) / (CARD_W + GAP)).floor().max(1.) as usize).clamp(1, most.max(1));
    let card_w = ((width - GAP * (columns - 1) as f32) / columns as f32).floor() - 1.;
    (columns, card_w)
}

impl Shell {
    pub(crate) fn car_designs_page(&mut self, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let open = self
            .designs
            .open
            .clone()
            .filter(|id| self.designs.design(id).is_some());
        if let Some(id) = open {
            return self.design_detail(&id, p, cx);
        }
        let side = self.discover_side_shown().then(|| self.discover_side(p, cx));
        let body = self.design_browse(p, cx);
        let make = Btn::new("designs-make", tr("Make your own"), p)
            .go()
            .height(52.)
            .full_width()
            .icon(IconName::PencilRuler)
            .on_click(cx.listener(|this, _, window, cx| this.make_own_design(window, cx)));
        let heading = h_flex()
            .flex_shrink_0()
            .px(px(GUTTER))
            .pt(px(18.))
            .pb(px(14.))
            .gap(px(16.))
            .items_center()
            .child(
                div()
                    .flex_1()
                    .min_w_0()
                    .child(div().display_bold(34.).child(tr("Car designs")))
                    .child(
                        div()
                            .text_size(font_px(13.))
                            .text_color(p.text_muted)
                            .child(tr("Liveries, parts and setups players made in Car Designer")),
                    ),
            )
            .child(div().w(px(220.)).flex_shrink_0().child(make));
        h_flex()
            .size_full()
            .items_stretch()
            .children(side)
            .child(
                v_flex()
                    .flex_1()
                    .min_w_0()
                    .h_full()
                    .child(heading)
                    .child(div().flex_1().min_h_0().child(body)),
            )
            .into_any_element()
    }

    /// The button that makes a design of the player's own: the Design tab when Car Designer is on, else the
    /// question whether to turn it on or install it.
    pub(crate) fn make_own_design(&mut self, window: &mut Window, cx: &mut Context<Self>) {
        match self.car_designer() {
            CarDesigner::Ready(_) => self.open_page(Page::Design(0), cx),
            CarDesigner::Off => self.ask_car_designer(Hand::Edit, true, window, cx),
            CarDesigner::Missing => self.ask_car_designer(Hand::Edit, false, window, cx),
            CarDesigner::NoSection => window.notify(
                crate::shell::notices::Notification::error(tr(
                    "Car Designer has no design section in this version",
                )),
                cx,
            ),
            CarDesigner::Unlisted => window.notify(
                crate::shell::notices::Notification::info(tr("Car Designer isn't out yet")),
                cx,
            ),
        }
    }

    fn design_browse(&mut self, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let list = self.designs.list.clone();
        let counts = kind_counts(&list);
        let filters = self.design_filters(&counts, &list, p, cx);
        let count = trn(self.designs.total as usize, "{count} design", "{count} designs");
        let bar = h_flex()
            .pb(px(14.))
            .gap(px(12.))
            .flex_shrink_0()
            .items_center()
            .child(
                div()
                    .flex_1()
                    .min_w_0()
                    .text_size(font_px(12.))
                    .text_color(p.text_placeholder)
                    .child(count),
            )
            .child(self.design_sort(cx));
        let body = if list.is_empty() {
            self.design_empty(p, cx)
        } else {
            let width = self.discover_width() - 2. * GUTTER - FILTERS_W - 20.;
            let (columns, card_w) = card_fit(width, usize::MAX);
            let rows: Vec<AnyElement> = list
                .chunks(columns.max(1))
                .map(|row| {
                    h_flex()
                        .gap(px(GAP))
                        .items_start()
                        .children(row.iter().map(|d| self.design_card(d, card_w, p, cx)))
                        .into_any_element()
                })
                .collect();
            let more = self.designs.more().then(|| {
                h_flex().pt(px(12.)).justify_center().child(
                    Button::new("designs-more")
                        .outline()
                        .tap_sm()
                        .label(if self.designs.fetching {
                            tr("Loading…")
                        } else {
                            tr("Load more")
                        })
                        .disabled(self.designs.fetching)
                        .on_click(cx.listener(|this, _, _, cx| this.fetch_designs(false, cx))),
                )
            });
            self.designs
                .smooth
                .area(
                    "designs-scroll",
                    v_flex()
                        .id("designs-cards")
                        .pb(px(24.))
                        .gap(px(GAP))
                        .children(rows)
                        .children(more),
                    &self.designs.scroll,
                    cx,
                )
                .into_any_element()
        };
        let trouble = self.designs.trouble.clone().map(|why| {
            crate::ui::offline_banner(
                tr("Couldn't reach the designs server"),
                why,
                Button::new("designs-retry")
                    .outline()
                    .tap_sm()
                    .icon(IconName::RefreshCw)
                    .label(tr("Retry"))
                    .loading(self.designs.fetching)
                    .disabled(self.designs.fetching)
                    .on_click(cx.listener(|this, _, _, cx| this.fetch_designs(true, cx))),
                p,
            )
        });
        v_flex()
            .size_full()
            .children(trouble)
            .child(self.browser_columns(filters, bar, None, body))
            .into_any_element()
    }

    fn design_filters(
        &self,
        counts: &[(Kind, usize)],
        list: &[Design],
        p: Palette,
        cx: &mut Context<Self>,
    ) -> Div {
        let kinds: Vec<AnyElement> = counts
            .iter()
            .map(|(k, n)| {
                let k = *k;
                facet_row(
                    SharedString::from(format!("designs-kind-{}", k.param())),
                    self.designs.kind == Some(k),
                    kind_label(k),
                    *n,
                    p,
                )
                .on_click(cx.listener(move |this, _, _, cx| {
                    this.designs.kind = match this.designs.kind {
                        Some(on) if on == k => None,
                        _ => Some(k),
                    };
                    this.fetch_designs(true, cx);
                }))
                .into_any_element()
            })
            .collect();
        let seasons: Vec<AnyElement> = std::iter::once(None)
            .chain(seasons_of(list).into_iter().map(Some))
            .map(|season| {
                let on = self.designs.season == season;
                let held = list
                    .iter()
                    .filter(|d| season.is_none() || d.car.season == season)
                    .count();
                let text = season.clone().unwrap_or_else(|| tr("All seasons").to_owned());
                facet_row(
                    SharedString::from(format!("designs-season-{}", season.as_deref().unwrap_or("all"))),
                    on,
                    text,
                    held,
                    p,
                )
                .on_click(cx.listener(move |this, _, _, cx| {
                    this.designs.season = season.clone();
                    this.fetch_designs(true, cx);
                }))
                .into_any_element()
            })
            .collect();
        v_flex()
            .w(px(FILTERS_W))
            .flex_shrink_0()
            .h_full()
            .gap(px(16.))
            .child(
                Input::new(&self.designs.search).cleanable(true).prefix(
                    Icon::new(IconName::Search)
                        .size(px(14.))
                        .text_color(p.text_placeholder),
                ),
            )
            .child(
                v_flex()
                    .gap(px(1.))
                    .child(div().pb(px(4.)).child(label(tr("HOLDS"), p)))
                    .children(kinds),
            )
            .child(
                v_flex()
                    .gap(px(1.))
                    .child(div().pb(px(4.)).child(label(tr("SEASON"), p)))
                    .children(seasons),
            )
    }

    fn design_sort(&self, cx: &mut Context<Self>) -> impl IntoElement + use<> {
        let sort = self.designs.sort;
        let shell = cx.entity().downgrade();
        Button::new("designs-sort")
            .outline()
            .tap_sm()
            .icon(IconName::ArrowUpDown)
            .label(sort_label(sort))
            .dropdown_caret(true)
            .dropdown_menu_with_anchor(Anchor::TopRight, move |mut menu, _, _| {
                for s in Sort::ALL {
                    let shell = shell.clone();
                    menu = menu.item(PopupMenuItem::new(sort_label(s)).checked(s == sort).on_click(
                        move |_, _, cx| {
                            shell
                                .update(cx, |this, cx| {
                                    this.designs.sort = s;
                                    this.fetch_designs(true, cx);
                                })
                                .ok();
                        },
                    ));
                }
                menu
            })
    }

    fn design_empty(&self, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let text = match (
            self.designs.fetching,
            self.designs.reached,
            self.designs.search.read(cx).value().is_empty(),
        ) {
            (true, _, _) => tr("Loading car designs…").to_owned(),
            (false, false, _) => tr("The designs server can't be reached right now").to_owned(),
            (false, true, false) => tr("No car designs match your search").to_owned(),
            (false, true, true) => {
                tr("No car designs yet. Make one in Car Designer and publish it.").to_owned()
            }
        };
        div()
            .py(px(40.))
            .text_center()
            .text_size(font_px(14.))
            .text_color(p.text_muted)
            .child(text)
            .into_any_element()
    }

    /// A design's picture, name, car and who made it, with its downloads and stars as plain text.
    fn design_card(&self, d: &Design, width: f32, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let id = d.id.clone();
        let picture = self.design_picture(d, width, p);
        let car = match &d.car.season {
            Some(season) if !d.car.name.contains(season.as_str()) => {
                trf!("{car}, {season}", car = d.car.name, season = season)
            }
            _ => d.car.name.clone(),
        };
        v_flex()
            .id(SharedString::from(format!("design-card-{}", d.id)))
            .w(px(width))
            .flex_none()
            .cursor_pointer()
            .gap(px(8.))
            .on_click(cx.listener(move |this, _, _, cx| this.open_design(&id, cx)))
            .child(picture)
            .child(
                v_flex()
                    .gap(px(3.))
                    .child(
                        div()
                            .text_size(font_px(15.))
                            .font_weight(FontWeight::SEMIBOLD)
                            .truncate()
                            .child(d.name.clone()),
                    )
                    .child(
                        div()
                            .text_size(font_px(13.))
                            .text_color(p.text_muted)
                            .truncate()
                            .child(car),
                    )
                    .child(
                        div()
                            .text_size(font_px(12.))
                            .text_color(p.text_placeholder)
                            .truncate()
                            .child(trf!(
                                "by {name} · {downloads} downloads · {stars} stars",
                                name = d.by(),
                                downloads = d.downloads,
                                stars = d.stars
                            )),
                    ),
            )
            .into_any_element()
    }

    /// The picture of `d` when it is loaded.
    fn design_image(&self, d: &Design) -> Option<Arc<Image>> {
        let url = self.designs_client().thumbnail_url(d)?;
        self.designs.images.get(&url).cloned()
    }

    /// The 16:9 picture of a design: the thumbnail once loaded, else a tinted frame with the icon.
    pub(super) fn design_picture(&self, d: &Design, w: f32, p: Palette) -> Div {
        self.design_art(d, div().w(px(w)).h(px((w * 9. / 16.).floor())), p)
    }

    /// The design's picture filling `frame`, or a tinted icon until there is one.
    pub(super) fn design_art(&self, d: &Design, frame: Div, p: Palette) -> Div {
        let frame = frame
            .flex_shrink_0()
            .overflow_hidden()
            .rounded(px(8.))
            .bg(p.elevated);
        match self.design_image(d) {
            Some(image) => frame.child(img(image).size_full().object_fit(ObjectFit::Cover)),
            None => {
                let c = crate::ui::face_color(&d.id, p);
                frame
                    .flex()
                    .items_center()
                    .justify_center()
                    .bg(c.opacity(0.14))
                    .child(
                        Icon::new(IconName::PencilRuler)
                            .size(px(34.))
                            .text_color(c.opacity(0.75)),
                    )
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::{GAP, card_fit};

    #[test]
    fn cards_fill_the_row_up_to_a_limit() {
        assert_eq!(card_fit(1000., 99).0, 3);
        assert_eq!(card_fit(1000., 2).0, 2);
        assert_eq!(card_fit(100., 9).0, 1);
        let (columns, w) = card_fit(1000., 99);
        assert!(w * columns as f32 + GAP * (columns - 1) as f32 <= 1000.);
    }
}
