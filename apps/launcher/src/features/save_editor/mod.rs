//! The DB Editor tab of F1 Manager 2024: the career saves in the game's saves folder, and one of them open with
//! its drivers, staff, teams, cars, calendar and every table of its database, edited in a working copy and written
//! back over the save after a backup.

mod car;
mod desk;
mod grid;
mod jobs;
mod page;
mod people;

use std::collections::HashMap;
use std::path::PathBuf;
use std::sync::Arc;

use gpui_kit::component::input::{InputEvent, InputState};
use gpui_kit::*;
use swofty_core::games::f1_manager_24::career::{
    CarStat, Career, Kind, Page as TablePage, RowView, Table, TeamInfo, View,
};
use swofty_core::games::f1_manager_24::career::{art, names};
use swofty_core::games::f1_manager_24::saves::Listed;
use swofty_i18n::tr;

use crate::shell::Shell;

/// Rows of a table read at a time.
pub(crate) const TABLE_PAGE: i64 = 200;

/// The sections that list people, drawn as cards grouped by team.
pub(crate) const PEOPLE: [&str; 5] = ["drivers", "chiefs", "engineers", "aero", "directors"];

/// Where the open save is: one of its sections, the list of its tables, or one table.
#[derive(Clone, Debug, PartialEq, Eq)]
pub(crate) enum Place {
    Section(&'static str),
    Inbox,
    Tables,
    Table(String),
}

/// How a people section shows: cards grouped by team, or one row each in a table.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum Layout {
    Cards,
    Table,
}

/// The open career's pictures, read from the player's own copy of the game: faces by StaffID, logos by TeamID and
/// flags by CountryID. Empty until they are read, and for anything the game's files don't have.
#[derive(Default)]
pub(crate) struct Pictures {
    pub(crate) faces: HashMap<i64, Arc<Image>>,
    pub(crate) logos: HashMap<i64, Arc<Image>>,
    pub(crate) flags: HashMap<i64, Arc<Image>>,
}

impl Pictures {
    pub(crate) fn of(read: art::Pictures) -> Self {
        let images = |pngs: HashMap<i64, Vec<u8>>| {
            pngs.into_iter()
                .map(|(id, png)| (id, Arc::new(Image::from_bytes(ImageFormat::Png, png))))
                .collect()
        };
        Self {
            faces: images(read.faces),
            logos: images(read.logos),
            flags: images(read.flags),
        }
    }
}

/// A save open in the editor and what the page shows of it.
pub(crate) struct Opened {
    pub(crate) name: String,
    /// The career; away while it is being written in the background.
    pub(crate) career: Option<Career>,
    pub(crate) place: Place,
    pub(crate) view: Option<View>,
    /// Why the place couldn't be read.
    pub(crate) trouble: Option<String>,
    pub(crate) teams: Vec<TeamInfo>,
    pub(crate) tables: Vec<Table>,
    pub(crate) page: Option<TablePage>,
    pub(crate) offset: i64,
    /// The person whose card is open in a people section.
    pub(crate) person: Option<i64>,
    /// The people picked to compare side by side, by section.
    pub(crate) compare: HashMap<&'static str, Vec<i64>>,
    pub(crate) layout: Layout,
    pub(crate) changes: usize,
    /// Every part stat of the F1 cars, read for the Car performance section.
    pub(crate) car: Vec<CarStat>,
    /// The part the car comparison shows.
    pub(crate) car_part: Option<String>,
    pub(crate) pictures: Pictures,
    pub(crate) inbox: desk::Inbox,
}

impl Opened {
    fn new(path: PathBuf, career: Career) -> Self {
        let name = path
            .file_stem()
            .map_or_else(String::new, |s| s.to_string_lossy().into_owned());
        let mut open = Self {
            name,
            career: Some(career),
            place: Place::Section("drivers"),
            view: None,
            trouble: None,
            teams: Vec::new(),
            tables: Vec::new(),
            page: None,
            offset: 0,
            person: None,
            compare: HashMap::new(),
            layout: Layout::Cards,
            changes: 0,
            car: Vec::new(),
            car_part: None,
            pictures: Pictures::default(),
            inbox: desk::Inbox::default(),
        };
        open.reload("");
        open
    }

