//! The Career Mode Editor for F1 Manager 2024: a career save's database opened for editing, sections over the
//! tables a player edits, and every other table as it is. Edits stay in a working copy until [`Career::save`]
//! writes the save back, after a backup.

pub mod art;
pub mod calendar;
pub mod db;
pub mod edit;
pub mod names;
pub mod sections;
#[cfg(test)]
mod tests;
mod transfer;

use std::path::{Path, PathBuf};

pub use db::{Affinity, Cell, Column, Db, Page, Row, Table};
pub use edit::{Change, Check, Edit, Hint};
pub use sections::{CarStat, CellRef, CellView, FieldView, Kind, RowView, SECTIONS, TeamInfo, View};

use super::saves::gvas::{Text, Value};
use super::saves::{self, Meta, Save};
use crate::{Error, Result, io_err};

/// A career save open in the editor.
pub struct Career {
    pub path: PathBuf,
    save: Save,
    db: Db,
    links: Vec<(String, i64, String)>,
    changes: Vec<Change>,
    replaced: bool,
}

impl Career {
    pub fn open(path: &Path) -> Result<Career> {
        Career::of(path, saves::read(path)?)
    }

    pub fn of(path: &Path, save: Save) -> Result<Career> {
        let db = Db::open(&save.db)?;
        let links = db.broken_links()?;
        Ok(Career {
            path: path.to_path_buf(),
            save,
            db,
            links,
            changes: Vec::new(),
            replaced: false,
        })
    }

    pub fn db(&self) -> &Db {
        &self.db
    }

    /// The career's description as the save has it now.
    pub fn meta(&self) -> Option<Meta> {
        self.save.meta()
    }

    /// The edits made since the save was opened or last written, oldest first.
    pub fn changes(&self) -> &[Change] {
        &self.changes
    }

    /// Whether there is anything [`Career::save`] would write.
    pub fn dirty(&self) -> bool {
        self.replaced || !self.changes.is_empty()
    }

    pub fn view(&self, section: &str) -> Result<View> {
        sections::view(&self.db, section)
    }

    pub fn teams(&self) -> Result<Vec<TeamInfo>> {
        sections::teams(&self.db)
    }

    pub fn car_stats(&self) -> Result<Vec<CarStat>> {
        sections::car_stats(&self.db)
    }

    /// What the career shows pictures of: every person's face, every team's logo and every country's flag.
    pub fn art_wanted(&self) -> Result<art::Wanted> {
        art::wanted(&self.db)
    }

    /// Applies `edits` together, or none of them; gives the changes made, the cells that moved with them included.
    pub fn apply(&mut self, edits: &[Edit]) -> Result<Vec<Change>> {
        let label = |e: &Edit| format!("{} row {}: {}", e.table, e.rowid, e.column);
        let made = edit::apply(&mut self.db, edits, &self.links, &label)?;
        self.record(made)
    }

    /// Keeps `made`, and the current season's race ids in the order of its days when a race day moved.
    fn record(&mut self, made: Vec<Change>) -> Result<Vec<Change>> {
        self.changes.extend(made.iter().cloned());
        if made
            .iter()
            .any(|c| c.edit.table == "Races" && c.edit.column == "Day")
        {
            calendar::keep_order(&mut self.db, &self.links)?;
        }
        Ok(made)
    }

    /// Why races can't be put on or taken off the current season's calendar now, or nothing when they can.
    pub fn calendar_locked(&self) -> Result<Option<String>> {
        calendar::locked(&self.db)
    }

    /// The tracks that can go on the current season's calendar, by name.
    pub fn addable_tracks(&self) -> Result<Vec<(i64, String)>> {
        calendar::addable(&self.db)
    }

    /// Puts `track` on the current season's calendar before its first race: on `day`, or on the free weekend
    /// nearest its usual one.
    pub fn add_race(&mut self, track: i64, day: Option<i64>) -> Result<Vec<Change>> {
        let made = calendar::add(&mut self.db, &self.links, track, day)?;
        self.record(vec![made])
    }

    /// Takes the race `race` off the current season's calendar before its first race.
    pub fn remove_race(&mut self, race: i64) -> Result<Vec<Change>> {
        let made = calendar::remove(&mut self.db, &self.links, race)?;
        self.record(vec![made])
    }

