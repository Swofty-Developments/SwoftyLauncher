//! The stock export: every folder the editor reads from the game, made in order and stamped as each one is whole.

use std::cell::OnceCell;
use std::path::Path;

use super::archive::Loaded;
use super::driver;
use super::fonts;
use super::index::Index;
use super::kits::{self, Team};
use super::model;
use super::myteam;
use super::sheets;
use super::stamp::{self, Stamp};
use super::teams::{self, Car};
use super::tyres;
use super::wheel;
use super::wing;
use crate::{Error, Result, io_err};
use swofty_formats::car_model::CarModel;

/// What the run reports: a folder ready (made now or already there), one that failed, and the end.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Event {
    Ready { step: usize, of: usize, id: String },
    Failed { id: String, error: String },
    Finished { failed: usize },
}

/// What the export reads for the folders: the game, and the picture index of its kits, built the first time a kit needs it.
struct Ctx<'a> {
    game: &'a Path,
    index: OnceCell<Index>,
}

impl Ctx<'_> {
    fn index(&self) -> Result<&Index> {
        if self.index.get().is_none() {
            let built = Index::build(self.game)?;
            let _ = self.index.set(built);
        }
        self.index
            .get()
            .ok_or_else(|| Error::Other("the picture index is not there".into()))
    }
}

/// One folder of the export.
#[derive(Debug, Clone, PartialEq, Eq)]
enum Job {
    Fonts,
    Tyres,
    Car(Car),
    Driver(&'static str),
    Kit(Team),
    MyTeam,
}

impl Job {
    fn id(&self) -> String {
        match self {
            Job::Fonts => "fonts".to_owned(),
            Job::Tyres => "tyres25".to_owned(),
            Job::Car(car) => car.id(),
            Job::Driver(part) => format!("driver/{part}"),
            Job::Kit(team) => format!("kits/{}", team.folder()),
            Job::MyTeam => format!("kits/{}", myteam::FOLDER),
        }
    }

