use gpui_kit::assets::IconName;
use gpui_kit::component::tooltip::Tooltip;
use gpui_kit::component::{Icon, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::catalog::Addon;
use swofty_core::catalog::search::Query;
use swofty_core::updates::release::current_version;
use swofty_i18n::{tr, trf, trn};

use super::sidebar::{shelf_glyph, shelf_tint};
use super::*;
use crate::shell::Shell;
use crate::ui::ProgressBar;
use crate::ui::format;
use crate::ui::kit::DisplayText;
use crate::ui::scale::px;
use crate::ui::theme::Palette;
use crate::ui::{badge, tag};

pub(super) fn card_border(failed: bool, updating: bool, p: Palette) -> Hsla {
    if failed {
        p.error.opacity(0.6)
    } else if updating {
        p.accent.opacity(0.6)
    } else {
        p.border
    }
}

fn highlighted_name(a: &Addon, query: &Query, p: Palette) -> StyledText {
    let marks: Vec<(std::ops::Range<usize>, HighlightStyle)> = query
        .marks(&a.name)
        .into_iter()
        .map(|r| {
            (
                r,
                HighlightStyle {
                    color: Some(p.accent),
                    background_color: Some(p.accent.opacity(0.12)),
                    ..HighlightStyle::default()
                },
            )
        })
        .collect();
    StyledText::new(a.name.clone()).with_highlights(marks)
}

fn stat_line(a: &Addon, comments: u32, p: Palette) -> Div {
    let figure = |icon: IconName, n: String| {
        h_flex()
            .gap(px(5.))
            .items_center()
            .child(Icon::new(icon).size(px(14.)).text_color(p.text_placeholder))
            .child(div().display_bold(22.).text_color(p.text).child(n))
    };
    let mut notes: Vec<String> = Vec::new();
    if a.downloads_30d > 0 {
        notes.push(trf!(
            "{count} this month",
            count = format::compact(a.downloads_30d)
        ));
    }
    if let Some(when) = since(&a.updated_at) {
        notes.push(trf!("Updated {when}", when = when));
    }
    v_flex()
        .flex_1()
        .min_w_0()
        .gap(px(2.))
        .child(
            h_flex()
                .gap(px(14.))
                .items_baseline()
                .child(figure(IconName::Download, format::compact(a.downloads)))
                .when(comments > 0, |d| {
                    d.child(figure(
                        IconName::MessageCircle,
                        format::compact(u64::from(comments)),
                    ))
                }),
        )
        .children(notes.into_iter().map(|n| {
            div()
                .text_size(px(13.))
                .text_color(p.text_placeholder)
                .truncate()
                .child(n)
        }))
}

fn card_note(id: String, icon: IconName, color: Hsla, text: String) -> Stateful<Div> {
    let tip = text.clone();
    h_flex()
        .id(SharedString::from(id))
        .gap(px(6.))
        .text_size(px(12.))
        .text_color(color)
        .child(Icon::new(icon).size(px(12.)))
        .child(div().flex_1().min_w_0().truncate().child(text))
        .tooltip(move |window, cx| Tooltip::new(tip.clone()).build(window, cx))
}

fn platform_tag(w: Where, p: Palette) -> impl IntoElement {
    let tested = w != Where::NotTested;
    tag(w.label(), p).when(tested, |d| {
        d.text_color(p.success)
            .bg(p.success.opacity(0.1))
            .border_color(p.success.opacity(0.35))
    })
}

pub(super) fn native_badge(id: String, p: Palette) -> Stateful<Div> {
    h_flex()
        .id(SharedString::from(id))
        .h(px(20.))
        .px(px(6.))
        .gap(px(4.))
        .flex_shrink_0()
        .rounded(px(4.))
        .bg(p.warning.opacity(0.14))
        .text_color(p.warning)
        .text_size(px(11.))
        .font_weight(FontWeight::SEMIBOLD)
        .whitespace_nowrap()
        .child(Icon::new(IconName::Cpu).size(px(11.)))
        .child(tr("Runs code in the game"))
        .tooltip(|window, cx| {
            Tooltip::new(tr("It ships native code that runs inside F1 25 while it's on.")).build(window, cx)
        })
}

/// The tag of an addon that works in career rooms; `only` is one only they list.
fn coop_badge(id: String, only: bool, p: Palette) -> Stateful<Div> {
    let tint = p.tab_trial;
    let tip = if only {
        tr("Only Co-op players see this addon. It works in Co-op careers.")
    } else {
        tr("It works in Co-op careers, and your partner gets it with the career.")
    };
    h_flex()
        .id(SharedString::from(id))
        .h(px(20.))
        .px(px(6.))
        .gap(px(4.))
        .flex_shrink_0()
        .rounded(px(4.))
        .bg(tint.opacity(0.14))
        .text_color(tint)
        .text_size(px(11.))
        .font_weight(FontWeight::SEMIBOLD)
        .whitespace_nowrap()
        .child(Icon::new(IconName::Users).size(px(11.)))
        .child(tr("Co-op"))
        .tooltip(move |window, cx| Tooltip::new(tip).build(window, cx))
}

impl Shell {
    pub(super) fn star_button(
        &self,
        a: &Addon,
        id: String,
        big: bool,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> Stateful<Div> {
        let on = self.browser.stars.has(&a.id);
        let n = self.browser.stars_of(a);
        let target = a.id.clone();
        h_flex()
            .id(SharedString::from(id))
            .h(px(if big { 40. } else { 32. }))
            .px(px(if big { 14. } else { 10. }))
            .gap(px(6.))
            .flex_shrink_0()
            .items_center()
            .rounded(px(8.))
            .bg(if on { p.warning.opacity(0.16) } else { p.hover })
            .cursor_pointer()
            .hover(move |s| s.bg(p.border))
            .text_size(px(13.5))
            .font_weight(FontWeight::MEDIUM)
            .text_color(if on {
                p.warning.blend(p.text.opacity(0.5))
            } else {
                p.text
            })
            .child(Icon::new(IconName::Star).size(px(15.)).text_color(if on {
                p.warning
            } else {
                p.text_placeholder
            }))
            .when(big, |d| d.child(if on { tr("Starred") } else { tr("Star") }))
            .child(format::compact(n))
            .tooltip(move |window, cx| {
                Tooltip::new(if on {
                    tr("You starred this. Click to unstar it.")
                } else {
                    tr("Star it. Stars sync to every launcher you use.")
                })
                .build(window, cx)
            })
            .on_click(cx.listener(move |this, _, _, cx| {
                cx.stop_propagation();
                Browser::toggle_star(this, &target, cx);
            }))
    }

    pub(crate) fn catalog_icon_of(&self, id: &str, size: f32, p: Palette) -> Option<Div> {
        let a = self.browser.find(id)?;
        a.icon
            .as_ref()
            .is_some_and(|u| self.browser.icons.contains_key(u))
            .then(|| self.catalog_icon(a, size, p))
    }

    pub(super) fn catalog_icon(&self, a: &Addon, size: f32, p: Palette) -> Div {
        match a.icon.as_ref().and_then(|u| self.browser.icons.get(u)) {
            Some(image) => div()
                .size(px(size))
                .flex_shrink_0()
                .rounded(px(size * 0.22))
                .overflow_hidden()
                .child(img(image.clone()).size_full()),
            None => badge(IconName::Package, size, p),
        }
    }

    pub(super) fn tags(&self, a: &Addon, id: String, p: Palette) -> Option<Div> {
        let category = a.category_label();
        let kinds = a.kind_labels();
        let native = a.native(&current_version());
        let coop = (self.coop_shown() && self.browser.coop_fit(a))
            .then(|| coop_badge(format!("{id}-coop"), a.coop_only, p));
        let platforms = match self.browser.has_platforms() {
            true => Where::tags(a.platforms()),
            false => Vec::new(),
        };
        Some(
            h_flex()
                .flex_wrap()
                .gap(px(6.))
                .when_some(category, |d, c| {
                    d.child(
                        tag(c, p)
                            .text_color(p.text)
                            .bg(p.accent.opacity(0.1))
                            .border_color(p.accent.opacity(0.35)),
                    )
                })
                .children(coop)
                .children(platforms.into_iter().map(|w| platform_tag(w, p)))
                .children(kinds.into_iter().map(|k| tag(k, p)))
                .when(self.level_content(a), |d| {
                    d.child(crate::features::levels::level_content_tag(p))
                })
                .when(native, |d| d.child(native_badge(id.clone(), p)))
                .when(self.track_needs_steam(a), |d| {
                    d.child(
                        tag(tr("Needs the Steam copy"), p)
                            .text_color(p.warning)
                            .border_color(p.warning.opacity(0.5)),
                    )
                }),
        )
    }

    /// An installed addon of the side game whose tracks have an id of their own, on a copy that can't take them.
    /// The catalog doesn't say which tracks an addon has, so an addon not installed yet is not tagged.
    fn track_needs_steam(&self, a: &Addon) -> bool {
        self.games
            .side()
            .is_some_and(|s| s.needs_steam.iter().any(|n| n == &a.id))
    }

    /// The lines under a card's description: its category, the badges, where it was tested and what it changes.
    fn card_meta(&self, a: &Addon, id: String, p: Palette) -> Div {
        let tab = Some(a.category());
        let tint = shelf_tint(tab, p);
        let kinds = a.kind_labels();
        let native = a.native(&current_version());
        let coop = (self.coop_shown() && self.browser.coop_fit(a))
            .then(|| coop_badge(format!("{id}-coop"), a.coop_only, p));
        let platforms = match self.browser.has_platforms() {
            true => Where::tags(a.platforms()),
            false => Vec::new(),
        };
        let tested: Vec<&str> = platforms
            .iter()
            .filter(|w| **w != Where::NotTested)
            .map(|w| w.label())
            .collect();
        v_flex()
            .gap(px(3.))
            .text_size(px(13.5))
            .text_color(p.text_muted)
            .child(
                h_flex()
                    .flex_wrap()
                    .gap_x(px(14.))
                    .gap_y(px(4.))
                    .items_center()
                    .children(a.category_label().map(|c| {
                        h_flex()
                            .gap(px(6.))
                            .items_center()
                            .font_weight(FontWeight::MEDIUM)
                            .text_color(tint.blend(p.text.opacity(0.7)))
                            .child(shelf_glyph(tab, 15., tint))
                            .child(c)
                    }))
                    .children(coop)
                    .when(native, |d| d.child(native_badge(id.clone(), p)))
                    .when(self.track_needs_steam(a), |d| {
                        d.child(div().text_color(p.warning).child(tr("Needs the Steam copy")))
                    }),
            )
            .when(!platforms.is_empty(), |d| {
                d.child(if tested.is_empty() {
                    div().text_color(p.text_placeholder).child(tr("Not tested"))
                } else {
                    h_flex()
                        .gap(px(6.))
                        .items_center()
                        .child(
                            Icon::new(IconName::CircleCheck)
                                .size(px(15.))
                                .text_color(p.success),
                        )
                        .child(trf!("Tested on {platforms}", platforms = tested.join(", ")))
                })
            })
            .when(!kinds.is_empty(), |d| {
                d.child(
                    div()
                        .text_color(p.text_placeholder)
                        .truncate()
                        .child(kinds.join(", ")),
                )
            })
    }

    pub(super) fn browser_card(
        &self,
        a: &Addon,
        query: &Query,
        width: f32,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> AnyElement {
        let launcher = current_version();
        let offered = a.offered(&launcher).or_else(|| a.newest());
        let updating = self.catalog_update(&a.id).is_some();
        let failed = self.browser.failed.get(&a.id).cloned();
        let (also, blocked) = self.needs_of(a);
        let blocked = blocked.filter(|_| failed.is_none());
        let progress = self.browser.working.get(&a.id).map(Job::progress);
        let id = a.id.clone();
        let name = highlighted_name(a, query, p);
        let author = self.byline(a, format!("browser-card-by-{}", a.id), 13.5, p, cx);
        let version = offered
            .map(|v| format!("v{}", v.version))
            .filter(|_| also.is_empty());
        v_flex()
            .id(SharedString::from(format!("browser-card-{}", a.id)))
            .w(px(width))
            .flex_none()
            .p(px(16.))
            .gap(px(10.))
            .rounded(px(12.))
            .bg(p.surface)
            .when(failed.is_some() || updating, |d| {
                d.border_1()
                    .border_color(card_border(failed.is_some(), updating, p))
            })
            .cursor_pointer()
            .hover(move |s| s.bg(p.hover))
            .on_click(cx.listener(move |this, _, window, cx| this.open_details(&id, window, cx)))
            .child(
                h_flex()
                    .gap(px(13.))
                    .items_start()
                    .child(self.catalog_icon(a, 52., p))
                    .child(
                        v_flex()
                            .flex_1()
                            .min_w_0()
                            .gap(px(3.))
                            .child(
                                div()
                                    .display(24.)
                                    .line_height(px(24.5))
                                    .max_h(px(50.))
                                    .overflow_hidden()
                                    .line_clamp(2)
                                    .child(name),
                            )
                            .child(
                                h_flex()
                                    .gap(px(5.))
                                    .min_w_0()
                                    .child(div().min_w_0().overflow_hidden().child(author))
                                    .children(version.map(|v| {
                                        div()
                                            .flex_shrink_0()
                                            .text_size(px(13.5))
                                            .text_color(p.text_placeholder)
                                            .child(format!(", {v}"))
                                    })),
                            ),
                    )
                    .child(self.star_button(a, format!("browser-star-{}", a.id), false, p, cx)),
            )
            .child(
                div()
                    .h(px(42.))
                    .text_size(px(14.))
                    .line_height(px(21.))
                    .text_color(p.text_muted)
                    .line_clamp(2)
                    .text_ellipsis()
                    .child(a.summary.clone()),
            )
            .child(self.card_meta(a, format!("browser-native-{}", a.id), p))
            .child(div().flex_1().min_h(px(4.)))
            .child(
                h_flex()
                    .gap(px(10.))
                    .items_end()
                    .child(stat_line(a, self.browser.comments.count_for(a), p))
                    .child(self.offer_view(a, format!("browser-offer-{}", a.id), 38., p, cx)),
            )
            .when_some(progress, |d, pr| {
                d.child(ProgressBar::new(pr.fraction()).height(3.))
            })
            .when(!also.is_empty(), |d| {
                d.child(
                    div()
                        .text_size(px(13.))
                        .text_color(p.text_placeholder)
                        .truncate()
                        .child(trf!("Also installs: {names}", names = also.join(", "))),
                )
            })
            .when_some(failed, |d, e| {
                d.child(card_note(
                    format!("browser-failed-{}", a.id),
                    IconName::CircleAlert,
                    p.error,
                    e,
                ))
            })
            .when_some(blocked, |d, e| {
                d.child(card_note(
                    format!("browser-blocked-{}", a.id),
                    IconName::TriangleAlert,
                    p.warning,
                    e,
                ))
            })
            .into_any_element()
    }

    pub(super) fn trend_chart(&self, a: &Addon, p: Palette) -> Option<Div> {
        let trend = a.trend.as_ref().filter(|t| !t.downloads.is_empty())?;
        let max = trend.downloads.iter().copied().max().unwrap_or(0).max(1);
        let total: u64 = trend.downloads.iter().sum();
        let bars: Vec<AnyElement> = trend
            .downloads
            .iter()
            .enumerate()
            .map(|(i, n)| {
                let when = trend.days.get(i).map(|d| day(d)).unwrap_or_default();
                let tip = trf!(
                    "{when}: {downloads}",
                    when = when,
                    downloads = trn(*n as usize, "{count} download", "{count} downloads")
                );
                div()
                    .id(SharedString::from(format!("browser-trend-{i}")))
                    .flex_1()
                    .h_full()
                    .flex()
                    .flex_col()
                    .justify_end()
                    .hover(move |s| s.bg(p.hover))
                    .child(
                        div()
                            .w_full()
                            .h(px((54. * *n as f32 / max as f32).max(2.)))
                            .rounded_t(px(2.))
                            .bg(if *n == 0 { p.border } else { p.accent.opacity(0.75) }),
                    )
                    .tooltip(move |window, cx| Tooltip::new(tip.clone()).build(window, cx))
                    .into_any_element()
            })
            .collect();
        Some(
            v_flex()
                .p(px(16.))
                .gap(px(10.))
                .rounded(px(10.))
                .border_1()
                .border_color(p.border)
                .bg(p.surface)
                .child(
                    h_flex()
                        .child(
                            div()
                                .flex_1()
                                .text_size(px(14.))
                                .font_weight(FontWeight::SEMIBOLD)
                                .child(tr("Downloads, last 30 days")),
                        )
                        .child(div().text_size(px(12.)).text_color(p.text_placeholder).child(trn(
                            total as usize,
                            "{count} download",
                            "{count} downloads",
                        ))),
                )
                .child(h_flex().h(px(56.)).gap(px(2.)).items_end().children(bars))
                .child(
                    h_flex()
                        .justify_between()
                        .text_size(px(11.))
                        .text_color(p.text_placeholder)
                        .child(trend.days.first().map(|d| day(d)).unwrap_or_default())
                        .child(trend.days.last().map(|d| day(d)).unwrap_or_default()),
                ),
        )
    }
}