    /// Swaps the race seats of drivers `a` and `b`, of one series: each takes the other's team, seat, car number and
    /// race engineer.
    pub fn swap_drivers(&mut self, a: i64, b: i64) -> Result<Vec<Change>> {
        let edits = transfer::swap(&self.db, a, b)?;
        let label = format!(
            "{} and {} swap seats",
            transfer::name(&self.db, a),
            transfer::name(&self.db, b)
        );
        let made = edit::apply(&mut self.db, &edits, &self.links, &|e: &Edit| {
            format!("{label} ({}.{})", e.table, e.column)
        })?;
        self.record(made)
    }

    /// Sets the cell `at` from text a player typed, read the way a field of `kind` reads; `label` names the change.
    pub fn set_cell(&mut self, at: &CellRef, kind: Kind, text: &str, label: &str) -> Result<Vec<Change>> {
        let columns = self.db.columns(&at.table)?;
        let column = columns
            .iter()
            .find(|c| c.name == at.column)
            .ok_or_else(|| Error::Other(format!("{} has no column {}", at.table, at.column)))?;
        let value = edit::parse(column, edit::rule(&at.table, &at.column), kind.hint(), text)?;
        let e = Edit {
            table: at.table.clone(),
            rowid: at.rowid,
            column: at.column.clone(),
            value,
        };
        let label = label.to_owned();
        let made = edit::apply(
            &mut self.db,
            &[e],
            &self.links,
            &|e: &Edit| match e.column == at.column {
                true => label.clone(),
                false => format!("{label} ({})", e.column),
            },
        )?;
        self.record(made)
    }

    /// Sets a field of a section's row from typed text: `field` is the field's key, `row` the row's id.
    pub fn set_field(&mut self, section: &str, row: i64, field: &str, text: &str) -> Result<Vec<Change>> {
        let view = self.view(section)?;
        let i = view
            .field(field)
            .ok_or_else(|| Error::Other(format!("{} has no field {field}", view.title)))?;
        let at_row = view
            .rows
            .iter()
            .position(|r| r.id == row)
            .ok_or_else(|| Error::Other(format!("{} has no row {row}", view.title)))?;
        let r = &view.rows[at_row];
        let f = &view.fields[i];
        let cell = &r.cells[i];
        let at = cell
            .target
            .clone()
            .ok_or_else(|| Error::Other(format!("{}: {} can't be changed here", r.label, f.label)))?;
        let text = match (view.choices(at_row, i), f.kind) {
            (Some(choices), Kind::Choice) => choices
                .iter()
                .find(|(_, l)| l.eq_ignore_ascii_case(text.trim()))
                .map(|(id, _)| id.to_string())
                .or_else(|| {
                    let n: i64 = text.trim().parse().ok()?;
                    choices.iter().any(|(id, _)| *id == n).then(|| n.to_string())
                })
                .ok_or_else(|| {
                    let some: Vec<&str> = choices.iter().take(8).map(|(_, l)| l.as_str()).collect();
                    Error::Other(format!("{}: {text:?} is not one of {}", f.label, some.join(", ")))
                })?,
            _ => text.to_owned(),
        };
        self.set_cell(&at, f.kind, &text, &format!("{}: {}", r.label, f.label))
    }

    /// Sets a cell of any table from typed text.
    pub fn set_raw(&mut self, table: &str, rowid: i64, column: &str, text: &str) -> Result<Vec<Change>> {
        let table = self.db.table_name(table)?;
        let columns = self.db.columns(&table)?;
        let col = columns
            .iter()
            .find(|c| c.name.eq_ignore_ascii_case(column))
            .ok_or_else(|| Error::Other(format!("{table} has no column {column}")))?;
        let at = CellRef {
            table: table.clone(),
            rowid,
            column: col.name.clone(),
        };
        let label = format!("{table} row {rowid}: {}", col.name);
        self.set_cell(&at, Kind::Text, text, &label)
    }

    /// Throws away every change since the save was opened or last written.
    pub fn discard(&mut self) -> Result<()> {
        self.db = Db::open(&self.save.db)?;
        self.changes.clear();
        self.replaced = false;
        Ok(())
    }

