//! `swofty --game f1_manager_24 career ...`: F1 Manager 2024's career saves in the DB Editor: list them, show a
//! section or a table, change a cell, add and remove a section's rows, put races on and off the calendar, and export
//! or import the whole database. Every write backs the save up first. The CLI makes edits the launcher doesn't offer
//! yet (no box run has shown the game takes them), for those box runs.

use std::path::{Path, PathBuf};
use std::process::ExitCode;

use anyhow::{Context, Result, bail};
use clap::Subcommand;
use swofty_core::game::GameId;
use swofty_core::games::f1_manager_24::career::grid::Grid;
use swofty_core::games::f1_manager_24::career::{Career, Change, Did, View, names, sections};
use swofty_core::games::f1_manager_24::saves;

use crate::commands::{Execute, Invocation};

const PAGE: i64 = 50;

#[derive(Subcommand)]
pub(crate) enum CareerCommand {
    #[command(about = "List the career saves, newest first")]
    List {
        #[arg(
            long,
            help = "Saves folder (default: the game's, found through Steam or %LOCALAPPDATA%)"
        )]
        dir: Option<PathBuf>,
    },
    #[command(
        about = "Show a save: its career and sections, or one section's rows (--section) or a table's (--table)"
    )]
    Show {
        save: String,
        #[arg(long, help = "A section: career, drivers, teams, calendar, regulations, ...")]
        section: Option<String>,
        #[arg(long, help = "A table of the career database")]
        table: Option<String>,
        #[arg(long, help = "Only rows with this text")]
        search: Option<String>,
        #[arg(long, default_value_t = 0, help = "Rows of a table to skip")]
        offset: i64,
        #[arg(long, help = "Print JSON")]
        json: bool,
        #[arg(long)]
        dir: Option<PathBuf>,
    },
    #[command(about = "Set a cell of a table by its rowid, check it, and write the save back after a backup")]
    Set {
        save: String,
        table: String,
        rowid: i64,
        field: String,
        value: String,
        #[arg(long)]
        dir: Option<PathBuf>,
    },
    #[command(
        about = "Set a field of a section's row (by the row id `show --section` prints; several as 1,4,7, or all) and write the save back after a backup"
    )]
    Edit {
        save: String,
        section: String,
        row: String,
        field: String,
        value: String,
        #[arg(long)]
        dir: Option<PathBuf>,
    },
    #[command(
        about = "Add a row to a section, or to a list under a row (section/list/row id): a copy of row --from, or a fresh one; then write the save back after a backup"
    )]
    AddRow {
        save: String,
        section: String,
        #[arg(long, help = "The row id to copy")]
        from: Option<i64>,
        #[arg(long)]
        dir: Option<PathBuf>,
    },
    #[command(
        about = "Remove a row from a section, or from a list under a row (section/list/row id), and write the save back after a backup"
    )]
    RemoveRow {
        save: String,
        section: String,
        row: i64,
        #[arg(long)]
        dir: Option<PathBuf>,
    },
    #[command(
        about = "Write who holds every seat of every team, with contract terms and race numbers, as JSON (to stdout or --out)"
    )]
    GridExport {
        save: String,
        #[arg(long)]
        out: Option<PathBuf>,
        #[arg(long)]
        dir: Option<PathBuf>,
    },
    #[command(
        about = "Put a grid from grid-export (this career's or another's) into the save and write it back after a backup"
    )]
    GridImport {
        save: String,
        file: PathBuf,
        #[arg(long)]
        dir: Option<PathBuf>,
    },
    #[command(about = "Find rows in every section by their label, and tables by name")]
    Search {
        save: String,
        #[arg(required = true, num_args = 1..)]
        text: Vec<String>,
        #[arg(long, default_value_t = 50)]
        limit: usize,
        #[arg(long)]
        dir: Option<PathBuf>,
    },
    #[command(
        about = "Make a preset across the whole save (max-facilities, equal-cars) and write the save back after a backup"
    )]
    Preset {
        save: String,
        id: String,
        #[arg(long)]
        dir: Option<PathBuf>,
    },
    #[command(
        about = "Swap the seats of two people of one kind (by the row ids `show` prints): teams, seats, car numbers and race engineers; a free agent takes the other's seat"
    )]
    Swap {
        save: String,
        a: i64,
        b: i64,
        #[arg(long)]
        dir: Option<PathBuf>,
    },
    #[command(
        about = "Put a track on the current season's calendar before its first race (on --date, or the free weekend nearest its usual one) and write the save back after a backup"
    )]
    AddRace {
        save: String,
        #[arg(help = "The track: its name (Monaco, Albert Park) or its id")]
        track: String,
        #[arg(long, help = "The race day as YYYY-MM-DD")]
        date: Option<String>,
        #[arg(long)]
        dir: Option<PathBuf>,
    },
    #[command(
        about = "Take a race off the current season's calendar before its first race (by the row id `show --section calendar` prints) and write the save back after a backup"
    )]
    RemoveRace {
        save: String,
        race: i64,
        #[arg(long)]
        dir: Option<PathBuf>,
    },
    #[command(about = "Write a save's career database out as a SQLite file")]
    Export {
        save: String,
        db: PathBuf,
        #[arg(long)]
        dir: Option<PathBuf>,
    },
    #[command(about = "Put a SQLite file's database into a save, after a backup")]
    Import {
        save: String,
        db: PathBuf,
        #[arg(long)]
        dir: Option<PathBuf>,
    },
    #[command(about = "List the backups the editor kept, newest first")]
    Backups,
}

