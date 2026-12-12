//! Discover's landing extras: the Featured carousel and the Trending this month, Recently updated and New rows.

use std::sync::Arc;
use std::time::Duration;

use gpui_kit::assets::IconName;
use gpui_kit::component::{Icon, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::catalog::search::Query;
use swofty_core::catalog::{self, Addon};
use swofty_i18n::{tr, trf};

use super::*;
use crate::shell::{Page, Shell};
use crate::ui::format;
use crate::ui::scale::px;
use crate::ui::side_scroll;
use crate::ui::theme::Palette;

const HERO_H: f32 = 220.;
const ROTATE: Duration = Duration::from_secs(8);
const FEATURED: usize = 5;
const ROW_LEN: usize = 12;
const ROW_CARD_W: f32 = 330.;
const DOT: f32 = 8.;
/// Where across the carousel its picture starts, under a fade from the text side.
const PICTURE_FROM: f32 = 0.38;

/// A sideways row of addons on Discover's landing.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Strip {
    Trending,
    Updated,
    New,
}

impl Strip {
    pub(super) const ALL: [Strip; 3] = [Self::Trending, Self::Updated, Self::New];

    fn title(self) -> &'static str {
        match self {
            Self::Trending => tr("Trending this month"),
            Self::Updated => tr("Recently updated"),
            Self::New => tr("New"),
        }
    }

    fn id(self) -> &'static str {
        match self {
            Self::Trending => "browser-row-trending",
            Self::Updated => "browser-row-updated",
            Self::New => "browser-row-new",
        }
    }

    fn slot(self) -> usize {
        self as usize
    }
}

/// Up to `n` of `shown`, the indices into `addons` Discover lists, highest `key` first and then by name.
fn top_by<K: Ord>(addons: &[Addon], shown: &[usize], n: usize, key: impl Fn(&Addon) -> K) -> Vec<usize> {
    let mut picked: Vec<usize> = shown.iter().copied().filter(|&i| i < addons.len()).collect();
    picked.sort_by(|&a, &b| {
        key(&addons[b])
            .cmp(&key(&addons[a]))
            .then_with(|| addons[a].name.to_lowercase().cmp(&addons[b].name.to_lowercase()))
    });
    picked.truncate(n);
    picked
}

/// The Featured carousel's addons: the most downloaded in the last 30 days.
pub(super) fn featured(addons: &[Addon], shown: &[usize]) -> Vec<usize> {
    let mut picked = top_by(addons, shown, FEATURED, |a| a.downloads_30d);
    picked.retain(|&i| addons[i].downloads_30d > 0);
    picked
}

/// The addons of the row `strip`. Trending starts after the ones the carousel shows.
pub(super) fn strip(addons: &[Addon], shown: &[usize], strip: Strip) -> Vec<usize> {
    match strip {
        Strip::Trending => {
            let mut picked = top_by(addons, shown, FEATURED + ROW_LEN, |a| a.downloads_30d);
            picked.retain(|&i| addons[i].downloads_30d > 0);
            picked.into_iter().skip(FEATURED).collect()
        }
        Strip::Updated => top_by(addons, shown, ROW_LEN, |a| a.updated_at.clone()),
        Strip::New => top_by(addons, shown, ROW_LEN, |a| a.created_at.clone()),
    }
}

impl Shell {
    fn landing_shown(&self) -> Arc<[usize]> {
        self.browser
            .grid_cache
            .as_ref()
            .map_or_else(|| Arc::from(Vec::new()), |c| c.shown.clone())
    }

    /// Loads the carousel's pictures and starts it turning, once.
    fn start_featured(&mut self, picks: &[usize], cx: &mut Context<Self>) {
        if self.browser.featured_started {
            return;
        }
        self.browser.featured_started = true;
        for &i in picks {
            if let Some(a) = self.browser.addons.get(i).cloned() {
                Browser::load_media(self, &a, cx);
            }
        }
        cx.spawn(async move |this, cx| {
            loop {
                cx.background_executor().timer(ROTATE).await;
                let alive = this.update(cx, |s, cx| {
                    let b = &s.browser;
                    if !b.featured_hover && !cx.reduce_motion() && s.navigation.page == Page::Browser {
                        s.browser.featured_pick = s.browser.featured_pick.wrapping_add(1);
                        cx.notify();
                    }
                });
                if alive.is_err() {
                    break;
                }
            }
        })
        .detach();
    }