    /// Writes the database out as a plain SQLite file.
    pub fn export(&self, to: &Path) -> Result<()> {
        let bytes = self.db.bytes()?;
        std::fs::write(to, bytes).map_err(io_err(to))
    }

    /// Takes the whole database from a SQLite file, such as one [`Career::export`] wrote and another tool changed.
    pub fn import(&mut self, from: &Path) -> Result<()> {
        let bytes = std::fs::read(from).map_err(io_err(from))?;
        if !bytes.starts_with(b"SQLite format 3\0") {
            return Err(Error::Other(format!(
                "{} is not a SQLite database",
                from.display()
            )));
        }
        let db = Db::open(&bytes)?;
        for table in ["Player", "Player_State", "Staff_BasicData", "Races"] {
            db.table_name(table).map_err(|_| {
                Error::Other(format!(
                    "{} is not an F1 Manager 2024 career database (it has no {table} table)",
                    from.display()
                ))
            })?;
        }
        self.links = db.broken_links()?;
        self.db = db;
        self.changes.clear();
        self.replaced = true;
        Ok(())
    }

    /// Writes the save back with the edited database, after copying the file it replaces into the data folder
    /// `root`'s backups; gives the backup's path. The load screen's description is brought up to date with the
    /// database: the date, the team, the manager's name and the next race.
    pub fn save(&mut self, root: &Path) -> Result<Option<PathBuf>> {
        if !self.dirty() {
            return Ok(None);
        }
        let mut save = self.save.clone();
        save.db = self.db.bytes()?;
        describe(&self.db, &mut save)?;
        let backup = saves::write(root, &self.path, &save)?;
        self.save = save;
        self.changes.clear();
        self.replaced = false;
        Ok(backup)
    }
}

/// Brings the save's `MetaData` up to date with its database.
fn describe(db: &Db, save: &mut Save) -> Result<()> {
    let one = |q: &str| -> Result<Option<Cell>> {
        match db.conn.query_row(q, [], |r| r.get_ref(0).map(Cell::of)) {
            Ok(c) => Ok(Some(c)),
            Err(rusqlite::Error::QueryReturnedNoRows) => Ok(None),
            Err(e) => Err(db::sql(e)),
        }
    };
    let next = "SELECT r.TrackID, (SELECT count(*) FROM Races r2 WHERE r2.SeasonID = r.SeasonID AND r2.Day <= r.Day) \
                FROM Races r WHERE r.SeasonID = (SELECT CurrentSeason FROM Player_State) AND r.State <> 2 \
                ORDER BY r.Day LIMIT 1";
    let mut set_text = |field: &str, v: Option<Cell>| {
        if let Some(Cell::Text(t)) = v {
            save.set_meta(field, Value::Str(Text::new(t)));
        }
    };
    set_text("FirstName", one("SELECT FirstName FROM Player")?);
    set_text("LastName", one("SELECT LastName FROM Player")?);
    set_text(
        "Team",
        one("SELECT t.TeamNameLocKey FROM Player p JOIN Teams t ON t.TeamID = p.TeamID")?,
    );
    let small = |v: Option<Cell>| {
        v.and_then(|c| c.int())
            .and_then(|i| i8::try_from(i).ok())
            .map(Value::Int8)
    };
    if let Some(v) = one("SELECT Day FROM Player_State")?.and_then(|c| c.int()) {
        save.set_meta("Day", Value::Int64(v));
    }
    if let Some(v) = small(one("SELECT TeamID FROM Player")?) {
        save.set_meta("TeamID", v);
    }
    if let Some(v) = small(one(
        "SELECT count(*) FROM Races WHERE SeasonID = (SELECT CurrentSeason FROM Player_State)",
    )?) {
        save.set_meta("RacesInSeason", v);
    }
    if let Ok((track, round)) = db
        .conn
        .query_row(next, [], |r| Ok((r.get::<_, i64>(0)?, r.get::<_, i64>(1)?)))
    {
        if let Ok(t) = i8::try_from(track) {
            save.set_meta("TrackID", Value::Int8(t));
        }
        if let Ok(r) = i8::try_from(round) {
            save.set_meta("CurrentRace", Value::Int8(r));
        }
    }
    Ok(())
}
