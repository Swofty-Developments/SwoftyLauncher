//! What the Library shows on top of F1 25's for a game that keeps its addons in its own store: the Swofty card,
//! that changes apply once the game closes, each addon's settings from its manifest and its option records, the
//! conflicts it loses in the last build with a way to pick it, installs from a file or a folder, and the folder the
//! addons are in.

use crate::shell::Shell;
use crate::shell::games::Side;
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
use swofty_core::games::{Conflict, CoreOption, NotReady, Setup, Won};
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
        let shown = side.core.is_some() || !side.core_problems.is_empty() || !side.core_options.is_empty();
        let core = shown.then(|| self.side_core_card(side, p, cx));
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

    /// How many lines [`conflict_lines`] gives the addon `id`.
    pub(crate) fn side_conflicts(&self, id: &str) -> usize {
        self.games.side().map_or(0, |s| {
            conflict_lines(&s.listing.conflicts, id, &|a| a.to_owned()).len()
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

    /// The Swofty card: the Swofty Core that loads the game's addons, its version, its folder and a way to take the
    /// files Play placed back out, why Play would refuse the next build, then the core's own options, each with its
    /// control and description, and Reset to defaults once one differs from its default.
    fn side_core_card(&self, side: &Side, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let game = side.def.info.name;
        let (options, problems) = (&side.core_options, &side.core_problems);
        let refused = (!problems.is_empty()).then(|| {
            Callout::error(problems.join("\n"))
                .icon(IconName::TriangleAlert)
                .title(tr("Play won't start the game until this is fixed"))
        });
        let reset = self.side_reset(&Owner::Core, options, p, cx);
        let rows = (!options.is_empty()).then(|| self.side_option_rows(&Owner::Core, options, p, cx));
        let about = match options.is_empty() {
            true => trf!("The Swofty Core that loads your {game} addons", game = game),
            false => trf!(
                "Settings of the Swofty Core that loads your {game} addons",
                game = game
            ),
        };
        let version = side
            .core_version()
            .map(|v| trf!("Swofty Core {version}", version = v));
        let folder = side.core.clone().map(|dir| {
            Button::new("side-core-folder")
                .ghost()
                .small()
                .icon(IconName::FolderOpen)
                .label(tr("Open folder"))
                .on_click(move |_, _, cx| crate::services::reveal::show(&dir, cx))
        });
        let undo = match &side.made_setup {
            Some(Setup::KeptFiles { outside, .. }) => {
                let game = side.game();
                Some(
                    Button::new("side-core-undo")
                        .outline()
                        .small()
                        .label(match outside {
                            true => tr("Remove addon files"),
                            false => tr("Restore game files"),
                        })
                        .on_click(
                            cx.listener(move |this, _, window, cx| this.undo_side_setup(game, window, cx)),
                        ),
                )
            }
            _ => None,
        };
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
                                h_flex()
                                    .gap(px(8.))
                                    .items_baseline()
                                    .child(
                                        div()
                                            .text_size(px(14.))
                                            .font_weight(FontWeight::MEDIUM)
                                            .child(tr("Swofty")),
                                    )
                                    .children(version.map(|v| {
                                        div().text_size(px(12.)).text_color(p.text_placeholder).child(v)
                                    })),
                            )
                            .child(
                                div()
                                    .text_size(px(12.))
                                    .text_color(p.text_placeholder)
                                    .child(about),
                            ),
                    )
                    .children(reset)
                    .children(folder)
                    .children(undo),
            )
            .children(refused)
            .children(rows)
            .into_any_element()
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

    /// The addon `id`'s lines from [`conflict_lines`], each with its button; its registry and id show on hover.
    pub(crate) fn side_conflict_lines(
        &self,
        id: &str,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> Vec<AnyElement> {
        let Some(side) = self.games.side() else {
            return Vec::new();
        };
        let name_of = |addon: &str| side_name(side, addon);
        conflict_lines(&side.listing.conflicts, id, &name_of)
            .into_iter()
            .enumerate()
            .map(|(n, line)| {
                let raw: SharedString = line.raw.into();
                let key = line.key;
                let button = line.button.map(|(label, pick)| {
                    Button::new(SharedString::from(format!("side-pick-{id}-{n}")))
                        .ghost()
                        .xsmall()
                        .label(label)
                        .on_click(cx.listener(move |this, _, window, cx| {
                            this.pick_side_conflict(&key, pick.as_deref(), window, cx)
                        }))
                });
                h_flex()
                    .gap(px(6.))
                    .items_start()
                    .min_w_0()
                    .text_size(px(12.))
                    .text_color(if line.warn { p.warning } else { p.text_muted })
                    .child(
                        div()
                            .pt(px(2.))
                            .flex_shrink_0()
                            .child(Icon::new(IconName::TriangleAlert).size(px(12.))),
                    )
                    .child(
                        div()
                            .id(SharedString::from(format!("side-conflict-{id}-{n}")))
                            .flex_1()
                            .min_w_0()
                            .child(line.text)
                            .tooltip(move |window, cx| Tooltip::new(raw.clone()).build(window, cx)),
                    )
                    .children(button)
                    .into_any_element()
            })
            .collect()
    }

    /// The native capabilities the side game's addon `id` asks for (F1 Manager 2024's Swofty Std native), for its
    /// row.
    pub(crate) fn side_native(&self, id: &str) -> Vec<String> {
        self.games
            .side()
            .and_then(|side| side.listing.addons.iter().find(|a| a.manifest.id == id))
            .map(|a| a.native.clone())
            .unwrap_or_default()
    }

    /// Why the side game's addon `id` isn't ready to play, though it is whole, a line each, for its row.
    pub(crate) fn side_not_ready(&self, id: &str) -> Vec<String> {
        self.games
            .side()
            .and_then(|side| side.listing.addons.iter().find(|a| a.manifest.id == id))
            .map(|a| a.not_ready.iter().map(not_ready_text).collect())
            .unwrap_or_default()
    }

    /// The warnings of the addon `id`'s conflicts in the last build, for its row: the ones it loses and the track
    /// slots it shares.
    pub(crate) fn side_warnings(&self, id: &str) -> Vec<String> {
        let Some(side) = self.games.side() else {
            return Vec::new();
        };
        let name_of = |addon: &str| side_name(side, addon);
        conflict_lines(&side.listing.conflicts, id, &name_of)
            .into_iter()
            .filter(|l| l.warn)
            .map(|l| l.text)
            .collect()
    }
}

/// The name of the side game's addon `addon`, else its id.
fn side_name(side: &Side, addon: &str) -> String {
    side.listing
        .addons
        .iter()
        .find(|a| a.manifest.id == addon)
        .map_or_else(|| addon.to_owned(), |a| a.manifest.name.clone())
}

/// One conflict as the Library shows it on an addon: what it says, whether it is a warning, and its button, a label
/// and the addon the pick gives the target to (`None` takes the pick back).
#[derive(Debug, PartialEq)]
pub(crate) struct ConflictLine {
    pub(crate) text: String,
    pub(crate) warn: bool,
    pub(crate) button: Option<(&'static str, Option<String>)>,
    pub(crate) key: String,
    pub(crate) raw: String,
}

/// A line for each conflict the addon `id` loses, with Use this one, and for each one it has because the player
/// picked it, with Undo pick. A track slot two addons take shows on both, since only one of the tracks is in the
/// game. The line names the target in words.
pub(crate) fn conflict_lines(
    conflicts: &[Conflict],
    id: &str,
    name_of: &dyn Fn(&str) -> String,
) -> Vec<ConflictLine> {
    let mine =
        |c: &&Conflict| c.lost_by(id) || (c.winner == id && (c.by == Won::Pick || c.registry == "track"));
    conflicts
        .iter()
        .filter(mine)
        .map(|c| {
            let lost = c.lost_by(id);
            let track = c.registry == "track";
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
            let (text, button) = match (lost, track) {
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
            ConflictLine {
                text,
                warn: lost || track,
                button,
                key: c.key(),
                raw: format!("{} {}", c.registry, c.target),
            }
        })
        .collect()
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
    use super::{ConflictLine, conflict_lines, conflict_thing, not_ready_text};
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

    #[test]
    fn two_tracks_in_one_slot_warn_on_both_and_the_one_left_out_can_take_it() {
        let slot = Conflict {
            registry: "track".into(),
            target: "sochi".into(),
            addons: vec!["you.reverse".into(), "me.ricard".into()],
            winner: "me.ricard".into(),
            by: Won::LoadOrder,
        };
        let name = |id: &str| match id {
            "you.reverse" => "Bahrain Reverse".to_owned(),
            "me.ricard" => "Paul Ricard".to_owned(),
            other => other.to_owned(),
        };
        let conflicts = [slot];
        assert_eq!(
            conflict_lines(&conflicts, "you.reverse", &name),
            [ConflictLine {
                text: "Not in the game: Paul Ricard takes the Sochi track slot too. Turn one of them off"
                    .into(),
                warn: true,
                button: Some(("Use this one", Some("you.reverse".into()))),
                key: "track/sochi".into(),
                raw: "track sochi".into(),
            }]
        );
        assert_eq!(
            conflict_lines(&conflicts, "me.ricard", &name),
            [ConflictLine {
                text: "Bahrain Reverse takes the Sochi track slot too and is not in the game. Turn one of them off"
                    .into(),
                warn: true,
                button: None,
                key: "track/sochi".into(),
                raw: "track sochi".into(),
            }]
        );
        assert!(conflict_lines(&conflicts, "someone.else", &name).is_empty());
    }

    #[test]
    fn a_lost_element_offers_the_pick_and_a_picked_one_offers_it_back() {
        let lost = conflict("ui.element", "race.fastest_lap");
        let name = |id: &str| id.to_uppercase();
        let lines = conflict_lines(std::slice::from_ref(&lost), "a", &name);
        assert_eq!(lines[0].text, "Its fastest lap banner is replaced by B's");
        assert_eq!(lines[0].button, Some(("Use this one", Some("a".into()))));
        assert!(conflict_lines(std::slice::from_ref(&lost), "b", &name).is_empty());
        let picked = Conflict {
            by: Won::Pick,
            ..lost
        };
        let lines = conflict_lines(std::slice::from_ref(&picked), "b", &name);
        assert_eq!(
            lines[0].text,
            "Its fastest lap banner is used because you picked it"
        );
        assert!(!lines[0].warn);
        assert_eq!(lines[0].button, Some(("Undo pick", None)));
    }
}