    /// Reads the place again from the career, with `search` for a table's rows.
    pub(crate) fn reload(&mut self, search: &str) {
        let Some(career) = self.career.as_ref() else {
            return;
        };
        self.changes = career.edits();
        self.trouble = None;
        self.teams = career.teams().unwrap_or_default();
        let search = Some(search).filter(|s| !s.is_empty());
        let read = match &self.place {
            Place::Section(id) => match career.view(id) {
                Ok(v) => {
                    self.view = Some(v);
                    self.car = match *id {
                        "car" => career.car_stats().unwrap_or_default(),
                        _ => Vec::new(),
                    };
                    Ok(())
                }
                Err(e) => Err(e),
            },
            Place::Inbox => {
                self.inbox.stale = true;
                Ok(())
            }
            Place::Tables => match career.db().tables() {
                Ok(t) => {
                    self.tables = t;
                    Ok(())
                }
                Err(e) => Err(e),
            },
            Place::Table(name) => match career.db().rows(name, search, self.offset, TABLE_PAGE) {
                Ok(p) => {
                    self.page = Some(p);
                    Ok(())
                }
                Err(e) => Err(e),
            },
        };
        if let Err(e) = read {
            self.trouble = Some(e.to_string());
        }
    }

    pub(crate) fn dirty(&self) -> bool {
        self.career.as_ref().is_some_and(Career::dirty)
    }

    pub(crate) fn team(&self, id: i64) -> Option<&TeamInfo> {
        self.teams.iter().find(|t| t.id == id)
    }

    pub(crate) fn section(&self) -> Option<&'static str> {
        match self.place {
            Place::Section(id) => Some(id),
            _ => None,
        }
    }

    pub(crate) fn people(&self) -> bool {
        self.section().is_some_and(|id| PEOPLE.contains(&id))
    }
}

/// The cell an edit goes to: a field of a section's row, or a column of a table's row.
#[derive(Clone, Debug, PartialEq, Eq)]
pub(crate) enum EditAt {
    Field {
        section: &'static str,
        row: i64,
        field: String,
    },
    Raw {
        table: String,
        rowid: i64,
        column: String,
    },
}

/// A cell being typed into.
pub(crate) struct CellEdit {
    pub(crate) at: EditAt,
    pub(crate) input: Entity<InputState>,
    /// The text the cell showed, which typing back unchanged leaves alone.
    pub(crate) shown: String,
    pub(crate) _sub: Subscription,
}

pub(crate) struct SaveEditor {
    pub(crate) folder: Option<PathBuf>,
    pub(crate) listed: Vec<Listed>,
    pub(crate) listing: bool,
    pub(crate) checked: bool,
    pub(crate) opening: Option<PathBuf>,
    pub(crate) open: Option<Opened>,
    pub(crate) saving: bool,
    pub(crate) search: Entity<InputState>,
    pub(crate) cell: Option<CellEdit>,
    pub(crate) scroll: ScrollHandle,
    pub(crate) rows_scroll: UniformListScrollHandle,
    pub(crate) grid_scroll: ScrollHandle,
    pub(crate) smooth: crate::ui::scroll::SmoothScroll,
    pub(crate) rows_motion: crate::ui::scroll::SmoothScroll,
    pub(crate) desk: desk::Desk,
    _search: Subscription,
}

