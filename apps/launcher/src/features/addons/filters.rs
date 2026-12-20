use super::model::{Facet, Group, Sort, State, chosen, flip, pick};
use crate::services::library::Type;
use crate::services::library::{AddonItem, Source};
use crate::shell::Shell;
use crate::ui::Segmented;
use crate::ui::kit;
use crate::ui::scale::px;
use crate::ui::theme::{Palette, palette};
use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::input::Input;
use gpui_kit::component::menu::{DropdownMenu, PopupMenu, PopupMenuItem};
use gpui_kit::component::{Icon, Side, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::manifest::Category;
use swofty_i18n::{tr, trf};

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
        self.lib()
            .listed()
            .filter(|m| self.passes(m, query, Some(f.group())) && self.matches_facet(m, f))
            .count()
    }

    /// Over the list: the search, the state segments with their counts and the filter button, which holds the sort
    /// order, categories, types and sources. A narrow list puts the segments on a row of their own.
    pub(super) fn toolbar(&self, query: &str, p: Palette, cx: &mut Context<Self>) -> Div {
        let wide = self.addons.list_w >= 740.;
        let search = kit::find(
            Input::new(&self.addons.search).appearance(false).cleanable(true),
            false,
            p,
        );
        let top = h_flex()
            .gap(px(8.))
            .items_center()
            .child(div().flex_1().min_w_0().child(search))
            .when(wide && !self.vanilla(), |d| {
                d.child(self.state_segments(query, false, p, cx))
            })
            .child(self.filter_button(query, p, cx));
        v_flex()
            .p(px(14.))
            .gap(px(10.))
            .flex_shrink_0()
            .child(top)
            .when(!wide && !self.vanilla(), |d| {
                d.child(self.state_segments(query, true, p, cx))
            })
    }

    fn state_segments(&self, query: &str, fill: bool, p: Palette, cx: &mut Context<Self>) -> Segmented {
        let current = chosen(&self.addons.facets, Group::State);
        let all = self
            .lib()
            .listed()
            .filter(|m| self.passes(m, query, Some(Group::State)))
            .count();
        let shell = cx.entity().downgrade();
        let set = move |f: Option<Facet>| {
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
        let seg = Segmented::new("addons-state", p).track(p.background).item_count(
            tr("All"),
            all.to_string(),
            current.is_empty(),
            set(None),
        );
        let seg = State::ALL.into_iter().fold(seg, |seg, s| {
            let f = Facet::State(s);
            let n = self.addon_facet_count(query, f);
            if s == State::Problems && n == 0 && !current.contains(&f) {
                return seg;
            }
            seg.item_count(s.label(), n.to_string(), current == [f], set(Some(f)))
        });
        if fill { seg.fill() } else { seg }
    }

    fn filter_button(&self, query: &str, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let sort = self.addons.sort;
        let active = sort != Sort::LoadOrder || self.addons.facets.iter().any(|f| f.group() != Group::State);
        let categories: Vec<(Facet, usize, bool)> = Category::ALL
            .into_iter()
            .map(|c| Facet::Category(Some(c)))
            .chain([Facet::Category(None)])
            .map(|f| {
                (
                    f,
                    self.addon_facet_count(query, f),
                    self.addons.facets.contains(&f),
                )
            })
            .filter(|(_, n, on)| *n > 0 || *on)
            .collect();
        let types: Vec<(Facet, usize, bool)> = Type::ALL
            .into_iter()
            .map(Facet::Type)
            .chain((!self.vanilla()).then_some(Facet::Conflicts))
            .map(|f| {
                (
                    f,
                    self.addon_facet_count(query, f),
                    self.addons.facets.contains(&f),
                )
            })
            .collect();
        let sources: Vec<(Facet, usize, bool)> = Source::ALL
            .into_iter()
            .map(Facet::Source)
            .map(|f| {
                (
                    f,
                    self.addon_facet_count(query, f),
                    self.addons.facets.contains(&f),
                )
            })
            .collect();
        let any_filter = !self.addons.facets.is_empty() || !query.is_empty();
        let shell = cx.entity().downgrade();
        Button::new("addons-filter")
            .outline()
            .h(px(40.))
            .w(px(40.))
            .icon(IconName::ListFilter)
            .tooltip(tr("Sort and filter"))
            .when(active, |b| b.bg(p.accent.opacity(0.16)).text_color(p.accent_hi))
            .dropdown_menu_with_anchor(Anchor::TopRight, move |menu, _, _| {
                let mut menu = menu.min_w(px(240.)).check_side(Side::Right);
                for s in Sort::ALL {
                    let shell = shell.clone();
                    let icon = match s {
                        Sort::LoadOrder => IconName::ListOrdered,
                        Sort::Name => IconName::ArrowDownAZ,
                        Sort::Author => IconName::UserRound,
                        Sort::OnFirst => IconName::Power,
                    };
                    menu = menu.item(menu_row(icon, trf_sort(s), None).checked(s == sort).on_click(
                        move |_, _, cx| {
                            shell
                                .update(cx, |this, cx| {
                                    this.addons.sort = s;
                                    cx.notify();
                                })
                                .ok();
                        },
                    ));
                }
                let mut add =
                    |menu: PopupMenu, group: Group, title: &'static str, items: &[(Facet, usize, bool)]| {
                        let reset = shell.clone();
                        let mut menu = menu.separator().item(
                            menu_row(IconName::Layers, title, None)
                                .checked(items.iter().all(|i| !i.2))
                                .on_click(move |_, _, cx| {
                                    reset
                                        .update(cx, |this, cx| {
                                            pick(&mut this.addons.facets, group, None);
                                            cx.notify();
                                        })
                                        .ok();
                                }),
                        );
                        for &(f, n, on) in items {
                            let shell = shell.clone();
                            menu =
                                menu.item(menu_row(facet_icon(f), f.label(), Some(n)).checked(on).on_click(
                                    move |_, _, cx| {
                                        shell
                                            .update(cx, |this, cx| {
                                                flip(&mut this.addons.facets, f);
                                                cx.notify();
                                            })
                                            .ok();
                                    },
                                ));
                        }
                        menu
                    };
                menu = add(menu, Group::Category, tr("All categories"), &categories);
                menu = add(menu, Group::Type, tr("All types"), &types);
                menu = add(menu, Group::Source, tr("All sources"), &sources);
                if any_filter {
                    let clear = shell.clone();
                    menu = menu.separator().item(
                        menu_row(IconName::X, tr("Clear search and filters"), None).on_click(
                            move |_, _, cx| {
                                clear
                                    .update(cx, |this, cx| {
                                        this.addons.facets.clear();
                                        this.addons.clear_search(cx);
                                        cx.notify();
                                    })
                                    .ok();
                            },
                        ),
                    );
                }
                menu
            })
            .into_any_element()
    }
}

