//! The Library of a game that keeps its addons in its own store: each addon with its switch, its folder and
//! Uninstall, the conflicts it loses with a way to pick it, installs from a file, a folder or a drop, and a clean page
//! when there are none.

use crate::shell::Shell;
use crate::ui::scale::px;
use crate::ui::theme::Palette;
use crate::ui::theme::ScrollArea;
use crate::ui::tokens::space::GUTTER;
use crate::ui::{Callout, EmptyState, PageHeader, Toggle, badge, label};
use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::menu::{DropdownMenu, PopupMenuItem};
use gpui_kit::component::tooltip::Tooltip;
use gpui_kit::component::{Icon, Sizable, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::games::{Conflict, CoreOption, Installed, NotReady, Won};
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
        let split = self.layout.content_width >= crate::features::addons::SPLIT_AT;
        let picked = side
            .open
            .clone()
            .filter(|id| listing.addons.iter().any(|a| &a.manifest.id == id));
        let open = picked.clone().or_else(|| {
            listing
                .addons
                .iter()
                .find(|a| side.addon_options.contains_key(&a.manifest.id))
                .map(|a| a.manifest.id.clone())
        });
        let mut rows: Vec<AnyElement> = Vec::new();
        for (i, a) in listing.addons.iter().enumerate() {
            let selected = split && open.as_ref() == Some(&a.manifest.id);
            let under = (!split && picked.as_ref() == Some(&a.manifest.id))
                .then(|| self.side_addon_panel(a, true, p, cx));
            rows.push(self.side_addon_row(i == 0, a, selected || under.is_some(), under, p, cx));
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
        let list = self.list_under("side-addons", core, rows, p);
        let panel = open
            .filter(|_| split)
            .and_then(|id| listing.addons.iter().find(|a| a.manifest.id == id))
            .map(|a| self.side_addon_panel(a, false, p, cx));
        let body = match panel {
            None => list.into_any_element(),
            Some(panel) => h_flex()
                .flex_1()
                .min_h_0()
                .items_start()
                .child(v_flex().flex_1().min_w_0().h_full().child(list))
                .child(
                    div()
                        .h_full()
                        .flex_shrink_0()
                        .pt(px(4.))
                        .pb(px(24.))
                        .pr(px(GUTTER))
                        .child(panel),
                )
                .into_any_element(),
        };
        v_flex()
            .size_full()
            .child(header)
            .children(waits)
            .child(body)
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

    /// The Swofty card: why Play would refuse the next build, then the game's own core options, each with its control
    /// and description, and Reset to defaults once one differs from its default; none for a game whose core has no
    /// options and nothing wrong.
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
        let reset = self.side_reset(&Owner::Core, options, p, cx);
        let rows = (!options.is_empty()).then(|| self.side_option_rows(&Owner::Core, options, p, cx));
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
                .children(rows)
                .into_any_element(),
        )
    }

    /// Reset to defaults for `options`, once one of them differs from its default.
    fn side_reset(
        &self,
        owner: &Owner,
        options: &[CoreOption],
        p: Palette,
        cx: &mut Context<Self>,
    ) -> Option<Stateful<Div>> {
        let customised: Vec<(String, serde_json::Value)> = options
            .iter()
            .filter(|o| o.value != o.default)
            .map(|o| (o.id.clone(), o.default.clone()))
            .collect();
        if customised.is_empty() {
            return None;
        }
        let owner = owner.clone();
        Some(
            div()
                .id(SharedString::from(format!("{}-reset", owner.key())))
                .flex_shrink_0()
                .cursor_pointer()
                .text_size(px(12.))
                .text_color(p.text_muted)
                .hover(move |s| s.text_color(p.text))
                .child(tr("Reset to defaults"))
                .on_click(cx.listener(move |this, _, window, cx| {
                    for (id, default) in &customised {
                        this.set_side_option(&owner, id, default.clone(), window, cx);
                    }
                })),
        )
    }

    /// `options` in one bordered box, each with its title, its control and its description.
    fn side_option_rows(
        &self,
        owner: &Owner,
        options: &[CoreOption],
        p: Palette,
        cx: &mut Context<Self>,
    ) -> Div {
        let rows = options.iter().enumerate().map(|(i, o)| {
            let control = match o.kind {
                OptionType::Toggle => {
                    let (owner, id) = (owner.clone(), o.id.clone());
                    Toggle::new(format!("{}-{}", owner.key(), o.id), o.value == true)
                        .on_change(cx.listener(move |this, on: &bool, window, cx| {
                            this.set_side_option(&owner, &id, (*on).into(), window, cx)
                        }))
                        .into_any_element()
                }
                OptionType::Choice | OptionType::Slider => self.side_option_choice(owner, o, cx),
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
        v_flex()
            .rounded(px(6.))
            .border_1()
            .border_color(p.border_variant)
            .children(rows)
    }

    fn side_option_choice(&self, owner: &Owner, o: &CoreOption, cx: &mut Context<Self>) -> AnyElement {
        let states = o.states();
        let shell = cx.entity().downgrade();
        let (owner, id) = (owner.clone(), o.id.clone());
        let current = o.value.clone();
        Button::new(SharedString::from(format!("{}-{}", owner.key(), o.id)))
            .outline()
            .small()
            .min_w(px(168.))
            .label(o.text(&o.value))
            .dropdown_caret(true)
            .dropdown_menu_with_anchor(Anchor::TopRight, move |mut menu, _, _| {
                for s in &states {
                    let (shell, owner, id, value) =
                        (shell.clone(), owner.clone(), id.clone(), s.value.clone());
                    menu = menu.item(
                        PopupMenuItem::new(s.text.clone())
                            .checked(s.value == current)
                            .on_click(move |_, window, cx| {
                                let value = value.clone();
                                shell
                                    .update(cx, |this, cx| {
                                        this.set_side_option(&owner, &id, value, window, cx)
                                    })
                                    .ok();
                            }),
                    );
                }
                menu
            })
            .into_any_element()
    }

    fn set_side_option(
        &mut self,
        owner: &Owner,
        id: &str,
        value: serde_json::Value,
        window: &mut Window,
        cx: &mut Context<Self>,
    ) {
        match owner {
            Owner::Core => self.set_side_core_option(id, value, window, cx),
            Owner::Addon(addon) => self.set_side_addon_option(addon, id, value, window, cx),
        }
    }

    /// The open addon's panel: its name and what it is over its settings beside the list on wide pages, or only
    /// its settings under its row (`inline`) on narrow ones.
    fn side_addon_panel(
        &self,
        a: &Installed,
        inline: bool,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> AnyElement {
        let m = &a.manifest;
        let options = self
            .games
            .side()
            .and_then(|s| s.addon_options.get(&m.id))
            .cloned()
            .unwrap_or_default();
        let owner = Owner::Addon(m.id.clone());
        let settings = match options.is_empty() {
            true => div()
                .text_size(px(12.))
                .text_color(p.text_muted)
                .child(trf!("{addon} has no settings.", addon = m.name))
                .into_any_element(),
            false => {
                let applies = match a.enabled {
                    true => tr("Changes apply the next time the game starts").to_owned(),
                    false => trf!("Changes apply once {addon} is on", addon = m.name),
                };
                v_flex()
                    .gap(px(8.))
                    .child(
                        h_flex()
                            .gap(px(12.))
                            .child(
                                div()
                                    .flex_1()
                                    .min_w_0()
                                    .text_size(px(12.))
                                    .text_color(p.text_placeholder)
                                    .child(applies),
                            )
                            .children(self.side_reset(&owner, &options, p, cx)),
                    )
                    .child(self.side_option_rows(&owner, &options, p, cx))
                    .into_any_element()
            }
        };
        if inline {
            return v_flex()
                .px(px(20.))
                .pt(px(14.))
                .pb(px(18.))
                .bg(p.surface)
                .border_t_1()
                .border_color(p.border_variant)
                .child(settings)
                .into_any_element();
        }
        let author = (!m.author.is_empty()).then(|| trf!("by {author}", author = m.author));
        let head = v_flex()
            .flex_shrink_0()
            .px(px(18.))
            .pt(px(16.))
            .pb(px(14.))
            .gap(px(6.))
            .border_b_1()
            .border_color(p.border_variant)
            .child(
                h_flex()
                    .gap(px(8.))
                    .items_baseline()
                    .child(
                        div()
                            .min_w_0()
                            .truncate()
                            .text_size(px(16.))
                            .font_weight(FontWeight::SEMIBOLD)
                            .child(m.name.clone()),
                    )
                    .child(
                        div()
                            .flex_shrink_0()
                            .text_size(px(12.))
                            .text_color(p.text_placeholder)
                            .child(m.version.to_string()),
                    )
                    .children(author.map(|a| {
                        div()
                            .flex_shrink_0()
                            .text_size(px(12.))
                            .text_color(p.text_placeholder)
                            .child(a)
                    })),
            )
            .children(m.description.clone().filter(|d| !d.trim().is_empty()).map(|d| {
                div()
                    .text_size(px(12.))
                    .line_height(px(18.))
                    .text_color(p.text_muted)
                    .child(d)
            }));
        v_flex()
            .w(px(crate::features::addons::panel_fit::panel_width(
                self.layout.content_width,
            )))
            .flex_shrink_0()
            .h_full()
            .rounded(px(8.))
            .border_1()
            .border_color(p.border)
            .bg(p.surface)
            .overflow_hidden()
            .child(head)
            .child(
                div().flex_1().min_h_0().child(
                    v_flex()
                        .size_full()
                        .p(px(18.))
                        .gap(px(10.))
                        .child(label(tr("SETTINGS"), p))
                        .child(settings)
                        .scroll_y(SharedString::from(format!("side-panel-{}", m.id))),
                ),
            )
            .into_any_element()
    }

    fn side_addon_row(
        &self,
        first: bool,
        a: &Installed,
        selected: bool,
        under: Option<AnyElement>,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> AnyElement {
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
        let stock = a.not_ready.iter().map(|why| {
            h_flex()
                .gap(px(6.))
                .min_w_0()
                .text_size(px(12.))
                .text_color(p.warning)
                .child(Icon::new(IconName::TriangleAlert).size(px(12.)))
                .child(div().min_w_0().truncate().child(not_ready_text(why)))
                .into_any_element()
        });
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
        let open = id.clone();
        self.row(first, false, p)
            .child(
                h_flex()
                    .id(SharedString::from(format!("side-row-{id}")))
                    .relative()
                    .min_h(px(62.))
                    .px(px(14.))
                    .py(px(8.))
                    .gap(px(12.))
                    .cursor_pointer()
                    .map(|d| match selected {
                        true => d.bg(p.selected).child(
                            div()
                                .absolute()
                                .left_0()
                                .top_0()
                                .bottom_0()
                                .w(px(3.))
                                .bg(p.accent),
                        ),
                        false => d.hover(move |s| s.bg(p.hover)),
                    })
                    .on_click(cx.listener(move |this, _, _, cx| this.open_side_addon(&open, cx)))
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
                            .children(stock)
                            .children(conflicts),
                    )
                    .child(menu)
                    .child(toggle),
            )
            .children(under)
            .into_any_element()
    }

    /// A line for each conflict the addon `id` loses in the last build, with a button that gives it the target, and
    /// for each one it has because the player picked it, with a button that takes the pick back. A track slot two
    /// addons take shows on both, since only one of the tracks is in the game. The line names the target in words;
    /// its registry and id show on hover.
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
        let mine =
            |c: &&Conflict| c.lost_by(id) || (c.winner == id && (c.by == Won::Pick || c.registry == "track"));
        side.listing
            .conflicts
            .iter()
            .filter(mine)
            .enumerate()
            .map(|(n, c)| {
                let lost = c.lost_by(id);
                let thing = conflict_thing(c);
                let others = || {
                    c.addons
                        .iter()
                        .filter(|a| **a != c.winner)
                        .map(|a| name_of(a.as_str()))
                        .collect::<Vec<_>>()
                        .join(", ")
                };
                let picked = (c.by == Won::Pick).then(|| (tr("Undo pick"), None));
                let (text, button) = match (lost, c.registry == "track") {
                    (true, true) => (
                        trf!(
                            "Not in the game: {winner} takes the {thing} too. Turn one of them off",
                            winner = name_of(&c.winner),
                            thing = thing
                        ),
                        Some((tr("Use this one"), Some(id.to_owned()))),
                    ),
                    (true, false) => (
                        trf!(
                            "Its {thing} is replaced by {winner}'s",
                            thing = thing,
                            winner = name_of(&c.winner)
                        ),
                        Some((tr("Use this one"), Some(id.to_owned()))),
                    ),
                    (false, true) => (
                        trf!(
                            "{others} takes the {thing} too and is not in the game. Turn one of them off",
                            others = others(),
                            thing = thing
                        ),
                        picked,
                    ),
                    (false, false) => (
                        trf!("Its {thing} is used because you picked it", thing = thing),
                        picked,
                    ),
                };
                let raw: SharedString = format!("{} {}", c.registry, c.target).into();
                let key = c.key();
                let button = button.map(|(label, pick)| {
                    Button::new(SharedString::from(format!("side-pick-{id}-{n}")))
                        .ghost()
                        .xsmall()
                        .label(label)
                        .on_click(cx.listener(move |this, _, window, cx| {
                            this.pick_side_conflict(&key, pick.as_deref(), window, cx)
                        }))
                });
                let warn = lost || c.registry == "track";
                h_flex()
                    .gap(px(6.))
                    .min_w_0()
                    .text_size(px(12.))
                    .text_color(if warn { p.warning } else { p.text_muted })
                    .child(Icon::new(IconName::TriangleAlert).size(px(12.)))
                    .child(
                        div()
                            .id(SharedString::from(format!("side-conflict-{id}-{n}")))
                            .min_w_0()
                            .truncate()
                            .child(text)
                            .tooltip(move |window, cx| Tooltip::new(raw.clone()).build(window, cx)),
                    )
                    .children(button)
                    .into_any_element()
            })
            .collect()
    }
}

/// Whose options a control in the Library sets: the game's own core's, or one addon's.
#[derive(Clone)]
enum Owner {
    Core,
    Addon(String),
}

impl Owner {
    /// What the ids of its controls start with.
    fn key(&self) -> String {
        match self {
            Owner::Core => "side-core".to_owned(),
            Owner::Addon(addon) => format!("side-option-{addon}"),
        }
    }
}

/// What a conflict is over, in words: the element's title for a screen element, else its id read as words with
/// the kind of thing the registry holds.
fn conflict_thing(c: &Conflict) -> String {
    let words = words(&c.target);
    match c.registry.as_str() {
        "ui.element" => swofty_core::games::f1_manager_24::elements::title(&c.target)
            .map(lower_first)
            .unwrap_or_else(|| trf!("{element} element", element = words)),
        "ui.file" => trf!(
            "screen file {file}",
            file = c.target.rsplit('/').next().unwrap_or(&c.target)
        ),
        "track" => trf!("{slot} track slot", slot = title(&words)),
        "movie" => trf!("{movie} movie", movie = words),
        "string" => trf!("{text} text", text = words),
        "image" => trf!("{image} image", image = words),
        "font" => trf!("{font} font", font = words),
        "menu.page" => trf!("{page} page in the SWOFTY menu", page = words),
        "menu.entry" => trf!("{entry} button in the SWOFTY menu", entry = words),
        "option" => trf!("{option} setting", option = words),
        "db" => trf!("{change} database change", change = words),
        _ => words,
    }
}

/// The last part of an id with its underscores and dashes as spaces: `race.fastest_lap` reads "fastest lap".
fn words(id: &str) -> String {
    id.rsplit(['.', '/'])
        .next()
        .unwrap_or(id)
        .replace(['_', '-'], " ")
}

/// What the Library says on an addon that isn't ready to play: a track in a stock track's own slot replaces that
/// track in every career, and a track with an id of its own needs what this launcher doesn't have yet.
fn not_ready_text(why: &NotReady) -> String {
    match why {
        NotReady::StockTrack(slot) => trf!(
            "Not ready: it replaces {track} in every career, the ones you have too",
            track = title(&words(slot))
        ),
        NotReady::NewTrackId(id) => trf!(
            "Not ready: its track has the id {id} of its own, which this launcher can't add to the game yet",
            id = id
        ),
    }
}

/// `words` with each word's first letter upper case: a track slot's id reads "Paul Ricard".
fn title(words: &str) -> String {
    words
        .split(' ')
        .map(|w| {
            let mut chars = w.chars();
            chars
                .next()
                .map(|first| first.to_uppercase().chain(chars).collect())
                .unwrap_or_default()
        })
        .collect::<Vec<String>>()
        .join(" ")
}

/// `text` with its first letter lower case, unless it starts an abbreviation such as DRS.
fn lower_first(text: &str) -> String {
    let mut chars = text.chars();
    match (chars.next(), chars.next()) {
        (Some(first), Some(second)) if !second.is_uppercase() => {
            first.to_lowercase().chain(text.chars().skip(1)).collect()
        }
        _ => text.to_owned(),
    }
}

#[cfg(test)]
mod tests {
    use super::{conflict_thing, not_ready_text};
    use swofty_core::games::NotReady;
    use swofty_core::games::{Conflict, Won};

    fn conflict(registry: &str, target: &str) -> Conflict {
        Conflict {
            registry: registry.into(),
            target: target.into(),
            addons: vec!["a".into(), "b".into()],
            winner: "b".into(),
            by: Won::LoadOrder,
        }
    }

    #[test]
    fn a_track_in_a_stock_slot_is_not_ready() {
        assert_eq!(
            not_ready_text(&NotReady::StockTrack("spa_francorchamps".into())),
            "Not ready: it replaces Spa Francorchamps in every career, the ones you have too"
        );
        assert_eq!(
            not_ready_text(&NotReady::NewTrackId(29)),
            "Not ready: its track has the id 29 of its own, which this launcher can't add to the game yet"
        );
    }

    #[test]
    fn a_conflict_names_its_target_in_words() {
        assert_eq!(
            conflict_thing(&conflict("ui.element", "race.fastest_lap")),
            "fastest lap banner"
        );
        assert_eq!(
            conflict_thing(&conflict("ui.element", "race.drs_banner")),
            "DRS banner"
        );
        assert_eq!(
            conflict_thing(&conflict("ui.element", "race.new_thing")),
            "new thing element"
        );
        assert_eq!(conflict_thing(&conflict("movie", "startup")), "startup movie");
        assert_eq!(
            conflict_thing(&conflict("track", "paul_ricard")),
            "Paul Ricard track slot"
        );
        assert_eq!(
            conflict_thing(&conflict("ui.file", "swofty/addons/x/css/main.css")),
            "screen file main.css"
        );
        assert_eq!(
            conflict_thing(&conflict("weather.preset", "big_storm")),
            "big storm"
        );
    }
}