    fn make(&self, ctx: &Ctx<'_>, dir: &Path) -> Result<()> {
        match self {
            Job::Fonts => screen_font(ctx.game, dir),
            Job::Tyres => tyres::write(ctx.game, dir),
            Job::Car(car) => car_folder(car, ctx.game, dir),
            Job::Driver(part) => driver::write_part(ctx.game, part, dir),
            Job::Kit(team) => kits::write(ctx.game, ctx.index()?, team, dir),
            Job::MyTeam => myteam::write(ctx.game, ctx.index()?, dir),
        }
    }
}

/// The folder of the screen font: its one file, screen.ttf.
fn screen_font(game: &Path, dir: &Path) -> Result<()> {
    let ttf = fonts::screen_font(game)?.ok_or_else(|| Error::Other("the game has no screen font".into()))?;
    let file = dir.join("screen.ttf");
    std::fs::write(&file, ttf).map_err(io_err(&file))
}

/// Makes every stock folder of `game` in `out`, in the order the editor needs them, calling `on` as each is ready or
/// has failed. A folder the stamp lists for this game and format is skipped. One folder that fails does not stop the
/// rest.
pub fn stock(game: &Path, out: &Path, mut on: impl FnMut(Event)) -> Result<()> {
    let game_id = stamp::game_id(game)?;
    std::fs::create_dir_all(out).map_err(io_err(out))?;
    let mut stamp = Stamp::read(out, &game_id);
    let ctx = Ctx {
        game,
        index: OnceCell::new(),
    };
    let mut jobs = vec![Job::Fonts, Job::Tyres];
    jobs.extend(teams::stock_cars(game).into_iter().map(Job::Car));
    jobs.extend(driver::PARTS.iter().map(|p| Job::Driver(*p)));
    let mut failed = 0;
    let mut listed = Vec::new();
    match kits::teams(game) {
        Ok(found) => listed.extend(found.into_iter().map(Job::Kit)),
        Err(e) => {
            failed += 1;
            on(Event::Failed {
                id: "kits".to_owned(),
                error: e.to_string(),
            });
        }
    }
    jobs.extend(listed);
    jobs.push(Job::MyTeam);
    let of = jobs.len();
    for (i, job) in jobs.iter().enumerate() {
        let id = job.id();
        let step = i + 1;
        if stamp.done.contains(&id) && out.join(&id).is_dir() {
            on(Event::Ready { step, of, id });
            continue;
        }
        match folder(out, &id, |dir| job.make(&ctx, dir)) {
            Ok(()) => {
                stamp.done.push(id.clone());
                stamp.write(out)?;
                on(Event::Ready { step, of, id });
            }
            Err(e) => {
                failed += 1;
                on(Event::Failed {
                    id,
                    error: e.to_string(),
                });
            }
        }
    }
    on(Event::Finished { failed });
    Ok(())
}

/// Makes the folder `out/id`: its contents are written under a temporary name, and the folder is renamed into place
/// only when they are all there.
fn folder(out: &Path, id: &str, build: impl FnOnce(&Path) -> Result<()>) -> Result<()> {
    let dst = out.join(id);
    let parent = dst.parent().unwrap_or(out).to_path_buf();
    std::fs::create_dir_all(&parent).map_err(io_err(&parent))?;
    let name = dst
        .file_name()
        .map(|n| n.to_string_lossy().into_owned())
        .unwrap_or_default();
    let tmp = parent.join(format!(".{name}.tmp"));
    if tmp.exists() {
        std::fs::remove_dir_all(&tmp).map_err(io_err(&tmp))?;
    }
    std::fs::create_dir_all(&tmp).map_err(io_err(&tmp))?;
    if let Err(e) = build(&tmp) {
        let _ = std::fs::remove_dir_all(&tmp);
        return Err(e);
    }
    if dst.exists() {
        std::fs::remove_dir_all(&dst).map_err(io_err(&dst))?;
    }
    std::fs::rename(&tmp, &dst).map_err(io_err(&dst))
}

/// One stock car's folder: its model and pieces, its sheets, its rear wing and the steering wheel in `wheel/`.
fn car_folder(car: &Car, game: &Path, dir: &Path) -> Result<()> {
    let archive = Loaded::open(&car.erp, |_, _| true)?;
    let shared = shared_archives(game, car.season)?;
    let model = CarModel::read(&archive)?;
    let mut blob = Vec::new();
    let pieces = model::pieces(&model, &mut blob)?;
    let sheets = sheets::write_sheets(&archive, game, dir)?;
    let wing = wing::of(&archive);
    write_car(dir, &blob, &pieces, &sheets, wing)?;
    let sources = wheel::Sources {
        car: &archive,
        shared: &shared,
    };
    wheel::write(game, &dir.join("wheel"), &sources, &model.stem, &pieces, &blob)
}

/// The season's archives that every car of it shares, the ones the car's own archive is looked up after.
fn shared_archives(game: &Path, season: u32) -> Result<Vec<Loaded>> {
    let root = game
        .join("2025_asset_groups")
        .join(format!("f1_{season}_vehicle_package"))
        .join("teams");
    let mut out = Vec::new();
    for file in ["common.erp", "common_fom.erp"] {
        let path = root.join(file);
        if path.is_file() {
            out.push(Loaded::open(&path, |name, _| {
                name.ends_with(".image") || name.ends_with(".material")
            })?);
        }
    }
    Ok(out)
}

/// Writes car.bin and car.json, the latter with the pieces, the sheets and the wing.
pub fn write_car(
    dir: &Path,
    blob: &[u8],
    pieces: &[model::Piece],
    sheets: &[String],
    wing: Option<wing::Wing>,
) -> Result<()> {
    #[derive(serde::Serialize)]
    struct CarJson<'a> {
        pieces: &'a [model::Piece],
        sheets: &'a [String],
        wing: Option<wing::Wing>,
    }
    let bin = dir.join("car.bin");
    std::fs::write(&bin, blob).map_err(io_err(&bin))?;
    let json = dir.join("car.json");
    let text = serde_json::to_vec(&CarJson { pieces, sheets, wing })
        .map_err(|e| Error::Other(format!("car.json: {e}")))?;
    std::fs::write(&json, text).map_err(io_err(&json))
}