impl Execute for CareerCommand {
    fn execute(self, invocation: &Invocation) -> Result<ExitCode> {
        if invocation.game.info.game != GameId::F1Manager24 {
            bail!(
                "{} has no DB Editor for saves here; it is for F1 Manager 2024: swofty --game f1_manager_24 career",
                invocation.game.info.name
            );
        }
        let root = &invocation.store.root;
        match self {
            Self::List { dir } => {
                let dir = folder(dir)?;
                let listed = saves::list(&dir);
                if listed.is_empty() {
                    println!("no career saves in {}", dir.display());
                }
                for l in listed {
                    let career = l.meta.as_ref().map_or_else(String::new, describe);
                    println!("{:12} {}  {career}", l.name, stamp(l.modified));
                }
            }
            Self::Show {
                save,
                section,
                table,
                search,
                offset,
                json,
                dir,
            } => {
                let career = Career::open(&locate(&save, dir)?)?;
                match (section, table) {
                    (Some(s), _) => {
                        let mut view = career.view(&s)?;
                        if let Some(q) = search.as_deref().map(str::to_lowercase) {
                            view.rows.retain(|r| {
                                r.label.to_lowercase().contains(&q)
                                    || r.cells.iter().any(|c| c.text.to_lowercase().contains(&q))
                            });
                        }
                        match json {
                            true => println!("{}", serde_json::to_string_pretty(&view)?),
                            false => print!("{}", view_text(&view)),
                        }
                    }
                    (None, Some(t)) => {
                        let page = career.db().rows(&t, search.as_deref(), offset, PAGE)?;
                        if json {
                            println!("{}", serde_json::to_string_pretty(&page)?);
                        } else {
                            let names: Vec<&str> = page.columns.iter().map(|c| c.name.as_str()).collect();
                            println!(
                                "{} · {} rows · rowid | {}",
                                page.table,
                                page.total,
                                names.join(" | ")
                            );
                            for r in &page.rows {
                                let cells: Vec<String> = r.cells.iter().map(|c| c.text()).collect();
                                println!("{:>6} | {}", r.rowid, cells.join(" | "));
                            }
                            if page.total > offset + PAGE {
                                println!("… --offset {} for more", offset + PAGE);
                            }
                        }
                    }
                    (None, None) => {
                        if let Some(m) = career.meta() {
                            println!("{}", describe(&m));
                        }
                        println!(
                            "sections: {}",
                            sections::list().map(|s| s.id).collect::<Vec<_>>().join(", ")
                        );
                        for t in career.db().tables()? {
                            println!("{:48} {:>7} rows", t.name, t.rows);
                        }
                    }
                }
            }
            Self::Set {
                save,
                table,
                rowid,
                field,
                value,
                dir,
            } => {
                let path = locate(&save, dir)?;
                let mut career = Career::open(&path)?;
                let made = career.set_raw(&table, rowid, &field, &value)?;
                write(root, &mut career, &made)?;
            }
            Self::Swap { save, a, b, dir } => {
                let path = locate(&save, dir)?;
                let mut career = Career::open(&path)?;
                let made = career.swap_seats(a, b)?;
                write(root, &mut career, &made)?;
            }
            Self::Edit {
                save,
                section,
                row,
                field,
                value,
                dir,
            } => {
                let path = locate(&save, dir)?;
                let mut career = Career::open(&path)?;
                let view = career.view(&section)?;
                if let Some(f) = view.field(&field).map(|i| &view.fields[i]).filter(|f| !f.proven) {
                    eprintln!(
                        "note: no box run has shown F1 Manager 2024 takes a change of {} yet",
                        f.label
                    );
                }
                let rows = match row.trim() {
                    "all" => view.rows.iter().map(|r| r.id).collect(),
                    list => list
                        .split(',')
                        .map(|id| {
                            id.trim()
                                .parse::<i64>()
                                .with_context(|| format!("{id:?} is not a row id"))
                        })
                        .collect::<Result<Vec<_>>>()?,
                };
                let made = career.set_rows(&section, &rows, &field, &value)?;
                write(root, &mut career, &made)?;
            }
            Self::AddRow {
                save,
                section,
                from,
                dir,
            } => {
                let path = locate(&save, dir)?;
                let mut career = Career::open(&path)?;
                let (row, made) = career.add_row(&section, from)?;
                write(root, &mut career, &made)?;
                println!("row {row} added to {section}");
            }
            Self::RemoveRow {
                save,
                section,
                row,
                dir,
            } => {
                let path = locate(&save, dir)?;
                let mut career = Career::open(&path)?;
                let made = career.remove_row(&section, row)?;
                write(root, &mut career, &made)?;
            }
            Self::GridExport { save, out, dir } => {
                let path = locate(&save, dir)?;
                let json = Career::open(&path)?.grid()?.to_json()?;
                match out {
                    Some(out) => {
                        std::fs::write(&out, json).with_context(|| format!("writing {}", out.display()))?;
                        println!("wrote {}", out.display());
                    }
                    None => println!("{json}"),
                }
            }
            Self::GridImport { save, file, dir } => {
                let text =
                    std::fs::read_to_string(&file).with_context(|| format!("reading {}", file.display()))?;
                let grid = Grid::from_json(&text)?;
                let path = locate(&save, dir)?;
                let mut career = Career::open(&path)?;
                let (notes, made) = career.import_grid(&grid)?;
                for note in notes {
                    eprintln!("note: {note}");
                }
                write(root, &mut career, &made)?;
            }
            Self::Search {
                save,
                text,
                limit,
                dir,
            } => {
                let path = locate(&save, dir)?;
                let career = Career::open(&path)?;
                for hit in career.search(&text.join(" "), limit)? {
                    match hit.row {
                        Some(row) => println!("{}\t{row}\t{}", hit.section, hit.label),
                        None => println!("table\t{}", hit.label),
                    }
                }
            }
            Self::Preset { save, id, dir } => {
                let path = locate(&save, dir)?;
                let mut career = Career::open(&path)?;
                let made = career.preset(&id)?;
                write(root, &mut career, &made)?;
            }
            Self::AddRace {
                save,
                track,
                date,
                dir,
            } => {
                let path = locate(&save, dir)?;
                let mut career = Career::open(&path)?;
                let track = track_id(&career, &track)?;
                let day = date
                    .map(|d| names::day(&d).with_context(|| format!("{d} is not a YYYY-MM-DD date")))
                    .transpose()?;
                let made = career.add_race(track, day)?;
                write(root, &mut career, &made)?;
            }
            Self::RemoveRace { save, race, dir } => {
                let path = locate(&save, dir)?;
                let mut career = Career::open(&path)?;
                let made = career.remove_race(race)?;
                write(root, &mut career, &made)?;
            }
            Self::Export { save, db, dir } => {
                Career::open(&locate(&save, dir)?)?.export(&db)?;
                println!("wrote {}", db.display());
            }
            Self::Import { save, db, dir } => {
                let path = locate(&save, dir)?;
                let mut career = Career::open(&path)?;
                career.import(&db)?;
                write(root, &mut career, &[])?;
            }
            Self::Backups => {
                for b in saves::backups(root) {
                    println!("{}", b.display());
                }
            }
        }
        Ok(ExitCode::SUCCESS)
    }
}