impl SaveEditor {
    pub(crate) fn new(window: &mut Window, cx: &mut Context<Shell>) -> Self {
        let search = cx.new(|cx| InputState::new(window, cx).placeholder(tr("Search this section")));
        let changed = cx.subscribe(&search, |this: &mut Shell, _, e: &InputEvent, cx| {
            if matches!(e, InputEvent::Change) {
                this.career_searched(cx);
            }
        });
        Self {
            folder: None,
            listed: Vec::new(),
            listing: false,
            checked: false,
            opening: None,
            open: None,
            saving: false,
            search,
            cell: None,
            scroll: ScrollHandle::new(),
            rows_scroll: UniformListScrollHandle::new(),
            grid_scroll: ScrollHandle::new(),
            smooth: Default::default(),
            rows_motion: Default::default(),
            desk: desk::Desk::new(window, cx),
            _search: changed,
        }
    }

    /// Whether edits can be made now: a save is open and isn't being written.
    pub(crate) fn editable(&self) -> bool {
        !self.saving && self.open.as_ref().is_some_and(|o| o.career.is_some())
    }
}

/// The words of a search, lowercase and without accents.
pub(crate) fn terms(search: &str) -> Vec<String> {
    names::folded(search)
        .split_whitespace()
        .map(str::to_owned)
        .collect()
}

/// Whether a section's row has every word of a search in its label or its cells.
pub(crate) fn row_matches(row: &RowView, terms: &[String]) -> bool {
    if terms.is_empty() {
        return true;
    }
    let mut hay = names::folded(&row.label);
    for c in &row.cells {
        hay.push('\n');
        hay.push_str(&names::folded(&c.text));
    }
    terms.iter().all(|t| hay.contains(t.as_str()))
}

/// The width a column of a field of `kind` takes in the table.
pub(crate) fn column_width(kind: Kind) -> f32 {
    match kind {
        Kind::Text | Kind::Name => 150.,
        Kind::Choice => 170.,
        Kind::Money => 130.,
        Kind::Day => 110.,
        Kind::Real => 100.,
        Kind::Int | Kind::Age | Kind::Percent | Kind::Bool => 92.,
    }
}

/// The team colour as a colour to paint with, or `fallback` for a team the game gives none.
pub(crate) fn team_colour(team: Option<&TeamInfo>, fallback: Hsla) -> Hsla {
    team.and_then(|t| t.colour).map_or(fallback, |c| rgb(c).into())
}

/// The initials a person without a portrait shows: the first letter of each of the first two words.
pub(crate) fn initials(name: &str) -> String {
    name.split_whitespace()
        .take(2)
        .filter_map(|w| w.chars().next())
        .flat_map(char::to_uppercase)
        .collect()
}

#[cfg(test)]
mod tests {
    use super::*;
    use core::prelude::v1::test;
    use swofty_core::games::f1_manager_24::career::{Cell, CellView};

    fn row(label: &str, cells: &[&str]) -> RowView {
        RowView {
            id: 1,
            label: label.into(),
            cells: cells
                .iter()
                .map(|t| CellView {
                    value: Cell::Text((*t).into()),
                    text: (*t).into(),
                    target: None,
                    choices: None,
                })
                .collect(),
        }
    }

    #[test]
    fn a_search_needs_every_word_in_the_label_or_the_cells() {
        let lewis = row("Lewis Hamilton", &["HAM", "Ferrari", "United Kingdom"]);
        assert!(row_matches(&lewis, &terms("")));
        assert!(row_matches(&lewis, &terms("ham ferrari")));
        assert!(row_matches(&lewis, &terms("United")));
        assert!(!row_matches(&lewis, &terms("ham mclaren")));
        let checo = row("Sergio Pérez", &["PER", "Red Bull Racing"]);
        assert!(row_matches(&checo, &terms("perez")));
        assert!(row_matches(&checo, &terms("PÉREZ red")));
        assert!(row_matches(&row("Timo Groß", &[]), &terms("gross")));
    }

    #[test]
    fn initials_take_the_first_two_names() {
        assert_eq!(initials("Lewis Hamilton"), "LH");
        assert_eq!(initials("andrea kimi antonelli"), "AK");
        assert_eq!(initials(""), "");
    }
}
