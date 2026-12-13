//! What the Library shows on top of F1 25's for a game that keeps its addons in its own store: the Swofty card,
//! that changes apply once the game closes, each addon's settings from its manifest and its option records, the
//! conflicts it loses in the last build with a way to pick it, installs from a file or a folder, and the folder the
//! addons are in.

use crate::shell::Shell;
use crate::ui::scale::px;
use crate::ui::theme::Palette;
use crate::ui::tokens::space::GUTTER;
use crate::ui::{Callout, Toggle};
use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::menu::{DropdownMenu, PopupMenuItem};
use gpui_kit::component::tooltip::Tooltip;
use gpui_kit::component::{Icon, Sizable, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::games::{Conflict, CoreOption, Won};
use swofty_core::manifest::OptionType;
use swofty_i18n::{tr, trf};

impl Shell {
    pub(crate) fn side_install_button(
        &self,
        id: &'static str,
        cx: &mut Context<Self>,
    ) -> impl IntoElement + use<> {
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

    /// What shows over the list: that changes apply once the game closes while it runs, and the Swofty card.
    pub(crate) fn side_library_notes(&self, p: Palette, cx: &mut Context<Self>) -> Vec<AnyElement> {
        let Some(side) = self.games.side() else {
            return Vec::new();
        };
        let name = side.def.info.name;
        let waits = side.waits.then(|| {
            Callout::info(trf!(
                "{game} is running. The addon changes you made apply when it closes.",
                game = name
            ))
            .icon(IconName::Clock)
            .title(tr("Applies when the game closes"))
            .into_any_element()
        });
        let core = self.side_core_card(name, &side.core_options, &side.core_problems, p, cx);
        waits
            .into_iter()
            .chain(core)
            .map(|e| div().px(px(GUTTER)).pb(px(12.)).child(e).into_any_element())
            .collect()
    }

    /// The folder the addons are in, under the list.
    pub(crate) fn side_folder_line(&self, p: Palette) -> Option<AnyElement> {
        let side = self.games.side()?;
        let folder = side.shelf.addons_dir(&self.store.root);
        Some(
            div()
                .px(px(GUTTER))
                .pb(px(14.))
                .text_size(px(12.))
                .text_color(p.text_placeholder)
                .child(trf!("Installed in {folder}", folder = folder.display()))
                .into_any_element(),
        )
    }

    /// Opens the folder the addons are in.
    pub(crate) fn side_open_folder_button(&self) -> Option<Button> {
        let side = self.games.side()?;
        let folder = side.shelf.addons_dir(&self.store.root);
        Some(
            Button::new("side-open-folder")
                .ghost()
                .icon(IconName::FolderOpen)
                .label(tr("Open folder"))
                .on_click(move |_, _, cx| {
                    std::fs::create_dir_all(&folder).ok();
                    crate::services::reveal::show(&folder, cx);
                }),
        )
    }

    /// How many settings the addon `id` has, from its manifest and its option records.
    pub(crate) fn side_settings_count(&self, id: &str) -> usize {
        self.games
            .side()
            .and_then(|s| s.addon_options.get(id))
            .map_or(0, Vec::len)
    }

    /// The settings of the addon `id`: when they apply, Reset to defaults once one differs, and each one's control.
    pub(crate) fn side_addon_settings(&self, id: &str, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let Some(side) = self.games.side() else {
            return div().into_any_element();
        };
        let Some(a) = side.listing.addons.iter().find(|a| a.manifest.id == id) else {
            return div().into_any_element();
        };
        let m = &a.manifest;
        let options = side.addon_options.get(id).cloned().unwrap_or_default();
        if options.is_empty() {
            return div()
                .text_size(px(12.))
                .text_color(p.text_muted)
                .child(trf!("{addon} has no settings.", addon = m.name))
                .into_any_element();
        }
        let owner = Owner::Addon(m.id.clone());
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

    /// How many conflicts of the last build the addon `id` loses.
    pub(crate) fn side_lost(&self, id: &str) -> usize {
        self.games.side().map_or(0, |s| {
            s.listing.conflicts.iter().filter(|c| c.lost_by(id)).count()
        })
    }

    /// How many conflicts of the last build the addon `id` loses or wins by the player's pick.
    pub(crate) fn side_conflicts(&self, id: &str) -> usize {
        self.games.side().map_or(0, |s| {
            s.listing
                .conflicts
                .iter()
                .filter(|c| c.lost_by(id) || (c.winner == id && c.by == Won::Pick))
                .count()
        })
    }

    /// The addon's conflicts in the last build, each with Use this one or Undo pick.
    pub(crate) fn side_conflicts_block(&self, id: &str, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let lines = self.side_conflict_lines(id, p, cx);
        v_flex()
            .gap(px(8.))
            .child(crate::ui::label(tr("CONFLICTS"), p))
            .map(|d| match lines.is_empty() {
                true => d.child(
                    div()
                        .text_size(px(13.))
                        .text_color(p.text_muted)
                        .child(tr("No conflicts with other addons")),
                ),
                false => d.children(lines),
            })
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

    /// A line for each conflict the addon `id` loses in the last build, with a button that gives it the target, and
    /// for each one it has because the player picked it, with a button that takes the pick back. The line names
    /// the target in words; its registry and id show on hover.
    pub(crate) fn side_conflict_lines(
        &self,
        id: &str,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> Vec<AnyElement> {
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
                let thing = conflict_thing(c);
                let (text, label, pick) = match lost {
                    true => (
                        trf!(
                            "Its {thing} is replaced by {winner}'s",
                            thing = thing,
                            winner = name_of(&c.winner)
                        ),
                        tr("Use this one"),
                        Some(id.to_owned()),
                    ),
                    false => (
                        trf!("Its {thing} is used because you picked it", thing = thing),
                        tr("Undo pick"),
                        None,
                    ),
                };
                let raw: SharedString = format!("{} {}", c.registry, c.target).into();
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
                    .child(
                        div()
                            .id(SharedString::from(format!("side-conflict-{id}-{n}")))
                            .min_w_0()
                            .truncate()
                            .child(text)
                            .tooltip(move |window, cx| Tooltip::new(raw.clone()).build(window, cx)),
                    )
                    .child(button)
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
        "track" => trf!("{track} track", track = words),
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
    use super::conflict_thing;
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
            conflict_thing(&conflict("ui.file", "swofty/addons/x/css/main.css")),
            "screen file main.css"
        );
        assert_eq!(
            conflict_thing(&conflict("weather.preset", "big_storm")),
            "big storm"
        );
    }
}
