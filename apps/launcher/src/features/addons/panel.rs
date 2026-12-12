use super::filters::counted;
use super::model::Tab;
use super::row::fallback_icon;
use crate::features::browser::{Browser, View};
use crate::services::library::{AddonItem, Source};
use crate::shell::Shell;
use crate::ui::scale::{Hit, px};
use crate::ui::theme::Palette;
use crate::ui::{addon_icon, logo};
use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::{Disableable, Icon, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::profile::VANILLA;
use swofty_i18n::{tr, trf};

/// A link in the panel's hero, as the author's name or View in Discover.
fn hero_link(id: &'static str, text: impl Into<SharedString>, p: Palette) -> Stateful<Div> {
    h_flex()
        .id(id)
        .gap(px(4.))
        .min_w_0()
        .cursor_pointer()
        .text_color(p.accent)
        .hover(move |s| s.text_color(p.accent_hover).underline())
        .child(div().min_w_0().truncate().child(text.into()))
}

impl Shell {
    /// The top of the side panel: icon, name and version, the author, View in Discover and close.
    pub(super) fn detail_hero(&self, m: &AddonItem, p: Palette, cx: &mut Context<Self>) -> Div {
        let man = &m.manifest;
        let id = man.id.clone();
        let icon = match &m.icon {
            _ if man.is_builtin() => logo(48.),
            Some(icon) => addon_icon(icon, 48., p),
            None => fallback_icon(m, 48., p),
        };
        let listed = self.browser.find(&id);
        let owner = listed
            .and_then(|a| a.owner())
            .map(|o| (o.id.clone(), o.name.clone()));
        let author: Option<AnyElement> = match owner {
            Some((owner, name)) => {
                let from = id.clone();
                Some(
                    hero_link("detail-author", name, p)
                        .on_click(cx.listener(move |this, _, _, cx| {
                            this.browse_from_addons(&from, View::Author(owner.clone()), cx)
                        }))
                        .into_any_element(),
                )
            }
            None => match man.author.trim() {
                "" | "Unknown" => None,
                a => Some(div().min_w_0().truncate().child(a.to_owned()).into_any_element()),
            },
        };
        let discover = listed.is_some().then(|| {
            let from = id.clone();
            hero_link("detail-discover", tr("View in Discover"), p)
                .child(Icon::new(IconName::ArrowUpRight).size(px(12.)))
                .on_click(cx.listener(move |this, _, _, cx| {
                    this.browse_from_addons(&from, View::Addon(from.clone()), cx)
                }))
        });
        h_flex()
            .gap(px(14.))
            .items_start()
            .child(div().flex_shrink_0().child(icon))
            .child(
                v_flex()
                    .flex_1()
                    .min_w_0()
                    .gap(px(3.))
                    .child(
                        h_flex()
                            .gap(px(8.))
                            .items_baseline()
                            .flex_wrap()
                            .child(
                                div()
                                    .min_w_0()
                                    .text_size(px(17.))
                                    .line_height(px(22.))
                                    .font_weight(FontWeight::SEMIBOLD)
                                    .child(man.name.clone()),
                            )
                            .child(
                                div()
                                    .flex_shrink_0()
                                    .text_size(px(12.))
                                    .text_color(p.text_placeholder)
                                    .child(man.version.to_string()),
                            ),
                    )
                    .children(author.map(|a| {
                        h_flex()
                            .gap(px(4.))
                            .text_size(px(13.))
                            .text_color(p.text_muted)
                            .child(div().flex_shrink_0().child(tr("by")))
                            .child(a)
                    }))
                    .children(discover.map(|d| d.text_size(px(13.)))),
            )
            .child(
                Button::new("detail-close")
                    .ghost()
                    .tap_xs()
                    .icon(IconName::X)
                    .tooltip(tr("Close"))
                    .on_click(cx.listener(|this, _, _, cx| this.close_addon_panel(cx))),
            )
    }

    /// Turn on or off, Update, Edit in DB Editor and Uninstall, as the addon allows.
    pub(super) fn detail_actions(&self, m: &AddonItem, p: Palette, cx: &mut Context<Self>) -> Option<Div> {
        let man = &m.manifest;
        let id = man.id.clone();
        let vanilla = self.vanilla();
        let mut left: Vec<AnyElement> = Vec::new();
        if man.is_shader_only() {
            let open = id.clone();
            left.push(
                Button::new("detail-shaders")
                    .outline()
                    .tap_sm()
                    .icon(IconName::Palette)
                    .label(tr("Open in Shaders"))
                    .on_click(cx.listener(move |this, _, _, cx| this.open_shaders_for(&open, cx)))
                    .into_any_element(),
            );
        } else if m.locked {
            left.push(
                h_flex()
                    .gap(px(5.))
                    .text_size(px(12.))
                    .text_color(p.text_placeholder)
                    .child(Icon::new(IconName::Lock).size(px(12.)))
                    .child(match vanilla {
                        true => trf!("Off in {vanilla}", vanilla = VANILLA),
                        false => tr("Always on").to_owned(),
                    })
                    .into_any_element(),
            );
        } else if !vanilla {
            let (on, target) = (m.enabled, id.clone());
            left.push(
                Button::new("detail-switch")
                    .map(|b| if on { b.outline() } else { b.primary() })
                    .tap_sm()
                    .icon(if on { IconName::PowerOff } else { IconName::Power })
                    .label(if on { tr("Turn off") } else { tr("Turn on") })
                    .on_click(cx.listener(move |this, _, window, cx| {
                        this.set_addon_enabled(&target, !on, window, cx)
                    }))
                    .into_any_element(),
            );
        }
        if let Some(update) = self.catalog_update(&id).filter(|_| self.browser.has(&id)) {
            let (target, working) = (id.clone(), self.browser.installing(&id));
            left.push(
                Button::new("detail-update")
                    .outline()
                    .tap_sm()
                    .icon(IconName::CircleArrowUp)
                    .label(trf!("Update to {v}", v = update.to.version))
                    .loading(working)
                    .disabled(working || self.launching())
                    .on_click(cx.listener(move |this, _, _, cx| Browser::install(this, &target, cx)))
                    .into_any_element(),
            );
        }
        if m.source == Source::DbEditor {
            let target = id.clone();
            left.push(
                Button::new("detail-edit-db")
                    .outline()
                    .tap_sm()
                    .icon(IconName::Database)
                    .label(tr("Edit in DB Editor"))
                    .on_click(cx.listener(move |this, _, _, cx| this.db_edit_addon(&target, cx)))
                    .into_any_element(),
            );
        }
        let uninstall = (m.source != Source::Builtin && !m.locked).then(|| {
            let (target, name) = (id.clone(), man.name.clone());
            Button::new("detail-remove")
                .ghost()
                .tap_sm()
                .icon(IconName::Trash)
                .label(tr("Uninstall"))
                .text_color(p.error)
                .on_click(
                    cx.listener(move |this, _, window, cx| this.remove_addon(&target, &name, window, cx)),
                )
        });
        (!left.is_empty() || uninstall.is_some()).then(|| {
            h_flex()
                .flex_wrap()
                .gap(px(8.))
                .items_center()
                .children(left)
                .child(div().flex_1())
                .children(uninstall)
        })
    }

    /// Overview · Settings · Changelog · Conflicts, the open one underlined.
    pub(super) fn detail_tabs(&self, m: &AddonItem, p: Palette, cx: &mut Context<Self>) -> Div {
        let conflicts = self.pairs_of(&m.manifest.id).count();
        let has_settings = !m.manifest.options.is_empty();
        h_flex()
            .gap(px(18.))
            .border_b_1()
            .border_color(p.border_variant)
            .children(Tab::ALL.into_iter().map(|t| {
                let active = self.addons.tab == t;
                let empty = t == Tab::Settings && !has_settings;
                let text = match t {
                    Tab::Conflicts => counted(t.label(), conflicts),
                    _ => t.label().to_owned(),
                };
                div()
                    .id(SharedString::from(format!("detail-tab-{t:?}")))
                    .pb(px(8.))
                    .border_b_2()
                    .border_color(if active { p.accent } else { transparent_black() })
                    .cursor_pointer()
                    .text_size(px(13.))
                    .font_weight(FontWeight::MEDIUM)
                    .map(|d| match (active, empty) {
                        (true, _) => d.text_color(p.text),
                        (false, true) => d.text_color(p.text_placeholder),
                        (false, false) => d.text_color(p.text_muted),
                    })
                    .hover(move |s| s.text_color(p.text))
                    .child(text)
                    .on_click(cx.listener(move |this, _, _, cx| {
                        this.addons.tab = t;
                        cx.notify();
                    }))
            }))
    }
}