fn folder(dir: Option<PathBuf>) -> Result<PathBuf> {
    dir.or_else(saves::folder)
        .context("F1 Manager 2024's saves folder wasn't found; pass --dir <folder>")
}

/// A save named by its path, or by its name in the saves folder (`save0`, `autosave.sav`).
fn locate(save: &str, dir: Option<PathBuf>) -> Result<PathBuf> {
    let as_path = Path::new(save);
    if as_path.is_file() {
        return Ok(as_path.to_path_buf());
    }
    let dir = folder(dir)?;
    [dir.join(save), dir.join(format!("{save}.sav"))]
        .into_iter()
        .find(|p| p.is_file())
        .with_context(|| {
            format!(
                "no save {save} in {}; see swofty --game f1_manager_24 career list",
                dir.display()
            )
        })
}

/// A track named by its id, or by the name of one that can go on the current season's calendar.
fn track_id(career: &Career, track: &str) -> Result<i64> {
    if let Ok(id) = track.trim().parse() {
        return Ok(id);
    }
    let squash = |s: &str| {
        s.chars()
            .filter(|c| c.is_alphanumeric())
            .collect::<String>()
            .to_lowercase()
    };
    let tracks = career.addable_tracks()?;
    tracks
        .iter()
        .find(|(_, name)| squash(name) == squash(track))
        .map(|(id, _)| *id)
        .with_context(|| {
            let names: Vec<&str> = tracks.iter().map(|(_, n)| n.as_str()).collect();
            format!(
                "{track} can't go on the calendar; these can: {}",
                names.join(", ")
            )
        })
}