    /// The Featured carousel across the top of Discover's landing.
    pub(super) fn featured_hero(&mut self, width: f32, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let shown = self.landing_shown();
        let picks = featured(&self.browser.addons, &shown);
        if picks.is_empty() {
            return div().into_any_element();
        }
        self.start_featured(&picks, cx);
        let at = self.browser.featured_pick % picks.len();
        let Some(a) = self.browser.addons.get(picks[at]) else {
            return div().into_any_element();
        };
        let registry = catalog::base_url();
        let picture = a
            .media
            .iter()
            .find_map(|m| self.browser.media.get(m.preview(&registry)?))
            .cloned();
        let id = a.id.clone();
        let open = cx.listener(move |this, _: &ClickEvent, window, cx| this.open_details(&id, window, cx));
        let stat = |icon: IconName, text: String| {
            h_flex()
                .gap(px(5.))
                .items_center()
                .child(Icon::new(icon).size(px(13.)))
                .child(text)
        };
        let comments = self.browser.comments.count_for(a);
        let stats = h_flex()
            .gap(px(16.))
            .items_center()
            .text_size(px(12.))
            .text_color(p.text_muted)
            .child(stat(IconName::Download, format::compact(a.downloads)))
            .child(stat(IconName::Star, format::compact(self.browser.stars_of(a))))
            .when(comments > 0, |d| {
                d.child(stat(
                    IconName::MessageCircle,
                    format::compact(u64::from(comments)),
                ))
            })
            .child(div().child(trf!(
                "{count} this month",
                count = format::compact(a.downloads_30d)
            )));
        let text = v_flex()
            .flex_1()
            .min_w_0()
            .max_w(px(640.))
            .gap(px(6.))
            .child(
                div()
                    .text_size(px(11.))
                    .font_weight(FontWeight::BOLD)
                    .text_color(p.accent)
                    .child(tr("FEATURED")),
            )
            .child(
                div()
                    .id("browser-featured-name")
                    .text_size(px(24.))
                    .line_height(px(30.))
                    .font_weight(FontWeight::BOLD)
                    .text_color(p.text)
                    .truncate()
                    .cursor_pointer()
                    .hover(|s| s.underline())
                    .child(a.name.clone())
                    .on_click(open),
            )
            .child(self.byline(a, "browser-featured-by".into(), 13., p, cx))
            .child(
                div()
                    .text_size(px(13.))
                    .line_height(px(19.))
                    .text_color(p.text.opacity(0.84))
                    .line_clamp(2)
                    .child(a.summary.clone()),
            )
            .child(stats);
        let dots = h_flex()
            .absolute()
            .bottom(px(12.))
            .right(px(16.))
            .px(px(8.))
            .py(px(6.))
            .gap(px(6.))
            .rounded_full()
            .bg(black().opacity(0.5))
            .children((0..picks.len()).map(|i| {
                div()
                    .id(("browser-featured-dot", i))
                    .size(px(DOT))
                    .rounded_full()
                    .bg(if i == at { p.accent } else { white().opacity(0.45) })
                    .cursor_pointer()
                    .on_click(cx.listener(move |this, _, _, cx| {
                        this.browser.featured_pick = i;
                        cx.notify();
                    }))
            }));
        let fade = linear_gradient(
            90.,
            linear_color_stop(p.surface, PICTURE_FROM),
            linear_color_stop(p.surface.opacity(0.2), 0.85),
        );
        let hero = div()
            .id("browser-featured")
            .relative()
            .w(px(width - 1.))
            .h(px(HERO_H))
            .flex_shrink_0()
            .rounded(px(12.))
            .overflow_hidden()
            .border_1()
            .border_color(p.border)
            .bg(p.surface.blend(p.accent.opacity(0.12)))
            .on_hover(cx.listener(|this, on: &bool, _, _| this.browser.featured_hover = *on))
            .children(picture.map(|picture| {
                div()
                    .absolute()
                    .top_0()
                    .bottom_0()
                    .right_0()
                    .w(relative(1. - PICTURE_FROM))
                    .child(img(picture).size_full().object_fit(ObjectFit::Cover))
            }))
            .child(div().absolute().inset_0().bg(fade))
            .child(
                h_flex()
                    .absolute()
                    .inset_0()
                    .px(px(28.))
                    .gap(px(20.))
                    .items_center()
                    .child(self.catalog_icon(a, 88., p))
                    .child(text)
                    .child(div().flex_1())
                    .child(div().flex_shrink_0().child(self.offer_button(
                        a,
                        "browser-featured-offer".into(),
                        cx,
                    ))),
            )
            .when(picks.len() > 1, |d| d.child(dots));
        div().pb(px(GAP + 8.)).child(hero).into_any_element()
    }

    /// The row `strip` on Discover's landing: its title, then its addons scrolling sideways.
    pub(super) fn landing_strip(
        &self,
        strip: Strip,
        width: f32,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> AnyElement {
        let shown = self.landing_shown();
        let picks = self::strip(&self.browser.addons, &shown, strip);
        if picks.is_empty() {
            return div().into_any_element();
        }
        let query = Query::default();
        let row = h_flex()
            .id(strip.id())
            .w_full()
            .items_stretch()
            .gap(px(GAP))
            .overflow_x_scroll()
            .restrict_scroll_to_axis()
            .children(picks.iter().filter_map(|&i| {
                let a = self.browser.addons.get(i)?;
                Some(
                    div()
                        .flex_shrink_0()
                        .w(px(ROW_CARD_W))
                        .flex()
                        .child(self.browser_card(a, &query, ROW_CARD_W, p, cx)),
                )
            }));
        v_flex()
            .w(px(width - 1.))
            .flex_shrink_0()
            .pb(px(GAP + 6.))
            .gap(px(10.))
            .child(
                div()
                    .text_size(px(15.))
                    .font_weight(FontWeight::SEMIBOLD)
                    .child(strip.title()),
            )
            .child(side_scroll(
                strip.id(),
                row,
                &self.browser.strips[strip.slot()],
                p,
                cx,
            ))
            .into_any_element()
    }
}
