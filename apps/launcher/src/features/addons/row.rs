use super::drag::{Dragged, NESTED};
use super::model::Tab;
use super::select::Ticks;
use crate::features::browser::Browser;
use crate::services::library::{AddonItem, Source};
use crate::shell::Shell;
use crate::ui::scale::{Hit, px};
use crate::ui::theme::Palette;
use crate::ui::{addon_icon, badge, logo, track_badge};
use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::tooltip::Tooltip;
use gpui_kit::component::{Disableable, Icon, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::manifest::Category;
use swofty_core::profile::VANILLA;
use swofty_i18n::{tr, trf, trn};

/// The experimental features an addon turns on, as "Overlay".
pub(super) fn experimental_labels(m: &AddonItem) -> String {
    m.manifest
        .experimental_features
        .iter()
        .map(|f| f.label())
        .collect::<Vec<_>>()
        .join(", ")
}

/// The icon an addon without its own shows: a race track for tracks, a palette for shader
/// packs, else a box.
pub(super) fn fallback_icon(m: &AddonItem, size: f32, p: Palette) -> Div {
    match m.category() {
        Some(Category::Tracks) => track_badge(size, p),
        Some(Category::Shaders) => badge(IconName::Palette, size, p),
        _ => badge(IconName::Package, size, p),
    }
}

pub(super) fn stock_removals_text(n: usize) -> String {
    trf!(
        "{amount} of stock database records skipped. The game crashes when a record it reads is missing.",
        amount = trn(n, "{count} removal", "{count} removals")
    )
}

pub(super) fn pill(icon: IconName, text: impl Into<SharedString>, color: Hsla) -> Div {
    h_flex()
        .h(px(20.))
        .px(px(6.))
        .gap(px(4.))
        .flex_shrink_0()
        .rounded(px(4.))
        .bg(color.opacity(0.14))
        .text_color(color)
        .text_size(px(11.))
        .font_weight(FontWeight::MEDIUM)
        .whitespace_nowrap()
        .child(Icon::new(icon).size(px(11.)).flex_shrink_0())
        .child(div().min_w_0().truncate().child(text.into()))
}

/// The columns a list `width` wide shows after the name: category, source and notes. Narrow lists show none and
/// put a row's notes under its name.
#[derive(Clone, Copy, PartialEq, Debug)]
pub(super) struct Cols {
    pub(super) category: f32,
    pub(super) from: f32,
    pub(super) notes: f32,
    pub(super) on: f32,
}

impl Cols {
    pub(super) fn for_width(width: f32) -> Self {
        let (category, from, notes) = match width {
            w if w >= 1160. => (130., 150., 270.),
            w if w >= 740. => (92., 112., 96.),
            _ => (0., 0., 0.),
        };
        Self {
            category,
            from,
            notes,
            on: 56.,
        }
    }

    pub(super) fn shown(self) -> bool {
        self.category > 0.
    }

    pub(super) fn span(self) -> f32 {
        self.category + self.from + self.notes + 3. * COL_GAP
    }
}

pub(super) const COL_GAP: f32 = 18.;
pub(super) const LEAD: f32 = 22.;

fn column(width: f32) -> Div {
    div().w(px(width)).flex_shrink_0().min_w_0()
}

impl Shell {
    fn row_from(&self, m: &AddonItem) -> String {
        match m.source {
            Source::Installed if self.browser.has(&m.manifest.id) => tr("Discover").to_owned(),
            Source::Installed => tr("This computer").to_owned(),
            other => other.label().to_owned(),
        }
    }

    pub(super) fn list_row(
        &self,
        m: &AddonItem,
        position: Option<usize>,
        nested: bool,
        fade: Option<f32>,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> AnyElement {
        let man = &m.manifest;
        let id = man.id.clone();
        let cols = Cols::for_width(self.addons.list_w);
        let selected = self.navigation.open_addon.as_ref() == Some(&id);
        let draggable = self.movable(m) && self.addons.sort == super::model::Sort::LoadOrder;
        let shader_only = man.is_shader_only();
        let off = !self.vanilla() && !self.addon_on(m) && !shader_only;
        let trailing = self.row_trailing(m, p, cx);
        let icon = match &m.icon {
            _ if man.is_builtin() => logo(36.),
            Some(icon) => addon_icon(icon, 36., p),
            None => fallback_icon(m, 36., p),
        };
        let ticking = self.addons.ticking() && !self.vanilla();
        let ticked = self.addons.selection.contains(&id);
        let lead = div()
            .w(px(LEAD))
            .flex_shrink_0()
            .flex()
            .justify_end()
            .text_size(px(13.))
            .text_color(p.text_placeholder)
            .when(!ticking, |d| d.children(position.map(|n| n.to_string())))
            .when(ticking, |d| {
                let id = id.clone();
                d.child(
                    div()
                        .id(SharedString::from(format!("tick-{id}")))
                        .child(super::list::tick_box(
                            if ticked { Ticks::All } else { Ticks::None },
                            p,
                        ))
                        .on_click(cx.listener(move |this, ev: &ClickEvent, _, cx| {
                            cx.stop_propagation();
                            match ev.modifiers().shift {
                                true => this.addons.extend_selection(&id),
                                false => this.addons.selection.toggle(&id),
                            }
                            cx.notify();
                        })),
                )
            });
        let notes = h_flex()
            .gap(px(6.))
            .min_w_0()
            .overflow_hidden()
            .child(self.row_pills(m, p))
            .children(self.row_update(m, cx));
        let category = match m.category() {
            Some(c) => c.label(),
            None if m.source == Source::Builtin => "",
            None => tr("Uncategorised"),
        };
        let row = h_flex()
            .id(SharedString::from(format!("addon-{id}")))
            .relative()
            .h(px(60.))
            .pl(px(if nested { 14. + NESTED } else { 14. }))
            .pr(px(20.))
            .gap(px(COL_GAP))
            .flex_shrink_0()
            .cursor_pointer()
            .map(|d| match (fade, selected || ticked) {
                (Some(k), _) => d.bg(p.warning.opacity(0.06 + 0.3 * k)),
                (None, true) => d.bg(p.selected),
                (None, false) => d.hover(move |s| s.bg(p.hover)),
            })
            .when_some(fade, |d, k| d.child(accent_bar(p.warning.opacity(k))))
            .child(lead)
            .child(
                h_flex()
                    .flex_1()
                    .min_w_0()
                    .gap(px(14.))
                    .child(div().flex_shrink_0().when(off, |d| d.opacity(0.45)).child(icon))
                    .child(
                        v_flex()
                            .flex_1()
                            .min_w_0()
                            .child(row_title(m, off, self.status_icon(&id, p), p))
                            .child(
                                h_flex()
                                    .gap(px(8.))
                                    .min_w_0()
                                    .text_size(px(12.5))
                                    .text_color(if off { p.text_placeholder } else { p.text_muted })
                                    .child(div().flex_shrink_0().child(man.version.to_string()))
                                    .when(!cols.shown(), |d| d.child(notes_inline(self, m, p, cx))),
                            ),
                    ),
            )
            .when(cols.shown(), |d| {
                d.child(
                    column(cols.category)
                        .text_size(px(13.))
                        .text_color(p.text_muted)
                        .truncate()
                        .child(category),
                )
                .child(
                    column(cols.from)
                        .text_size(px(13.))
                        .text_color(p.text_muted)
                        .truncate()
                        .child(self.row_from(m)),
                )
                .child(column(cols.notes).child(notes))
            })
            .child(column(cols.on).flex().justify_end().child(trailing))
            .on_click(cx.listener({
                let id = id.clone();
                move |this, ev: &ClickEvent, window, cx| {
                    if !this.vanilla() && ev.modifiers().shift {
                        this.addons.extend_selection(&id);
                        cx.notify();
                        return;
                    }
                    if !this.vanilla() && ev.modifiers().secondary(cx) {
                        this.addons.selection.toggle(&id);
                        cx.notify();
                        return;
                    }
                    this.addons.selection.set_anchor(&id);
                    window.focus(&this.root_focus, cx);
                    let opening = this.navigation.open_addon.as_ref() != Some(&id);
                    this.addons.opened_from = (opening && this.navigation.open_addon.is_none())
                        .then(|| (id.clone(), this.addons.scroll.logical_scroll_top()));
                    if opening {
                        this.addons.tab = Tab::Settings;
                    }
                    this.addons.panel_hidden = false;
                    this.navigation.open_addon = opening.then(|| id.clone());
                    cx.notify();
                }
            }));
        let row = match draggable {
            true => {
                let dragged = Dragged {
                    item: self.drag_item(&id),
                    name: man.name.clone().into(),
                };
                row.on_drag(dragged, |d, _, _, cx| cx.new(|_| d.clone()))
            }
            false => row,
        };
        row.into_any_element()
    }
}

fn notes_inline(shell: &Shell, m: &AddonItem, p: Palette, cx: &mut Context<Shell>) -> Div {
    h_flex()
        .gap(px(6.))
        .min_w_0()
        .overflow_hidden()
        .child(shell.row_pills(m, p))
        .children(shell.row_update(m, cx))
}

impl Shell {
    fn row_trailing(&self, m: &AddonItem, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let man = &m.manifest;
        let id = man.id.clone();
        let has_configs = self.shaders.read(cx).has_configs(&id);
        let shader_only = man.is_shader_only();
        if shader_only {
            let open = id.clone();
            h_flex()
                .gap(px(10.))
                .items_center()
                .child(crate::ui::tag(tr("Shader config"), p))
                .child(
                    Button::new(SharedString::from(format!("open-shaders-{id}")))
                        .ghost()
                        .tap_sm()
                        .icon(IconName::Palette)
                        .label(tr("Open in Shaders"))
                        .on_click(cx.listener(move |this, _, _, cx| {
                            cx.stop_propagation();
                            this.open_shaders_for(&open, cx)
                        })),
                )
                .into_any_element()
        } else if m.locked {
            h_flex()
                .gap(px(5.))
                .text_size(px(12.))
                .text_color(p.text_placeholder)
                .whitespace_nowrap()
                .child(Icon::new(IconName::Lock).size(px(12.)))
                .child(if self.vanilla() {
                    trf!("Off in {vanilla}", vanilla = VANILLA)
                } else {
                    tr("Always on").to_owned()
                })
                .into_any_element()
        } else {
            let id = id.clone();
            let switch = self.toggle(
                format!("toggle-{id}"),
                m.enabled && !self.vanilla(),
                cx,
                move |this, on, window, cx| this.set_addon_enabled(&id, on, window, cx),
            );
            if has_configs {
                v_flex()
                    .items_end()
                    .gap(px(2.))
                    .child(switch)
                    .child(
                        div()
                            .text_size(px(11.))
                            .text_color(p.text_placeholder)
                            .whitespace_nowrap()
                            .child(tr("Its shader config stays in Shaders while it's off")),
                    )
                    .into_any_element()
            } else {
                switch
            }
        }
    }

    /// Update on a row whose addon the Addon Browser has a newer version of.
    fn row_update(&self, m: &AddonItem, cx: &mut Context<Self>) -> Option<AnyElement> {
        let id = m.manifest.id.clone();
        let update = self.catalog_update(&id)?;
        if self.vanilla() || !self.browser.has(&id) {
            return None;
        }
        let working = self.browser.installing(&id);
        let waits = self.playing_in_place();
        let tip = match (waits, self.update_skipped(&id)) {
            (Some(game), _) => trf!(
                "v{v} is available. Close {game} to update.",
                v = update.to.version,
                game = game
            ),
            (None, true) => trf!(
                "v{v} is available. You skipped it in the play bar.",
                v = update.to.version
            ),
            (None, false) => trf!("v{v} is available", v = update.to.version),
        };
        Some(
            Button::new(SharedString::from(format!("row-update-{id}")))
                .outline()
                .tap_xs()
                .icon(IconName::CircleArrowUp)
                .label(tr("Update"))
                .tooltip(tip)
                .loading(working)
                .disabled(working || waits.is_some() || self.launching())
                .on_click(cx.listener(move |this, _, _, cx| {
                    cx.stop_propagation();
                    Browser::install(this, &id, cx);
                }))
                .into_any_element(),
        )
    }

    fn row_pills(&self, m: &AddonItem, p: Palette) -> Div {
        let id = m.manifest.id.clone();
        let pairs = self.live_pairs(m);
        let overlaps = pairs.iter().filter(|pr| pr.real_items() > 0).count();
        let warnings = match self.addon_on(m) {
            true => self.side_warnings(&id),
            false => Vec::new(),
        };
        let kept = self.stock_removals(m);
        let not_ready = self.side_not_ready(&id);
        h_flex()
            .flex_shrink_0()
            .gap(px(4.))
            .when(!not_ready.is_empty(), |d| {
                let why = not_ready.join("\n");
                d.child(
                    pill(IconName::TriangleAlert, tr("Not ready"), p.warning)
                        .id(SharedString::from(format!("not-ready-{id}")))
                        .tooltip(move |window, cx| Tooltip::new(why.clone()).build(window, cx)),
                )
            })
            .when_some(self.withdrawn_note(m), |d, why| {
                d.child(
                    pill(IconName::TriangleAlert, tr("Withdrawn"), p.warning)
                        .id(SharedString::from(format!("withdrawn-{id}")))
                        .tooltip(move |window, cx| Tooltip::new(why.clone()).build(window, cx)),
                )
            })
            .when_some(
                self.addons.status.get(&id).filter(|l| !l.is_empty()),
                |d, lines| {
                    let first = lines[0].clone();
                    let tip = trf!("As of your last session: {lines}", lines = lines.join("; "));
                    d.child(
                        pill(IconName::TriangleAlert, first, p.warning)
                            .id(SharedString::from(format!("status-{id}")))
                            .max_w(px(240.))
                            .truncate()
                            .tooltip(move |window, cx| Tooltip::new(tip.clone()).build(window, cx)),
                    )
                },
            )
            .when(self.update_ready(m) && self.catalog_update(&id).is_none(), |d| {
                let to = self.catalog_update(&id).map(|u| format!("v{}", u.to.version));
                let skipped = self.update_skipped(&id);
                d.child(
                    pill(IconName::CircleArrowUp, to.clone().unwrap_or_default(), p.accent)
                        .id(SharedString::from(format!("update-{id}")))
                        .tooltip(move |window, cx| {
                            Tooltip::new(match &to {
                                Some(v) if skipped => trf!(
                                    "{v} is available. You skipped it in the play bar; update it from its Addon Browser page.",
                                    v = v
                                ),
                                Some(v) => {
                                    trf!("{v} is available. Update addons from the play bar.", v = v)
                                }
                                None => tr("Update available").to_owned(),
                            })
                            .build(window, cx)
                        }),
                )
            })
            .when_some(self.kept_separate(m), |d, why| {
                d.child(
                    pill(IconName::TriangleAlert, tr("Kept separate"), p.warning)
                        .id(SharedString::from(format!("separate-{id}")))
                        .tooltip(move |window, cx| Tooltip::new(why.clone()).build(window, cx)),
                )
            })
            .when(!m.left_out.is_empty(), |d| {
                let why = m.left_out.join("\n");
                d.child(
                    pill(IconName::TriangleAlert, "Track left out", p.warning)
                        .id(SharedString::from(format!("left-out-{id}")))
                        .tooltip(move |window, cx| Tooltip::new(why.clone()).build(window, cx)),
                )
            })
            .when(kept > 0, |d| {
                d.child(
                    pill(
                        IconName::TriangleAlert,
                        trf!(
                            "{amount} skipped",
                            amount = trn(kept, "{count} removal", "{count} removals")
                        ),
                        p.warning,
                    )
                    .id(SharedString::from(format!("kept-{id}")))
                    .tooltip(move |window, cx| Tooltip::new(stock_removals_text(kept)).build(window, cx)),
                )
            })
            .when_some(warnings.first().cloned(), |d, first| {
                let tip = warnings.join("\n");
                d.child(
                    pill(IconName::TriangleAlert, first, p.warning)
                        .id(SharedString::from(format!("side-warning-{id}")))
                        .max_w(px(240.))
                        .flex_shrink_1()
                        .min_w_0()
                        .tooltip(move |window, cx| Tooltip::new(tip.clone()).build(window, cx)),
                )
            })
            .when_some(
                self.games
                    .side()
                    .and_then(|_| crate::features::levels::used_text(self.levels_using(&id))),
                |d, used| d.child(pill(IconName::Package, used, p.text_muted)),
            )
            .when(!m.manifest.experimental_features.is_empty(), |d| {
                let features = experimental_labels(m);
                d.child(
                    pill(IconName::TriangleAlert, tr("Experimental"), p.warning)
                        .id(SharedString::from(format!("experimental-{id}")))
                        .tooltip(move |window, cx| {
                            Tooltip::new(trf!("Turns on {features} while it's on", features = features))
                                .build(window, cx)
                        }),
                )
            })
            .when(overlaps > 0, |d| {
                d.child(
                    pill(
                        IconName::Layers,
                        trf!("Overlaps {count}", count = overlaps),
                        p.text_muted,
                    )
                    .id(SharedString::from(format!("overlaps-{id}")))
                    .tooltip(move |window, cx| {
                        Tooltip::new(trf!(
                            "{amount} also change some of this. The lower one in the list wins. Open the row for details.",
                            amount = trn(overlaps, "{count} addon", "{count} addons")
                        ))
                        .build(window, cx)
                    }),
                )
            })
    }
}

fn accent_bar(color: Hsla) -> Div {
    div().absolute().left_0().top_0().bottom_0().w(px(3.)).bg(color)
}

fn row_title(m: &AddonItem, off: bool, flag: Option<AnyElement>, p: Palette) -> Div {
    let man = &m.manifest;
    h_flex().gap(px(8.)).items_baseline().children(flag).child(
        div()
            .min_w_0()
            .text_size(px(14.))
            .font_weight(FontWeight::MEDIUM)
            .when(off, |d| d.text_color(p.text_muted))
            .truncate()
            .child(man.name.clone()),
    )
}
