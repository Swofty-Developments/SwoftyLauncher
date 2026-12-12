//! The Settings page: a search box and the categories on the left, and the chosen category's sections on the
//! right, or every row the search matches under its category's name. Storage shows where Swofty keeps its files:
//! the data folder's size by part, the room left on its drive and on the drive F1 25 needs, and clearing old game
//! session logs.

mod account;
mod group;
mod notifications;
mod privacy;
mod sections;
mod usage;

use crate::ui::scale::px;
use gpui_kit::assets::IconName;
use gpui_kit::component::input::{Input, InputEvent, InputState};
use gpui_kit::component::{Icon, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::data::space::Usage;
use swofty_i18n::{tr, trf, trn};

use crate::shell::{Page, Shell};
use crate::ui::form::{SettingsSection, side_nav_item};
use crate::ui::theme::Palette;
use crate::ui::tokens::space::GUTTER;
use group::{Group, Query};

pub use usage::{GameCopy, clear_logs_at_start, low_space_warning};

const NAV_WIDTH: f32 = 220.;
const CONTENT_WIDTH: f32 = 760.;

#[derive(Clone, Copy, PartialEq, Eq, Debug, Default)]
pub enum Category {
    #[default]
    Account,
    Privacy,
    Notifications,
    Game,
    Addons,
    TimeTrial,
    Appearance,
    Storage,
    Advanced,
    About,
}

impl Category {
    const ALL: [Self; 10] = [
        Self::Account,
        Self::Privacy,
        Self::Notifications,
        Self::Game,
        Self::Addons,
        Self::TimeTrial,
        Self::Appearance,
        Self::Storage,
        Self::Advanced,
        Self::About,
    ];

    fn label(self) -> &'static str {
        match self {
            Self::Account => tr("Account"),
            Self::Privacy => tr("Privacy & social"),
            Self::Notifications => tr("Notifications"),
            Self::Game => tr("Game"),
            Self::Addons => tr("Addons"),
            Self::TimeTrial => tr("Time Trial"),
            Self::Appearance => tr("Appearance"),
            Self::Storage => tr("Storage"),
            Self::Advanced => tr("Advanced"),
            Self::About => tr("About"),
        }
    }

    fn description(self) -> &'static str {
        match self {
            Self::Account => tr("How you log in, and your profile."),
            Self::Privacy => tr("Who can reach you, what friends see, and who you blocked."),
            Self::Notifications => tr("Which popups show. Everything still lands in Notifications."),
            Self::Game => tr("How Play starts the game."),
            Self::Addons => tr("Profiles, and how addons update."),
            Self::TimeTrial => tr("The Swofty leaderboards for your Time Trial laps."),
            Self::Appearance => tr("Language, size and motion."),
            Self::Storage => tr("Where Swofty keeps its files, and clearing old ones."),
            Self::Advanced => tr("Developer tools and crash reports."),
            Self::About => tr("Version, updates and links."),
        }
    }

    fn icon(self) -> IconName {
        match self {
            Self::Account => IconName::UserRound,
            Self::Privacy => IconName::Shield,
            Self::Notifications => IconName::Bell,
            Self::Game => IconName::Gamepad2,
            Self::Addons => IconName::Puzzle,
            Self::TimeTrial => IconName::Timer,
            Self::Appearance => IconName::Palette,
            Self::Storage => IconName::HardDrive,
            Self::Advanced => IconName::Wrench,
            Self::About => IconName::Info,
        }
    }

    /// The category a deep link names, such as `privacy` in `settings:privacy`.
    pub fn from_key(key: &str) -> Option<Self> {
        Some(match key {
            "account" => Self::Account,
            "privacy" | "social" => Self::Privacy,
            "notifications" | "popups" => Self::Notifications,
            "game" => Self::Game,
            "addons" => Self::Addons,
            "time-trial" | "timetrial" => Self::TimeTrial,
            "appearance" | "display" => Self::Appearance,
            "storage" => Self::Storage,
            "advanced" => Self::Advanced,
            "about" => Self::About,
            _ => return None,
        })
    }
}