fn write(root: &Path, career: &mut Career, made: &[Change]) -> Result<()> {
    if saves::game_running() {
        bail!(
            "close F1 Manager 2024 first: it keeps the career it has loaded and its next save would replace this one"
        );
    }
    for c in made {
        match c.did {
            Did::Set => println!("{}: {} -> {}", c.label, c.before.text(), c.edit.value.text()),
            Did::Insert => println!("{}: added {} row {}", c.label, c.edit.table, c.edit.rowid),
            Did::Delete => println!("{}: took away {} row {}", c.label, c.edit.table, c.edit.rowid),
        }
    }
    match career.save(root)? {
        Some(backup) => println!("saved {} (backup {})", career.path.display(), backup.display()),
        None => println!("saved {}", career.path.display()),
    }
    Ok(())
}

fn describe(m: &saves::Meta) -> String {
    format!(
        "{} {} · {} · {} · race {} of {}",
        m.first_name,
        m.last_name,
        names::spaced(&names::pretty(&m.team)),
        names::date(m.day),
        m.current_race,
        m.races_in_season
    )
}

fn stamp(secs: i64) -> String {
    let date = names::date(secs.div_euclid(86_400) + 25_569);
    let rem = secs.rem_euclid(86_400);
    format!("{date} {:02}:{:02}", rem / 3600, rem % 3600 / 60)
}

fn view_text(view: &View) -> String {
    let mut out = format!("{} · {} rows\n", view.title, view.rows.len());
    let keys: Vec<String> = view
        .fields
        .iter()
        .map(|f| match (f.editable, f.proven) {
            (true, true) => format!("{}*", f.key),
            (true, false) => format!("{}?", f.key),
            (false, _) => f.key.clone(),
        })
        .collect();
    out.push_str(&format!("{:>6} | {:28} | {}\n", "id", "row", keys.join(" | ")));
    for r in &view.rows {
        let cells: Vec<&str> = r.cells.iter().map(|c| c.text.as_str()).collect();
        out.push_str(&format!("{:>6} | {:28} | {}\n", r.id, r.label, cells.join(" | ")));
    }
    out.push_str("* can be changed with career edit <save> <section> <id> <field> <value>\n");
    if view.fields.iter().any(|f| f.editable && !f.proven) {
        out.push_str("? can be changed the same way, but no box run has shown the game takes it yet\n");
    }
    let ops = view.row_ops;
    if ops.add || ops.remove {
        let what = match (ops.add, ops.remove) {
            (true, true) => "added (career add-row) and removed (career remove-row)",
            (true, false) => "added (career add-row)",
            _ => "removed (career remove-row)",
        };
        let proven = match ops.proven {
            true => "",
            false => ", not shown in a box run yet",
        };
        out.push_str(&format!("rows can be {what}{proven}\n"));
    }
    for c in &view.children {
        out.push_str(&format!(
            "list {} under each row: --section {}/{}/<id>\n",
            c.title, view.id, c.key
        ));
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn modified_times_read_as_utc() {
        assert_eq!(stamp(0), "1970-01-01 00:00");
        assert_eq!(stamp(1_765_500_000), "2025-12-12 00:40");
    }
}