fn trf_sort(s: Sort) -> &'static str {
    match s {
        Sort::LoadOrder => tr("Sort by load order"),
        Sort::Name => tr("Sort by name"),
        Sort::Author => tr("Sort by author"),
        Sort::OnFirst => tr("Sort by on first"),
    }
}

fn facet_icon(f: Facet) -> IconName {
    match f {
        Facet::Type(Type::Database) => IconName::Database,
        Facet::Type(Type::Archives) => IconName::FileArchive,
        Facet::Type(Type::Text) => IconName::Languages,
        Facet::Type(Type::Simplified) => IconName::Sparkles,
        Facet::Type(Type::Files) => IconName::File,
        Facet::Type(Type::Code) => IconName::Code,
        Facet::Source(Source::Builtin) => IconName::ShieldCheck,
        Facet::Source(Source::DbEditor) => IconName::Database,
        Facet::Source(Source::Importer) => IconName::FolderInput,
        Facet::Source(_) => IconName::Download,
        Facet::Category(_) => IconName::Shapes,
        _ => IconName::Swords,
    }
}

/// A 32 px menu row: an icon, the label and, when given, a count on the right.
fn menu_row(icon: IconName, label: &'static str, count: Option<usize>) -> PopupMenuItem {
    PopupMenuItem::element(move |_, cx| {
        let p = palette(cx);
        h_flex()
            .h(px(32.))
            .flex_1()
            .gap(px(10.))
            .items_center()
            .child(Icon::new(icon).size(px(15.)).text_color(p.text_muted))
            .child(div().flex_1().text_size(px(13.)).child(label))
            .when_some(count, |d, n| {
                d.child(
                    div()
                        .text_size(px(12.))
                        .text_color(p.text_placeholder)
                        .child(n.to_string()),
                )
            })
    })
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
