use super::model::{Facet, Group, State, chosen, flip, pick};
use crate::services::library::Type;
use crate::services::library::{AddonItem, Source};
use crate::shell::Shell;
use crate::ui::Segmented;
use crate::ui::scale::{Hit, px};
use crate::ui::theme::Palette;
use crate::ui::tokens::space::GUTTER;
use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::input::Input;
use gpui_kit::component::menu::{DropdownMenu, PopupMenuItem};
use gpui_kit::component::{Icon, Selectable, h_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::manifest::Category;
use swofty_i18n::{tr, trf};

/// The height of the toolbar's controls, the same as the state segments.
const CONTROL_H: f32 = 34.;

pub(super) fn matches_query(m: &AddonItem, query: &str) -> bool {
    if query.is_empty() {
        return true;
    }
    let man = &m.manifest;
    [
        Some(&man.name),
        Some(&man.id),
        Some(&man.author),
        man.description.as_ref(),
    ]
    .into_iter()
    .flatten()
    .any(|s| s.to_lowercase().contains(query))
}

/// What a select shows for the facets chosen in it: "All" when none, the one's name, or how many.
pub(super) fn select_label(all: &str, chosen: &[Facet]) -> String {
    match chosen {
        [] => all.to_owned(),
        [one] => one.label().to_owned(),
        many => trf!("{count} chosen", count = many.len()),
    }
}

/// A segment's label with its count, as "Updates (3)", or just the name at zero.
pub(super) fn counted(label: &str, n: usize) -> String {
    match n {
        0 => label.to_owned(),
        n => format!("{label} ({n})"),
    }
}

impl Shell {
    pub(super) fn matches_facet(&self, m: &AddonItem, f: Facet) -> bool {
        match f {
            Facet::Category(c) => m.category() == c,
            Facet::Type(t) => m.manifest.kind.iter().any(|k| Type::of(*k) == t),
            Facet::Source(s) => m.source == s,
            Facet::State(State::On) => self.addon_on(m),
            Facet::State(State::Off) => !self.addon_on(m),
            Facet::State(State::Update) => self.update_ready(m),
            Facet::State(State::Problems) => self.has_problem(m),
            Facet::Conflicts => !self.live_pairs(m).is_empty(),
        }
    }

    /// Whether the list flags `m`: a load order problem, a note from the last session, a withdrawn
    /// version, a track left out, skipped removals or an import kept separate.
    pub(super) fn has_problem(&self, m: &AddonItem) -> bool {
        let id = m.manifest.id.as_str();
        !self.problems_for(id).is_empty()
            || self.addons.status.get(id).is_some_and(|l| !l.is_empty())
            || self.withdrawn_note(m).is_some()
            || !m.left_out.is_empty()
            || self.stock_removals(m) > 0
            || self.kept_separate(m).is_some()
    }

    pub(super) fn passes(&self, m: &AddonItem, query: &str, except: Option<Group>) -> bool {
        matches_query(m, query)
            && Group::ALL.into_iter().filter(|g| Some(*g) != except).all(|g| {
                let mut chosen = self.addons.facets.iter().filter(|f| f.group() == g).peekable();
                chosen.peek().is_none() || chosen.any(|f| self.matches_facet(m, *f))
            })
    }

    /// How many listed addons pass the search and the other groups' filters and match `f`.
    fn addon_facet_count(&self, query: &str, f: Facet) -> usize {
        self.library
            .listed()
            .filter(|m| self.passes(m, query, Some(f.group())) && self.matches_facet(m, f))
            .count()
    }

    /// The row over the list: search, the state segments, the Category, Source and More filters
    /// selects, and New folder on the right.
    pub(super) fn toolbar(&self, query: &str, p: Palette, cx: &mut Context<Self>) -> Div {
        let items: Vec<&AddonItem> = self.library.listed().collect();
        let vanilla = self.vanilla();
        let search = div().w(px(280.)).flex_shrink_0().child(
            Styled::h(Input::new(&self.addons.search).cleanable(true), px(CONTROL_H)).prefix(
                Icon::new(IconName::Search)
                    .size(px(14.))
                    .text_color(p.text_placeholder),
            ),
        );
        let states = (!vanilla).then(|| self.state_segments(query, p, cx));
        let categories: Vec<Facet> = Category::ALL
            .into_iter()
            .map(|c| Facet::Category(Some(c)))
            .chain([Facet::Category(None)])
            .filter(|f| self.addons.facets.contains(f) || items.iter().any(|m| self.matches_facet(m, *f)))
            .collect();
        let sources: Vec<Facet> = Source::ALL.into_iter().map(Facet::Source).collect();
        let category = self.facet_select(
            "addons-category",
            tr("All categories"),
            (Group::Category, categories),
            query,
            cx,
        );
        let source = self.facet_select(
            "addons-source",
            tr("All sources"),
            (Group::Source, sources),
            query,
            cx,
        );
        let clear = (!self.addons.facets.is_empty() || !query.is_empty()).then(|| {
            Button::new("filters-clear")
                .ghost()
                .h(px(CONTROL_H))
                .label(tr("Clear"))
                .on_click(cx.listener(|this, _, _, cx| {
                    this.addons.facets.clear();
                    this.addons.clear_search(cx);
                    cx.notify();
                }))
        });
        h_flex()
            .px(px(GUTTER))
            .pb(px(12.))
            .gap(px(8.))
            .flex_wrap()
            .flex_shrink_0()
            .items_center()
            .child(search)
            .children(states)
            .child(category)
            .child(source)
            .child(self.more_filters(query, cx))
            .children(clear)
            .child(div().flex_1())
            .when(!vanilla, |d| {
                d.child(
                    Button::new("new-folder")
                        .ghost()
                        .tap_sm()
                        .icon(IconName::FolderPlus)
                        .label(tr("New folder"))
                        .on_click(cx.listener(|this, _, window, cx| this.new_folder(window, cx))),
                )
            })
    }
}

impl Shell {
    fn state_segments(&self, query: &str, p: Palette, cx: &mut Context<Self>) -> Segmented {
        let current = chosen(&self.addons.facets, Group::State);
        let shell = cx.entity().downgrade();
        let choose = move |f: Option<Facet>| {
            let shell = shell.clone();
            move |_: &mut Window, cx: &mut App| {
                shell
                    .update(cx, |this, cx| {
                        pick(&mut this.addons.facets, Group::State, f);
                        cx.notify();
                    })
                    .ok();
            }
        };
        let all = Segmented::new("addons-state", p).item(tr("All"), current.is_empty(), choose(None));
        State::ALL.into_iter().fold(all, |seg, s| {
            let f = Facet::State(s);
            let label = match s {
                State::Update | State::Problems => counted(s.label(), self.addon_facet_count(query, f)),
                _ => s.label().to_owned(),
            };
            seg.item(label, current == [f], choose(Some(f)))
        })
    }

    /// A select of one facet of `group` from `facets`, or none of them.
    fn facet_select(
        &self,
        id: &'static str,
        all: &'static str,
        (group, facets): (Group, Vec<Facet>),
        query: &str,
        cx: &mut Context<Self>,
    ) -> AnyElement {
        let current = chosen(&self.addons.facets, group);
        let options: Vec<(Facet, String, bool)> = facets
            .into_iter()
            .map(|f| {
                let n = self.addon_facet_count(query, f);
                (f, format!("{} · {n}", f.label()), current.contains(&f))
            })
            .collect();
        let shell = cx.entity().downgrade();
        Button::new(id)
            .outline()
            .h(px(CONTROL_H))
            .selected(!current.is_empty())
            .label(select_label(all, &current))
            .dropdown_caret(true)
            .dropdown_menu_with_anchor(Anchor::TopLeft, move |menu, _, _| {
                let reset = shell.clone();
                let menu = menu.item(
                    PopupMenuItem::new(all)
                        .checked(options.iter().all(|(_, _, on)| !on))
                        .on_click(move |_, _, cx| {
                            reset
                                .update(cx, |this, cx| {
                                    pick(&mut this.addons.facets, group, None);
                                    cx.notify();
                                })
                                .ok();
                        }),
                );
                options.iter().fold(menu, |menu, (f, label, on)| {
                    let (shell, f) = (shell.clone(), *f);
                    menu.item(
                        PopupMenuItem::new(label.clone())
                            .checked(*on)
                            .on_click(move |_, _, cx| {
                                shell
                                    .update(cx, |this, cx| {
                                        pick(&mut this.addons.facets, group, Some(f));
                                        cx.notify();
                                    })
                                    .ok();
                            }),
                    )
                })
            })
            .into_any_element()
    }

    /// Type and Has conflicts, which pick several at once.
    fn more_filters(&self, query: &str, cx: &mut Context<Self>) -> AnyElement {
        let options: Vec<(Facet, String, bool)> = Type::ALL
            .into_iter()
            .map(Facet::Type)
            .chain((!self.vanilla()).then_some(Facet::Conflicts))
            .map(|f| {
                let n = self.addon_facet_count(query, f);
                (f, format!("{} · {n}", f.label()), self.addons.facets.contains(&f))
            })
            .collect();
        let active = options.iter().filter(|(_, _, on)| *on).count();
        let shell = cx.entity().downgrade();
        Button::new("addons-more-filters")
            .outline()
            .h(px(CONTROL_H))
            .selected(active > 0)
            .icon(IconName::SlidersHorizontal)
            .label(counted(tr("More filters"), active))
            .dropdown_menu_with_anchor(Anchor::TopLeft, move |menu, _, _| {
                let menu = menu.item(PopupMenuItem::label(tr("TYPE")));
                options.iter().fold(menu, |menu, (f, label, on)| {
                    let (shell, f) = (shell.clone(), *f);
                    let menu = match f {
                        Facet::Conflicts => menu.separator(),
                        _ => menu,
                    };
                    menu.item(
                        PopupMenuItem::new(label.clone())
                            .checked(*on)
                            .on_click(move |_, _, cx| {
                                shell
                                    .update(cx, |this, cx| {
                                        flip(&mut this.addons.facets, f);
                                        cx.notify();
                                    })
                                    .ok();
                            }),
                    )
                })
            })
            .into_any_element()
    }
}

#[cfg(test)]
mod tests {
    use super::{counted, select_label};
    use crate::features::addons::model::Facet;
    use crate::services::library::Source;

    #[test]
    fn a_select_names_its_one_choice_or_counts_several() {
        assert_eq!(select_label("All sources", &[]), "All sources");
        assert_eq!(
            select_label("All sources", &[Facet::Source(Source::Builtin)]),
            "Built in"
        );
        assert_eq!(
            select_label(
                "All sources",
                &[Facet::Source(Source::Builtin), Facet::Source(Source::DbEditor)]
            ),
            "2 chosen"
        );
    }

    #[test]
    fn a_segment_shows_its_count_only_above_zero() {
        assert_eq!(counted("Updates", 0), "Updates");
        assert_eq!(counted("Updates", 3), "Updates (3)");
    }
}
