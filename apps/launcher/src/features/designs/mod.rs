//! Car Designs in Discover: the designs players published from Car Designer for F1 25. They are data, not add-ons,
//! so they have a section of their own under Discover and never show in the add-on grid or the creators' counts.

mod detail;
pub(crate) mod dialog;
mod jobs;
mod mock;
mod page;
mod similar;
mod tab;

use std::collections::{HashMap, HashSet};
use std::sync::Arc;
use std::sync::atomic::AtomicBool;
use std::time::{Duration, Instant};

use gpui_kit::component::input::{InputEvent, InputState};
use gpui_kit::*;
use swofty_core::games::f1_25::designs::{Design, Kind, Sort};
use swofty_i18n::tr;

use crate::shell::Shell;

pub(crate) const ADDON: &str = swofty_core::games::f1_25::designs::ADDON;
pub(crate) const PAGE_SIZE: u64 = 24;
pub(crate) const STALE: Duration = Duration::from_secs(5 * 60);
pub(crate) const SEARCH_WAIT: Duration = Duration::from_millis(350);
pub(crate) const CACHE_DIR: &str = "car-designs";
pub(crate) const THUMBS_DIR: &str = "design-thumbnails";

pub(crate) fn kind_label(kind: Kind) -> &'static str {
    match kind {
        Kind::Livery => tr("Livery"),
        Kind::Parts => tr("Parts"),
        Kind::Wing => tr("Rear wing"),
        Kind::Wheel => tr("Steering wheel"),
        Kind::Display => tr("Display"),
        Kind::Driver => tr("Driver"),
        Kind::Other => "",
    }
}

pub(crate) fn sort_label(sort: Sort) -> &'static str {
    match sort {
        Sort::New => tr("Newest"),
        Sort::Downloads => tr("Most downloaded"),
        Sort::Stars => tr("Most starred"),
        Sort::Trending => tr("Trending"),
    }
}

/// What the player asked for with a design: to use it in the game, or to open it in Car Designer.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum Hand {
    Use,
    Edit,
}

impl Hand {
    /// The click id the add-on's design section takes for this hand-over.
    pub(crate) fn click(self, id: &str) -> String {
        match self {
            Self::Use => format!("use_design:{id}"),
            Self::Edit => format!("edit_design:{id}"),
        }
    }
}

/// The file a downloaded design is kept as in the launcher's cache.
pub(crate) fn cache_name(id: &str) -> String {
    format!("{id}.{}", swofty_core::games::f1_25::designs::EXTENSION)
}

/// The seasons the loaded designs carry, newest first, each once.
pub(crate) fn seasons_of(designs: &[Design]) -> Vec<String> {
    let mut seasons: Vec<String> = designs.iter().filter_map(|d| d.car.season.clone()).collect();
    seasons.sort_by(|a, b| b.cmp(a));
    seasons.dedup();
    seasons
}

/// Kinds listed in the filters, in their order, each with how many of `designs` hold it.
pub(crate) fn kind_counts(designs: &[Design]) -> Vec<(Kind, usize)> {
    Kind::KNOWN
        .into_iter()
        .map(|k| (k, designs.iter().filter(|d| d.kinds.contains(&k)).count()))
        .collect()
}

pub(crate) struct Designs {
    pub(crate) list: Vec<Design>,
    pub(crate) total: u64,
    pub(crate) images: HashMap<String, Arc<Image>>,
    asked: HashSet<String>,
    pub(crate) search: Entity<InputState>,
    pub(crate) sort: Sort,
    pub(crate) kind: Option<Kind>,
    pub(crate) season: Option<String>,
    /// The design whose page is open.
    pub(crate) open: Option<String>,
    pub(crate) detail: Option<Design>,
    pub(crate) fetching: bool,
    /// Bumped by every new list, so an answer to an older one is left out.
    pub(crate) epoch: u64,
    /// Bumped by every search keystroke, so only the last one searches.
    pub(crate) typed: u64,
    pub(crate) checked: Option<Instant>,
    pub(crate) reached: bool,
    pub(crate) trouble: Option<String>,
    pub(crate) working: HashSet<String>,
    /// The folders of the player's own designs that are closed.
    pub(super) folded: HashSet<tab::Group>,
    /// A publish dialog is open, so no other add-on may open one.
    pub(crate) publishing: Arc<AtomicBool>,
    pub(crate) scroll: ScrollHandle,
    pub(crate) smooth: crate::ui::scroll::SmoothScroll,
    /// Where the open design's page is scrolled to; the list keeps its own place.
    pub(crate) detail_scroll: ScrollHandle,
    pub(crate) detail_smooth: crate::ui::scroll::SmoothScroll,
    /// Designs fetched for the open design's page, to offer others like it.
    pub(crate) pool: Vec<Design>,
    _search: Subscription,
}

