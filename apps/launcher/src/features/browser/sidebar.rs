use gpui_kit::assets::IconName;
use gpui_kit::component::button::Button;
use gpui_kit::component::menu::{DropdownMenu, PopupMenuItem};
use gpui_kit::component::{Icon, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::manifest::Category;
use swofty_i18n::{tr, trf};

use super::*;
use crate::shell::Shell;
use crate::ui::facet::facet_row;
use crate::ui::scale::{Hit, px};
use crate::ui::theme::Palette;
use crate::ui::tokens::space::GUTTER;
use crate::ui::{TRACK, label};

/// How far below the top of Discover's header the Filters popover opens.
const POPOVER_TOP: f32 = 50.;
const POPOVER_W: f32 = 300.;

pub(super) fn shelf_tint(tab: Tab, p: Palette) -> Hsla {
    let hue = match tab {
        None => return p.accent,
        Some(None) => return p.text_muted,
        Some(Some(Category::Seasons)) => 38.,
        Some(Some(Category::Tracks)) => 145.,
        Some(Some(Category::Cars)) => 2.,
        Some(Some(Category::Helmets)) => 205.,
        Some(Some(Category::Shaders)) => 320.,
        Some(Some(Category::Career)) => 280.,
        Some(Some(Category::Ai)) => 175.,
        Some(Some(Category::Performance)) => 85.,
        Some(Some(Category::Utility)) => 245.,
    };
    Hsla {
        h: hue / 360.,
        ..p.accent
    }
}

pub(super) fn shelf_glyph(tab: Tab, size: f32, color: Hsla) -> AnyElement {
    let icon = match tab {
        Some(Some(Category::Tracks)) => {
            return svg()
                .data(TRACK)
                .size(px(size))
                .text_color(color)
                .into_any_element();
        }
        Some(Some(Category::Helmets)) => {
            return svg()
                .data(HELMET)
                .size(px(size))
                .text_color(color)
                .into_any_element();
        }
        None => IconName::LayoutGrid,
        Some(None) => IconName::Shapes,
        Some(Some(Category::Seasons)) => IconName::CalendarRange,
        Some(Some(Category::Cars)) => IconName::Car,
        Some(Some(Category::Shaders)) => IconName::Palette,
        Some(Some(Category::Career)) => IconName::Briefcase,
        Some(Some(Category::Ai)) => IconName::Bot,
        Some(Some(Category::Performance)) => IconName::Gauge,
        Some(Some(Category::Utility)) => IconName::Wrench,
    };
    Icon::new(icon)
        .size(px(size))
        .text_color(color)
        .into_any_element()
}

impl Shell {
    fn facet_count(&self, f: &Facet) -> usize {
        let b = &self.browser;
        if let Some(&count) = b.facet_counts.borrow().get(f) {
            return count;
        }
        let count = b
            .addons
            .iter()
            .zip(&b.grid_cache.as_ref().unwrap().scores)
            .filter(|(a, s)| self.catalog_passes(a, s.is_some(), Some(f.group())) && self.catalog_facet(a, f))
            .count();
        b.facet_counts.borrow_mut().insert(f.clone(), count);
        count
    }

    fn facet_filter_row(&self, f: Facet, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let n = self.facet_count(&f);
        let on = self.browser.facets.contains(&f);
        let key = f.clone();
        facet_row(format!("browser-filter-{f:?}"), on, f.label(), n, p)
            .on_click(cx.listener(move |this, _, _, cx| {
                if !this.browser.facets.remove(&key) {
                    this.browser.facets.insert(key.clone());
                }
                cx.notify();
            }))
            .into_any_element()
    }

    fn platform_all_row(&self, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let b = &self.browser;
        let none = !b.facets.iter().any(|f| f.group() == Group::Platform);
        let n = b
            .addons
            .iter()
            .zip(&b.grid_cache.as_ref().unwrap().scores)
            .filter(|(a, s)| self.catalog_passes(a, s.is_some(), Some(Group::Platform)))
            .count();
        facet_row("browser-filter-platform-all", none, tr("All"), n, p)
            .on_click(cx.listener(|this, _, _, cx| {
                this.browser.facets.retain(|f| f.group() != Group::Platform);
                cx.notify();
            }))
            .into_any_element()
    }

    /// How many filters are on: the facets and hiding the addons that run code.
    pub(super) fn active_filter_count(&self) -> usize {
        self.browser.facets.len() + usize::from(self.browser.hide_code)
    }

    /// The Filters button in Discover's header, with a badge counting the filters that are on.
    pub(super) fn filters_button(&self, p: Palette, cx: &mut Context<Self>) -> Stateful<Div> {
        let n = self.active_filter_count();
        let open = self.browser.filters_open;
        h_flex()
            .id("browser-filters")
            .h(px(28.))
            .px(px(10.))
            .gap(px(6.))
            .flex_shrink_0()
            .items_center()
            .rounded(px(6.))
            .border_1()
            .border_color(if open || n > 0 {
                p.accent.opacity(0.6)
            } else {
                p.border
            })
            .when(open, |d| d.bg(p.selected))
            .cursor_pointer()
            .hover(move |s| s.bg(p.hover))
            .text_size(px(13.))
            .font_weight(FontWeight::MEDIUM)
            .text_color(p.text)
            .child(Icon::new(IconName::Funnel).size(px(14.)))
            .child(tr("Filters"))
            .when(n > 0, |d| {
                d.child(
                    div()
                        .h(px(18.))
                        .min_w(px(18.))
                        .px(px(5.))
                        .flex()
                        .items_center()
                        .justify_center()
                        .rounded_full()
                        .bg(p.accent)
                        .text_color(p.on_accent)
                        .text_size(px(11.))
                        .font_weight(FontWeight::SEMIBOLD)
                        .child(n.to_string()),
                )
            })
            .on_click(cx.listener(|this, _, _, cx| {
                this.browser.filters_open = !this.browser.filters_open;
                cx.notify();
            }))
    }

    /// The filters that are on, as chips that turn one off, and Clear all. None while none are on.
    pub(super) fn active_filters(&self, p: Palette, cx: &mut Context<Self>) -> Option<Div> {
        if self.active_filter_count() == 0 {
            return None;
        }
        let chip = |id: SharedString, text: String| {
            h_flex()
                .id(id)
                .h(px(26.))
                .pl(px(10.))
                .pr(px(6.))
                .gap(px(4.))
                .flex_shrink_0()
                .items_center()
                .rounded(px(13.))
                .border_1()
                .border_color(p.accent.opacity(0.5))
                .bg(p.accent.opacity(0.1))
                .text_size(px(12.))
                .text_color(p.text)
                .cursor_pointer()
                .hover(move |s| s.bg(p.accent.opacity(0.18)))
                .child(text)
                .child(Icon::new(IconName::X).size(px(12.)).text_color(p.text_muted))
        };
        let facets = self.browser.facets.iter().cloned().map(|f| {
            let text = match &f {
                Facet::Author { name, .. } => trf!("by {name}", name = name),
                f => f.label(),
            };
            chip(SharedString::from(format!("browser-chip-{f:?}")), text)
                .on_click(cx.listener(move |this, _, _, cx| {
                    this.browser.facets.remove(&f);
                    cx.notify();
                }))
                .into_any_element()
        });
        let code = self.browser.hide_code.then(|| {
            chip(
                "browser-chip-code".into(),
                tr("Hides addons that run code").to_owned(),
            )
            .on_click(cx.listener(|this, _, _, cx| {
                this.browser.hide_code = false;
                cx.notify();
            }))
        });
        Some(
            h_flex()
                .px(px(GUTTER))
                .pb(px(12.))
                .gap(px(6.))
                .flex_wrap()
                .flex_shrink_0()
                .items_center()
                .children(facets)
                .children(code)
                .child(
                    div()
                        .id("browser-chips-clear")
                        .ml(px(4.))
                        .text_size(px(12.))
                        .text_color(p.accent)
                        .cursor_pointer()
                        .hover(move |s| s.text_color(p.accent_hover).underline())
                        .child(tr("Clear all"))
                        .on_click(cx.listener(|this, _, _, cx| this.clear_facets(cx))),
                ),
        )
    }

    /// The Filters popover under Discover's header, closed by a click anywhere else.
    pub(super) fn filters_popover(&self, p: Palette, cx: &mut Context<Self>) -> Div {
        let active = self.active_filter_count() > 0;
        let clear = active.then(|| {
            div()
                .id("browser-filters-clear")
                .text_size(px(12.))
                .text_color(p.accent)
                .cursor_pointer()
                .hover(move |s| s.text_color(p.accent_hover))
                .child(tr("Clear all"))
                .on_click(cx.listener(|this, _, _, cx| this.clear_facets(cx)))
        });
        let panel = v_flex()
            .id("browser-filters-panel")
            .absolute()
            .top(px(POPOVER_TOP))
            .right(px(GUTTER))
            .w(px(POPOVER_W))
            .max_h(px(480.))
            .rounded(px(10.))
            .border_1()
            .border_color(p.border)
            .bg(p.elevated)
            .shadow_lg()
            .occlude()
            .child(
                h_flex()
                    .px(px(14.))
                    .h(px(42.))
                    .flex_shrink_0()
                    .items_center()
                    .justify_between()
                    .border_b_1()
                    .border_color(p.border_variant)
                    .child(
                        div()
                            .text_size(px(13.))
                            .font_weight(FontWeight::SEMIBOLD)
                            .child(tr("Filters")),
                    )
                    .children(clear),
            )
            .child(
                v_flex()
                    .id("browser-filters-groups")
                    .flex_1()
                    .min_h_0()
                    .overflow_y_scroll()
                    .px(px(14.))
                    .pt(px(12.))
                    .pb(px(14.))
                    .child(self.filter_groups(p, cx)),
            );
        div()
            .absolute()
            .inset_0()
            .child(
                div()
                    .id("browser-filters-away")
                    .absolute()
                    .inset_0()
                    .on_mouse_down(
                        MouseButton::Left,
                        cx.listener(|this, _, _, cx| {
                            this.browser.filters_open = false;
                            cx.notify();
                        }),
                    ),
            )
            .child(panel)
    }

    /// Every filter group: Co-op, Type, State, Platform, Runs code and Author.
    fn filter_groups(&self, p: Palette, cx: &mut Context<Self>) -> Div {
        let b = &self.browser;
        let group = |title: &'static str, rows: Vec<AnyElement>| {
            v_flex()
                .gap(px(1.))
                .child(div().pb(px(4.)).child(label(title, p)))
                .children(rows)
        };
        let Some(cache) = b.grid_cache.as_ref() else {
            return v_flex();
        };
        let types = cache
            .types
            .iter()
            .cloned()
            .map(|f| self.facet_filter_row(f, p, cx))
            .collect();
        let states = Want::ALL
            .into_iter()
            .map(|w| self.facet_filter_row(Facet::State(w), p, cx))
            .collect();
        let all_platforms = self.platform_all_row(p, cx);
        let platforms: Vec<_> = std::iter::once(all_platforms)
            .chain(
                Where::ALL
                    .into_iter()
                    .map(|w| self.facet_filter_row(Facet::Platform(w), p, cx)),
            )
            .collect();
        let authors: Vec<_> = cache
            .authors
            .iter()
            .cloned()
            .map(|f| self.facet_filter_row(f, p, cx))
            .collect();
        let code = facet_row(
            "browser-filter-code",
            b.hide_code,
            tr("Hide addons that run code"),
            cache.natives,
            p,
        )
        .on_click(cx.listener(|this, _, _, cx| {
            this.browser.hide_code = !this.browser.hide_code;
            cx.notify();
        }))
        .into_any_element();
        let typed = self.browser.typed();
        let coop = self
            .coop_shown()
            .then(|| vec![self.facet_filter_row(Facet::Coop, p, cx)]);
        v_flex()
            .gap(px(16.))
            .when_some(coop, |d, rows| d.child(group(tr("CO-OP"), rows)))
            .when(typed, |d| d.child(group(tr("TYPE"), types)))
            .child(group(tr("STATE"), states))
            .when(typed, |d| {
                d.child(group(tr("PLATFORM"), platforms))
                    .child(group(tr("RUNS CODE IN THE GAME"), vec![code]))
            })
            .when(!authors.is_empty(), |d| d.child(group(tr("AUTHOR"), authors)))
    }

    pub(super) fn sort_button(
        &self,
        sort: Sort,
        searching: bool,
        cx: &mut Context<Self>,
    ) -> impl IntoElement + use<> {
        let shell = cx.entity().downgrade();
        Button::new("browser-sort")
            .outline()
            .tap_sm()
            .icon(IconName::ArrowUpDown)
            .label(sort.label())
            .dropdown_caret(true)
            .dropdown_menu_with_anchor(Anchor::TopRight, move |mut menu, _, _| {
                for s in Sort::ALL.into_iter().filter(|s| searching || *s != Sort::Match) {
                    let shell = shell.clone();
                    menu = menu.item(PopupMenuItem::new(s.label()).checked(s == sort).on_click(
                        move |_, _, cx| {
                            shell.update(cx, |this, cx| this.set_sort(s, cx)).ok();
                        },
                    ));
                }
                menu
            })
    }
}