/// Opens Settings for a `SWOFTY_LAUNCHER_OPEN_PAGE` value: `settings`, `settings:<category>` or `account`.
pub(crate) fn open_link(shell: &mut Shell, link: &str, cx: &mut Context<Shell>) {
    let key = link.strip_prefix("settings:").unwrap_or(link);
    if let Some(category) = Category::from_key(key) {
        shell.settings.category = category;
    }
    shell.open_page(Page::Settings, cx);
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub enum AddonRecheck {
    #[default]
    Idle,
    Checking {
        cleared_skipped: usize,
    },
    Done {
        cleared_skipped: usize,
        available: usize,
        error: Option<String>,
    },
}

pub(super) fn addon_recheck_description(state: &AddonRecheck, skipped_count: usize) -> String {
    match state {
        AddonRecheck::Idle => {
            if skipped_count == 0 {
                tr("Check the Addon Browser catalog for addon updates and clear any versions you skipped.")
                    .to_owned()
            } else {
                trf!(
                    "{skipped} currently skipped. Rechecking clears skipped versions and checks the catalog for addon updates.",
                    skipped = trn(skipped_count, "{count} addon update", "{count} addon updates")
                )
            }
        }
        AddonRecheck::Checking { cleared_skipped } => {
            if *cleared_skipped > 0 {
                trf!(
                    "Cleared {skipped}. Rechecking addon updates…",
                    skipped = trn(
                        *cleared_skipped,
                        "{count} skipped version",
                        "{count} skipped versions"
                    )
                )
            } else {
                tr("Rechecking addon updates…").to_owned()
            }
        }
        AddonRecheck::Done {
            cleared_skipped,
            available,
            error,
        } => {
            if let Some(error) = error {
                if *cleared_skipped > 0 {
                    trf!(
                        "Cleared {skipped}, but couldn't check the catalog: {error}",
                        skipped = trn(
                            *cleared_skipped,
                            "{count} skipped version",
                            "{count} skipped versions"
                        ),
                        error = error
                    )
                } else {
                    trf!("Couldn't check for addon updates: {error}", error = error)
                }
            } else if *available > 0 {
                let updates = trn(
                    *available,
                    "{count} addon update available",
                    "{count} addon updates available",
                );
                if *cleared_skipped > 0 {
                    trf!(
                        "{updates} ({skipped} cleared).",
                        updates = updates,
                        skipped = trn(
                            *cleared_skipped,
                            "{count} skipped version",
                            "{count} skipped versions"
                        )
                    )
                } else {
                    trf!("{updates}.", updates = updates)
                }
            } else if *cleared_skipped > 0 {
                trf!(
                    "All addons up to date ({skipped} cleared).",
                    skipped = trn(
                        *cleared_skipped,
                        "{count} skipped version",
                        "{count} skipped versions"
                    )
                )
            } else {
                tr("All addons up to date.").to_owned()
            }
        }
    }
}

#[derive(Default)]
pub struct Settings {
    pub category: Category,
    pub usage: Option<Usage>,
    pub prunable: swofty_core::data::space::Pruned,
    pub measuring: bool,
    pub clearing: bool,
    pub cache: GameCopy,
    pub addon_recheck: AddonRecheck,
    search: Option<SearchBox>,
    social: privacy::SocialSettings,
}

/// The rail's search box, which redraws the page as the player types.
struct SearchBox {
    input: Entity<InputState>,
    _changed: Subscription,
}

impl Settings {
    pub(crate) fn new(window: &mut Window, cx: &mut Context<Shell>) -> Self {
        let input = cx.new(|cx| {
            InputState::new(window, cx)
                .placeholder(tr("Search settings"))
                .clean_on_escape()
        });
        let changed = cx.subscribe(&input, |_, _, e: &InputEvent, cx| {
            if matches!(e, InputEvent::Change) {
                cx.notify();
            }
        });
        Self {
            search: Some(SearchBox {
                input,
                _changed: changed,
            }),
            ..Self::default()
        }
    }

    fn query(&self, cx: &App) -> Option<Query> {
        Query::parse(&self.search.as_ref()?.input.read(cx).value())
    }
}

impl Shell {
    pub(crate) fn settings_page(&mut self, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let category = self.settings.category;
        let query = self.settings.query(cx);
        if (query.is_some() || category == Category::Storage) && self.settings.usage.is_none() {
            Settings::measure(self, cx);
        }
        if query.is_some() || matches!(category, Category::Account | Category::Privacy) {
            privacy::SocialSettings::load(self, cx);
        }
        let (rail, content) = match &query {
            Some(query) => {
                let found = self.settings_search(query, cx);
                let counts = found.iter().map(|(c, rows)| (*c, rows.len())).collect();
                (
                    self.settings_rail(category, Some(counts), p, cx),
                    search_results(found, p),
                )
            }
            None => (
                self.settings_rail(category, None, p, cx),
                self.settings_category_page(category, p, cx),
            ),
        };
        let scroll = match &query {
            Some(_) => SharedString::from("settings-scroll-search"),
            None => SharedString::from(format!("settings-scroll-{category:?}")),
        };
        v_flex()
            .size_full()
            .child(self.header(
                Page::Settings.label(),
                tr("Launcher options, privacy, and where Swofty keeps its files").to_owned(),
                div(),
                p,
            ))
            .child(
                h_flex()
                    .flex_1()
                    .min_h_0()
                    .items_start()
                    .gap(px(24.))
                    .px(px(GUTTER))
                    .child(rail)
                    .child(
                        div()
                            .id(scroll)
                            .flex_1()
                            .min_w_0()
                            .h_full()
                            .overflow_y_scroll()
                            .child(
                                v_flex()
                                    .max_w(px(CONTENT_WIDTH))
                                    .gap(px(24.))
                                    .pb(px(28.))
                                    .pr(px(8.))
                                    .child(content),
                            ),
                    ),
            )
            .into_any_element()
    }

    /// The search box and the categories; while searching, only the categories with matches and their counts.
    fn settings_rail(
        &self,
        current: Category,
        counts: Option<Vec<(Category, usize)>>,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> AnyElement {
        let shell = cx.entity().downgrade();
        let search = self.settings.search.as_ref().map(|s| s.input.clone());
        let nothing = counts.as_ref().is_some_and(Vec::is_empty);
        let shown: Vec<(Category, Option<usize>)> = match counts {
            Some(counts) => counts.into_iter().map(|(c, n)| (c, Some(n))).collect(),
            None => Category::ALL.into_iter().map(|c| (c, None)).collect(),
        };
        v_flex()
            .w(px(NAV_WIDTH))
            .flex_shrink_0()
            .gap(px(2.))
            .children(search.as_ref().map(|input| {
                div().pb(px(10.)).child(
                    Input::new(input).cleanable(true).prefix(
                        Icon::new(IconName::Search)
                            .size(px(14.))
                            .text_color(p.text_placeholder),
                    ),
                )
            }))
            .child(
                v_flex()
                    .gap(px(2.))
                    .tab_group()
                    .children(shown.into_iter().map(|(category, count)| {
                        let (shell, search) = (shell.clone(), search.clone());
                        let item = side_nav_item(
                            SharedString::from(format!("settings-nav-{category:?}")),
                            category.icon(),
                            category.label(),
                            count.is_none() && category == current,
                            move |window, cx| {
                                if let Some(search) = &search {
                                    search.update(cx, |s, cx| s.set_value("", window, cx));
                                }
                                shell
                                    .update(cx, |s, cx| {
                                        s.settings.category = category;
                                        cx.notify();
                                    })
                                    .ok();
                            },
                            p,
                        );
                        match count {
                            Some(n) => item.child(
                                div()
                                    .text_size(px(12.))
                                    .text_color(p.text_placeholder)
                                    .child(n.to_string()),
                            ),
                            None => item,
                        }
                    })),
            )
            .when(nothing, |rail| {
                rail.child(
                    div()
                        .px(px(12.))
                        .py(px(8.))
                        .text_size(px(13.))
                        .text_color(p.text_muted)
                        .child(tr("No matches")),
                )
            })
            .into_any_element()
    }

    fn settings_category_page(
        &mut self,
        category: Category,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> AnyElement {
        let groups = self.settings_groups(category, p, cx);
        v_flex()
            .gap(px(24.))
            .child(
                v_flex()
                    .gap(px(4.))
                    .child(
                        div()
                            .text_size(px(20.))
                            .font_weight(FontWeight::SEMIBOLD)
                            .child(category.label()),
                    )
                    .child(
                        div()
                            .text_size(px(13.))
                            .text_color(p.text_muted)
                            .child(category.description()),
                    ),
            )
            .children(groups.into_iter().map(Group::section))
            .into_any_element()
    }

    /// Every category that has rows matching `query`, in rail order, with those rows.
    fn settings_search(&mut self, query: &Query, cx: &mut Context<Self>) -> Vec<(Category, Vec<AnyElement>)> {
        let p = crate::ui::theme::palette(cx);
        Category::ALL
            .into_iter()
            .filter_map(|category| {
                let rows: Vec<AnyElement> = self
                    .settings_groups(category, p, cx)
                    .into_iter()
                    .flat_map(|g| g.matching(query, category.label()))
                    .collect();
                (!rows.is_empty()).then_some((category, rows))
            })
            .collect()
    }

    fn settings_groups(&mut self, category: Category, p: Palette, cx: &mut Context<Self>) -> Vec<Group> {
        match category {
            Category::Account => self.settings_account(p, cx),
            Category::Privacy => self.settings_privacy(p, cx),
            Category::Notifications => self.settings_notifications(cx),
            Category::Game => self.settings_game(p, cx),
            Category::Addons => self.settings_addons(cx),
            Category::TimeTrial => self.settings_time_trial(cx),
            Category::Appearance => self.settings_appearance(p, cx),
            Category::Storage => self.settings_storage(p, cx),
            Category::Advanced => self.settings_advanced(cx),
            Category::About => self.settings_about(cx),
        }
    }
}

/// The search's answer: each matching category's rows in one card under its name.
fn search_results(found: Vec<(Category, Vec<AnyElement>)>, p: Palette) -> AnyElement {
    let total: usize = found.iter().map(|(_, rows)| rows.len()).sum();
    let head = v_flex()
        .gap(px(4.))
        .child(
            div()
                .text_size(px(20.))
                .font_weight(FontWeight::SEMIBOLD)
                .child(tr("Search results")),
        )
        .child(
            div()
                .text_size(px(13.))
                .text_color(p.text_muted)
                .child(if total == 0 {
                    tr("No settings match. Try another word, or press Esc to go back.").to_owned()
                } else {
                    trf!(
                        "{settings}. Press Esc to go back.",
                        settings = trn(total, "{count} setting matches", "{count} settings match")
                    )
                }),
        );
    v_flex()
        .gap(px(24.))
        .child(head)
        .children(found.into_iter().map(|(category, rows)| {
            rows.into_iter().fold(
                SettingsSection::new(category.label()).action(
                    h_flex()
                        .gap(px(6.))
                        .items_center()
                        .text_size(px(12.))
                        .text_color(p.text_placeholder)
                        .child(Icon::new(category.icon()).size(px(14.)))
                        .child(category.description()),
                ),
                SettingsSection::row,
            )
        }))
        .into_any_element()
}

#[cfg(test)]
mod tests {
    use super::{AddonRecheck, Category, addon_recheck_description};

    #[test]
    fn deep_links_name_every_category() {
        for (key, category) in [
            ("account", Category::Account),
            ("privacy", Category::Privacy),
            ("notifications", Category::Notifications),
            ("game", Category::Game),
            ("addons", Category::Addons),
            ("time-trial", Category::TimeTrial),
            ("appearance", Category::Appearance),
            ("display", Category::Appearance),
            ("storage", Category::Storage),
            ("advanced", Category::Advanced),
            ("about", Category::About),
        ] {
            assert_eq!(Category::from_key(key), Some(category), "{key}");
        }
        assert_eq!(Category::from_key("general"), None);
        assert_eq!(Category::ALL.len(), 10);
        assert_eq!(Category::ALL[0], Category::default());
    }

    #[test]
    fn addon_recheck_description_reports_idle_checking_and_done_states() {
        assert_eq!(
            addon_recheck_description(&AddonRecheck::Idle, 0),
            "Check the Addon Browser catalog for addon updates and clear any versions you skipped."
        );
        assert_eq!(
            addon_recheck_description(&AddonRecheck::Idle, 1),
            "1 addon update currently skipped. Rechecking clears skipped versions and checks the catalog for addon updates."
        );
        assert_eq!(
            addon_recheck_description(&AddonRecheck::Checking { cleared_skipped: 0 }, 0),
            "Rechecking addon updates…"
        );
        assert_eq!(
            addon_recheck_description(&AddonRecheck::Checking { cleared_skipped: 2 }, 0),
            "Cleared 2 skipped versions. Rechecking addon updates…"
        );
        assert_eq!(
            addon_recheck_description(
                &AddonRecheck::Done {
                    cleared_skipped: 1,
                    available: 1,
                    error: None,
                },
                0,
            ),
            "1 addon update available (1 skipped version cleared)."
        );
        assert_eq!(
            addon_recheck_description(
                &AddonRecheck::Done {
                    cleared_skipped: 0,
                    available: 2,
                    error: None,
                },
                0,
            ),
            "2 addon updates available."
        );
        assert_eq!(
            addon_recheck_description(
                &AddonRecheck::Done {
                    cleared_skipped: 1,
                    available: 0,
                    error: None,
                },
                0,
            ),
            "All addons up to date (1 skipped version cleared)."
        );
        assert_eq!(
            addon_recheck_description(
                &AddonRecheck::Done {
                    cleared_skipped: 0,
                    available: 0,
                    error: None,
                },
                0,
            ),
            "All addons up to date."
        );
        assert_eq!(
            addon_recheck_description(
                &AddonRecheck::Done {
                    cleared_skipped: 1,
                    available: 0,
                    error: Some("offline".to_owned()),
                },
                0,
            ),
            "Cleared 1 skipped version, but couldn't check the catalog: offline"
        );
    }
}
