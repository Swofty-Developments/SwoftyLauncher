//! The Library of a game that keeps its addons in its own store: each addon with its switch, its folder and
//! Uninstall, the conflicts it loses with a way to pick it, installs from a file, a folder or a drop, and a clean page
//! when there are none.

use crate::shell::Shell;
use crate::ui::scale::px;
use crate::ui::theme::Palette;
use crate::ui::tokens::space::GUTTER;
use crate::ui::{Callout, EmptyState, PageHeader, Toggle, badge};
use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::menu::{DropdownMenu, PopupMenuItem};
use gpui_kit::component::{Icon, Sizable, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::games::{Conflict, CoreOption, Installed, Won};
use swofty_core::manifest::OptionType;
use swofty_i18n::{tr, trf, trn};

impl Shell {
    fn side_install_button(&self, id: &'static str, cx: &mut Context<Self>) -> impl IntoElement + use<> {
        let shell = cx.entity().downgrade();
        Button::new(id)
            .outline()
            .icon(IconName::Plus)
            .label(tr("Install addon…"))
            .dropdown_menu_with_anchor(Anchor::TopRight, move |menu, _, _| {
                let (file, folder) = (shell.clone(), shell.clone());
                menu.item(
                    PopupMenuItem::new(tr("Choose a file…"))
                        .icon(IconName::File)
                        .on_click(move |_, window, cx| {
                            file.update(cx, |s, cx| s.pick_side_addons(false, window, cx))
                                .ok();
                        }),
                )
                .item(
                    PopupMenuItem::new(tr("Choose a folder…"))
                        .icon(IconName::FolderOpen)
                        .on_click(move |_, window, cx| {
                            folder
                                .update(cx, |s, cx| s.pick_side_addons(true, window, cx))
                                .ok();
                        }),
                )
            })
    }

    pub(crate) fn game_addons_page(&mut self, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let root = self.store.root.clone();
        let Some(side) = self.games.side() else {
            return div().into_any_element();
        };
        let name = side.def.info.name;
        let folder = side.shelf.addons_dir(&root);
        let listing = side.listing.clone();
        let on = side.on();
        let core = self.side_core_card(name, &side.core_options, &side.core_problems, p, cx);
        let waits = side.waits.then(|| {
            div().px(px(GUTTER)).pb(px(8.)).child(
                Callout::info(trf!(
                    "{game} is running. The addon changes you made apply when it closes.",
                    game = name
                ))
                .icon(IconName::Clock)
                .title(tr("Applies when the game closes")),
            )
        });
        let subtitle = match listing.addons.len() {
            0 => trf!("The addons you install for {game} show here", game = name),
            n => trf!(
                "{addons} for {game} · {on} on · loaded in this order at Play",
                addons = trn(n, "{count} addon", "{count} addons"),
                game = name,
                on = on
            ),
        };
        let open_folder = {
            let folder = folder.clone();
            Button::new("side-open-folder")
                .ghost()
                .icon(IconName::FolderOpen)
                .label(tr("Open folder"))
                .on_click(move |_, _, cx| {
                    std::fs::create_dir_all(&folder).ok();
                    crate::services::reveal::show(&folder, cx);
                })
        };
        let actions = h_flex()
            .gap(px(8.))
            .child(open_folder)
            .child(self.side_install_button("side-install", cx));
        let header = PageHeader::new(trf!("{game} addons", game = name))
            .subtitle(subtitle)
            .actions(actions);
        if listing.addons.is_empty() && listing.unreadable.is_empty() {
            let browse = Button::new("side-empty-browse")
                .primary()
                .icon(IconName::Compass)
                .label(tr("Open Discover"))
                .on_click(cx.listener(|this, _, _, cx| this.open_page(crate::shell::Page::Browser, cx)));
            return v_flex()
                .size_full()
                .child(header)
                .children(waits)
                .children(core.map(|card| div().px(px(GUTTER)).pb(px(8.)).child(card)))
                .child(
                    EmptyState::new(IconName::Puzzle, trf!("No {game} addons yet", game = name))
                        .body(trf!(
                            "Find addons for {game} in Discover, drop an addon's zip or folder on the launcher, or choose one with Install addon. They come on and load with the Swofty Core when you press Play.",
                            game = name
                        ))
                        .action(
                            h_flex()
                                .gap(px(8.))
                                .child(browse)
                                .child(self.side_install_button("side-empty-install", cx)),
                        ),
                )
                .into_any_element();
        }
        let mut rows: Vec<AnyElement> = Vec::new();
        for (i, a) in listing.addons.iter().enumerate() {
            rows.push(self.side_addon_row(i == 0, a, p, cx));
        }
        for (i, u) in listing.unreadable.iter().enumerate() {
            rows.push(
                self.row(rows.is_empty() && i == 0, false, p)
                    .child(
                        h_flex()
                            .h(px(54.))
                            .px(px(14.))
                            .gap(px(12.))
                            .child(badge(IconName::TriangleAlert, 34., p).text_color(p.warning))
                            .child(
                                v_flex()
                                    .min_w_0()
                                    .child(div().text_size(px(14.)).child(u.id.clone()))
                                    .child(
                                        div()
                                            .text_size(px(12.))
                                            .text_color(p.warning)
                                            .truncate()
                                            .child(trf!("Can't be used: {why}", why = u.reason)),
                                    ),
                            ),
                    )
                    .into_any_element(),
            );
        }
        v_flex()
            .size_full()
            .child(header)
            .children(waits)
            .child(self.list_under("side-addons", core, rows, p))
            .child(
                div()
                    .px(px(GUTTER))
                    .pb(px(14.))
                    .text_size(px(12.))
                    .text_color(p.text_placeholder)
                    .child(trf!("Installed in {folder}", folder = folder.display())),
            )
            .into_any_element()
    }

    /// The Swofty card: the game's own core options, each with its control and description, and Reset to defaults
    /// once one differs from its default; none for a game whose core has no options.
    fn side_core_card(
        &self,
        game: &str,
        options: &[CoreOption],
        problems: &[String],
        p: Palette,
        cx: &mut Context<Self>,
    ) -> Option<AnyElement> {
        if options.is_empty() && problems.is_empty() {
            return None;
        }
        let refused = (!problems.is_empty()).then(|| {
            Callout::error(problems.join("\n"))
                .icon(IconName::TriangleAlert)
                .title(tr("Play won't start the game until this is fixed"))
        });
        let customised: Vec<(String, serde_json::Value)> = options
            .iter()
            .filter(|o| o.value != o.default)
            .map(|o| (o.id.clone(), o.default.clone()))
            .collect();
        let reset = (!customised.is_empty()).then(|| {
            div()
                .id("side-core-reset")
                .flex_shrink_0()
                .cursor_pointer()
                .text_size(px(12.))
                .text_color(p.text_muted)
                .hover(move |s| s.text_color(p.text))
                .child(tr("Reset to defaults"))
                .on_click(cx.listener(move |this, _, window, cx| {
                    for (id, default) in &customised {
                        this.set_side_core_option(id, default.clone(), window, cx);
                    }
                }))
        });
        let rows = options.iter().enumerate().map(|(i, o)| {
            let control = match o.kind {
                OptionType::Toggle => {
                    let id = o.id.clone();
                    Toggle::new(format!("side-core-{}", o.id), o.value == true)
                        .on_change(cx.listener(move |this, on: &bool, window, cx| {
                            this.set_side_core_option(&id, (*on).into(), window, cx)
                        }))
                        .into_any_element()
                }
                OptionType::Choice | OptionType::Slider => self.side_core_choice(o, cx),
            };
            v_flex()
                .px(px(12.))
                .py(px(10.))
                .gap(px(6.))
                .when(i > 0, |d| d.border_t_1().border_color(p.border_variant))
                .child(
                    h_flex()
                        .gap(px(12.))
                        .items_start()
                        .child(
                            div()
                                .flex_1()
                                .min_w_0()
                                .text_size(px(13.))
                                .font_weight(FontWeight::MEDIUM)
                                .child(o.label.clone()),
                        )
                        .child(div().flex_shrink_0().child(control)),
                )
                .when_some(o.description.clone(), |d, t| {
                    d.child(
                        div()
                            .text_size(px(12.))
                            .line_height(px(18.))
                            .text_color(p.text_muted)
                            .child(t),
                    )
                })
        });
        Some(
            v_flex()
                .gap(px(8.))
                .child(
                    h_flex()
                        .gap(px(12.))
                        .items_end()
                        .child(
                            v_flex()
                                .flex_1()
                                .min_w_0()
                                .child(
                                    div()
                                        .text_size(px(14.))
                                        .font_weight(FontWeight::MEDIUM)
                                        .child(tr("Swofty")),
                                )
                                .child(
                                    div()
                                        .text_size(px(12.))
                                        .text_color(p.text_placeholder)
                                        .child(trf!(
                                            "Settings of the Swofty Core that loads your {game} addons",
                                            game = game
                                        )),
                                ),
                        )
                        .children(reset),
                )
                .children(refused)
                .when(!options.is_empty(), |d| {
                    d.child(
                        v_flex()
                            .rounded(px(6.))
                            .border_1()
                            .border_color(p.border_variant)
                            .children(rows),
                    )
                })
                .into_any_element(),
        )
    }

    fn side_core_choice(&self, o: &CoreOption, cx: &mut Context<Self>) -> AnyElement {
        let states = o.states();
        let shell = cx.entity().downgrade();
        let id = o.id.clone();
        let current = o.value.clone();
        Button::new(SharedString::from(format!("side-core-{}", o.id)))
            .outline()
            .small()
            .min_w(px(168.))
            .label(o.text(&o.value))
            .dropdown_caret(true)
            .dropdown_menu_with_anchor(Anchor::TopRight, move |mut menu, _, _| {
                for s in &states {
                    let (shell, id, value) = (shell.clone(), id.clone(), s.value.clone());
                    menu = menu.item(
                        PopupMenuItem::new(s.text.clone())
                            .checked(s.value == current)
                            .on_click(move |_, window, cx| {
                                let value = value.clone();
                                shell
                                    .update(cx, |this, cx| this.set_side_core_option(&id, value, window, cx))
                                    .ok();
                            }),
                    );
                }
                menu
            })
            .into_any_element()
    }

    fn side_addon_row(&self, first: bool, a: &Installed, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let m = &a.manifest;
        let id = m.id.clone();
        let icon = a
            .icon
            .as_ref()
            .and_then(|path| std::fs::read(path).ok())
            .map(|bytes| std::sync::Arc::new(Image::from_bytes(ImageFormat::Png, bytes)));
        let icon = match icon {
            Some(image) => div()
                .size(px(34.))
                .flex_shrink_0()
                .rounded(px(8.))
                .overflow_hidden()
                .child(img(image).size_full())
                .into_any_element(),
            None => badge(IconName::Puzzle, 34., p).into_any_element(),
        };
        let author = (!m.author.is_empty()).then(|| trf!("by {author}", author = m.author));
        let conflicts = self.side_conflict_lines(&id, p, cx);
        let used = crate::features::levels::used_text(self.levels_using(&m.id));
        let toggle = {
            let id = id.clone();
            Toggle::new(format!("side-toggle-{id}"), a.enabled).on_change(
                cx.listener(move |this, on: &bool, window, cx| this.set_side_addon(&id, *on, window, cx)),
            )
        };
        let menu = {
            let (shell, dir, id) = (cx.entity().downgrade(), a.dir.clone(), id.clone());
            Button::new(format!("side-menu-{id}"))
                .ghost()
                .icon(IconName::Ellipsis)
                .dropdown_menu_with_anchor(Anchor::TopRight, move |menu, _, _| {
                    let (dir, shell, id) = (dir.clone(), shell.clone(), id.clone());
                    menu.item(
                        PopupMenuItem::new(tr("Open folder"))
                            .icon(IconName::FolderOpen)
                            .on_click(move |_, _, cx| crate::services::reveal::show(&dir, cx)),
                    )
                    .separator()
                    .item(
                        PopupMenuItem::new(tr("Uninstall"))
                            .icon(IconName::Trash)
                            .on_click(move |_, window, cx| {
                                shell
                                    .update(cx, |s, cx| s.confirm_uninstall_side_addon(&id, window, cx))
                                    .ok();
                            }),
                    )
                })
        };
        self.row(first, false, p)
            .child(
                h_flex()
                    .id(SharedString::from(format!("side-row-{id}")))
                    .min_h(px(62.))
                    .px(px(14.))
                    .py(px(8.))
                    .gap(px(12.))
                    .child(icon)
                    .child(
                        v_flex()
                            .flex_1()
                            .min_w_0()
                            .gap(px(2.))
                            .child(
                                h_flex()
                                    .gap(px(8.))
                                    .child(
                                        div()
                                            .text_size(px(14.))
                                            .font_weight(FontWeight::SEMIBOLD)
                                            .when(!a.enabled, |d| d.text_color(p.text_muted))
                                            .child(m.name.clone()),
                                    )
                                    .child(
                                        div()
                                            .text_size(px(12.))
                                            .text_color(p.text_placeholder)
                                            .child(m.version.to_string()),
                                    )
                                    .children(author.map(|a| {
                                        div().text_size(px(12.)).text_color(p.text_placeholder).child(a)
                                    }))
                                    .when(a.level_content, |d| {
                                        d.child(crate::features::levels::level_content_tag(p))
                                    }),
                            )
                            .children(
                                used.map(|u| div().text_size(px(12.)).text_color(p.tab_levels).child(u)),
                            )
                            .children(m.description.clone().map(|d| {
                                div()
                                    .text_size(px(12.))
                                    .text_color(p.text_muted)
                                    .truncate()
                                    .child(d)
                            }))
                            .children(conflicts),
                    )
                    .child(menu)
                    .child(toggle),
            )
            .into_any_element()
    }

    /// A line for each conflict the addon `id` loses in the last build, with a button that gives it the target, and
    /// for each one it has because the player picked it, with a button that takes the pick back.
    fn side_conflict_lines(&self, id: &str, p: Palette, cx: &mut Context<Self>) -> Vec<AnyElement> {
        let Some(side) = self.games.side() else {
            return Vec::new();
        };
        let name_of = |addon: &str| {
            side.listing
                .addons
                .iter()
                .find(|a| a.manifest.id == addon)
                .map_or_else(|| addon.to_owned(), |a| a.manifest.name.clone())
        };
        let mine = |c: &&Conflict| c.lost_by(id) || (c.winner == id && c.by == Won::Pick);
        side.listing
            .conflicts
            .iter()
            .filter(mine)
            .enumerate()
            .map(|(n, c)| {
                let lost = c.lost_by(id);
                let (text, label, pick) = match lost {
                    true => (
                        trf!(
                            "Loses {target} ({registry}) to {winner}",
                            target = c.target,
                            registry = c.registry,
                            winner = name_of(&c.winner)
                        ),
                        tr("Use this one"),
                        Some(id.to_owned()),
                    ),
                    false => (
                        trf!(
                            "Has {target} ({registry}) because you picked it",
                            target = c.target,
                            registry = c.registry
                        ),
                        tr("Undo pick"),
                        None,
                    ),
                };
                let key = c.key();
                let button = Button::new(SharedString::from(format!("side-pick-{id}-{n}")))
                    .ghost()
                    .xsmall()
                    .label(label)
                    .on_click(cx.listener(move |this, _, window, cx| {
                        this.pick_side_conflict(&key, pick.as_deref(), window, cx)
                    }));
                h_flex()
                    .gap(px(6.))
                    .min_w_0()
                    .text_size(px(12.))
                    .text_color(if lost { p.warning } else { p.text_muted })
                    .child(Icon::new(IconName::TriangleAlert).size(px(12.)))
                    .child(div().min_w_0().truncate().child(text))
                    .child(button)
                    .into_any_element()
            })
            .collect()
    }
}