impl Designs {
    pub(crate) fn new(window: &mut Window, cx: &mut Context<Shell>) -> Self {
        let search = cx.new(|cx| InputState::new(window, cx).placeholder(tr("Search car designs")));
        let changed = cx.subscribe(&search, |this: &mut Shell, _, e: &InputEvent, cx| {
            if matches!(e, InputEvent::Change) {
                this.search_designs_later(cx);
            }
        });
        Self {
            list: Vec::new(),
            total: 0,
            images: HashMap::new(),
            asked: HashSet::new(),
            search,
            sort: Sort::New,
            kind: None,
            season: None,
            open: None,
            detail: None,
            fetching: false,
            epoch: 0,
            typed: 0,
            checked: None,
            reached: false,
            trouble: None,
            working: HashSet::new(),
            folded: HashSet::new(),
            publishing: Arc::new(AtomicBool::new(false)),
            scroll: ScrollHandle::new(),
            smooth: Default::default(),
            detail_scroll: ScrollHandle::new(),
            detail_smooth: Default::default(),
            pool: Vec::new(),
            _search: changed,
        }
    }

    pub(crate) fn stale(&self) -> bool {
        !self.fetching && self.checked.is_none_or(|t| t.elapsed() >= STALE)
    }

    pub(crate) fn more(&self) -> bool {
        (self.list.len() as u64) < self.total
    }

    pub(crate) fn design(&self, id: &str) -> Option<&Design> {
        self.list
            .iter()
            .find(|d| d.id == id)
            .or(self.detail.as_ref().filter(|d| d.id == id))
            .or(self.pool.iter().find(|d| d.id == id))
    }

    /// Every design this launcher has read since it started the page, some more than once.
    pub(crate) fn known(&self) -> impl Iterator<Item = &Design> {
        self.pool.iter().chain(&self.list)
    }
}

#[cfg(test)]
mod tests {
    use swofty_core::games::f1_25::designs::{Design, Kind};

    use super::{Hand, cache_name, kind_counts, seasons_of};

    fn design(id: &str, season: Option<&str>, kinds: &[Kind]) -> Design {
        let mut d = Design {
            id: id.into(),
            ..Design::default()
        };
        d.car.season = season.map(str::to_owned);
        d.kinds = kinds.to_vec();
        d
    }

    #[test]
    fn a_hand_over_click_names_the_design_and_the_hand() {
        assert_eq!(Hand::Use.click("0123456789ab"), "use_design:0123456789ab");
        assert_eq!(Hand::Edit.click("0123456789ab"), "edit_design:0123456789ab");
    }

    #[test]
    fn the_cache_keeps_a_design_as_its_id_and_the_extension() {
        assert_eq!(cache_name("0123456789ab"), "0123456789ab.cardesign");
    }

    #[test]
    fn seasons_are_listed_newest_first_once_each_and_blanks_are_left_out() {
        let list = [
            design("aaaaaaaaaaaa", Some("2024"), &[]),
            design("bbbbbbbbbbbb", Some("2025"), &[]),
            design("cccccccccccc", Some("2024"), &[]),
            design("dddddddddddd", None, &[]),
        ];
        assert_eq!(seasons_of(&list), ["2025", "2024"]);
    }

    #[test]
    fn kind_counts_count_each_kind_once_per_design_in_filter_order() {
        let list = [
            design("aaaaaaaaaaaa", None, &[Kind::Livery, Kind::Wing]),
            design("bbbbbbbbbbbb", None, &[Kind::Livery, Kind::Other]),
        ];
        let counts = kind_counts(&list);
        assert_eq!(counts[0], (Kind::Livery, 2));
        assert_eq!(counts[2], (Kind::Wing, 1));
        assert_eq!(counts.len(), Kind::KNOWN.len());
    }
}
