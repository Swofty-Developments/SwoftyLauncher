use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

use sha2::{Digest, Sha256};
use swofty_formats::car_model::{self, CarFile, CarModel, Finish, Part, Slot};

use crate::game_folder::baseline::hex;

use super::Bases;
use crate::asset::{AssetOp, FileOp, Op, Origin, Source};
use crate::erp::{CarResources, ErpBuild};
use crate::games::f1_25::build::{Pipeline, source_dir};
use crate::ops::{CarFinish, CarOp, CarSlot};
use crate::planner::car_target;
use crate::{Error, Result};

/// Bumped whenever what a car's composed archive depends on changes, so a cached one is never taken for it.
const VERSION: u32 = 6;

/// What a `car.*` op does to a car's resources: the real swap and removal, or a stand-in in tests.
pub trait CarSwap {
    /// The library's notes on the change, each a line for the build to warn with.
    fn swap(
        &self,
        target: &mut dyn CarFile,
        source: &dyn CarFile,
        part: &Part,
    ) -> swofty_formats::Result<Vec<String>>;
    fn remove(&self, target: &mut dyn CarFile, slot: Slot) -> swofty_formats::Result<Vec<String>>;
    /// How many indices each index buffer of the car holds before any op.
    fn index_counts(&self, _car: &dyn CarFile) -> swofty_formats::Result<BTreeMap<String, u32>> {
        Ok(BTreeMap::new())
    }
    /// Takes out what the ops before left unused past those counts. A car the game can't draw is an error.
    fn compact(&self, _car: &mut dyn CarFile, _stock: &BTreeMap<String, u32>) -> swofty_formats::Result<()> {
        Ok(())
    }
    /// Gives the meshes the game draws for parts that come off the shapes the car now has.
    fn refresh_parts(&self, _car: &mut dyn CarFile) -> swofty_formats::Result<()> {
        Ok(())
    }
}

/// The car model library's swap and removal, as the build calls them.
pub struct CarModelSwap;

impl CarSwap for CarModelSwap {
    fn swap(
        &self,
        target: &mut dyn CarFile,
        source: &dyn CarFile,
        part: &Part,
    ) -> swofty_formats::Result<Vec<String>> {
        car_model::swap(target, source, std::slice::from_ref(part)).map(|r| r.notes)
    }

    fn remove(&self, target: &mut dyn CarFile, slot: Slot) -> swofty_formats::Result<Vec<String>> {
        car_model::remove(target, &[slot]).map(|r| r.notes)
    }

    fn index_counts(&self, car: &dyn CarFile) -> swofty_formats::Result<BTreeMap<String, u32>> {
        car_model::index_counts(car)
    }

    fn compact(&self, car: &mut dyn CarFile, stock: &BTreeMap<String, u32>) -> swofty_formats::Result<()> {
        car_model::compact(car, stock).map(|_| ())
    }

    fn refresh_parts(&self, car: &mut dyn CarFile) -> swofty_formats::Result<()> {
        car_model::refresh_parts(car).map(|_| ())
    }
}

/// Where the ops read from and write to: the names, paths and the specials of each car, and the cache.
pub struct Job<'a> {
    pub name: &'a dyn Fn(&Origin) -> String,
    pub archives: &'a dyn Fn(&str) -> PathBuf,
    pub source: &'a dyn Fn(&Op, &Source) -> Result<PathBuf>,
    pub specials: &'a dyn Fn(&str) -> Vec<String>,
    pub cache: &'a Path,
    pub swap: &'a dyn CarSwap,
}

fn model_slot(slot: CarSlot) -> Slot {
    match slot {
        CarSlot::Nose => Slot::Nose,
        CarSlot::FrontWing => Slot::FrontWing,
        CarSlot::Sidepods => Slot::Sidepods,
        CarSlot::EngineCover => Slot::EngineCover,
        CarSlot::Floor => Slot::Floor,
        CarSlot::Diffuser => Slot::Diffuser,
        CarSlot::RearWing => Slot::RearWing,
        CarSlot::Halo => Slot::Halo,
        CarSlot::Mirrors => Slot::Mirrors,
        CarSlot::CameraWing => Slot::CameraWing,
        CarSlot::Wheels => Slot::Wheels,
        CarSlot::Brakes => Slot::Brakes,
        CarSlot::Suspension => Slot::Suspension,
        CarSlot::SteeringWheel => Slot::SteeringWheel,
        CarSlot::Chassis => Slot::Chassis,
    }
}

/// The car archives a car's specials are: the archives in its folder named `<stem>_<suffix>.erp`, out of
/// `candidates`, the archive paths of the folder.
pub fn specials_of(car: &str, candidates: &[String]) -> Vec<String> {
    let Some((dir, file)) = car.rsplit_once('/') else {
        return Vec::new();
    };
    let Some(stem) = file.strip_suffix(".erp").or_else(|| file.strip_suffix(".ERP")) else {
        return Vec::new();
    };
    let prefix = format!("{}_", stem.to_ascii_lowercase());
    let mut out: Vec<String> = candidates
        .iter()
        .filter(|c| {
            let Some((cdir, cfile)) = c.rsplit_once('/') else {
                return false;
            };
            let lower = cfile.to_ascii_lowercase();
            cdir.eq_ignore_ascii_case(dir)
                && lower.starts_with(&prefix)
                && lower.ends_with(".erp")
                && lower.len() > prefix.len() + ".erp".len()
        })
        .cloned()
        .collect();
    out.sort();
    out.dedup();
    out
}

/// The shared car model of the My Team cars and the FOM car, in the `common_fom.erp` of a season's teams
/// folder. Its full name starts with the season's own `eaid://` root.
const FOM_MODEL: &str = "/teams/fom_car/idf/fom_car.idf?render";

/// The `common_fom.erp` of the team folder `car` is in, when `car` is a team's `wep` archive.
pub(in crate::games::f1_25::build) fn model_home_of(car: &str) -> Option<String> {
    match car.split('/').collect::<Vec<_>>().as_slice() {
        [root, vehicle, teams, _, wep, _] if wep.eq_ignore_ascii_case("wep") => {
            Some(format!("{root}/{vehicle}/{teams}/common_fom.erp"))
        }
        _ => None,
    }
}

/// The `common.erp` a `common_fom.erp` car has a copy of the shared model in, when `car` is one.
pub(in crate::games::f1_25::build) fn fom_copy_of(car: &str) -> Option<String> {
    match car.split('/').collect::<Vec<_>>().as_slice() {
        [root, vehicle, teams, file] if file.eq_ignore_ascii_case("common_fom.erp") => {
            Some(format!("{root}/{vehicle}/{teams}/common.erp"))
        }
        _ => None,
    }
}

/// How a car archive is changed: a car, one of its specials, or the copy of the shared model in a `common.erp`.
#[derive(Clone, Debug, PartialEq, Eq)]
enum Role {
    Car { model_in: Option<String> },
    Special,
    Companion,
}

impl Role {
    fn tag(&self) -> String {
        match self {
            Role::Car { model_in } => format!("car:{}", model_in.as_deref().unwrap_or_default()),
            Role::Special => "special".to_owned(),
            Role::Companion => "companion".to_owned(),
        }
    }
}

/// The archives whose copy of the shared car model decides what `car` gets: `common_fom.erp` for a team's `wep`
/// archive, and the `common.erp` beside a `common_fom.erp` car.
pub(in crate::games::f1_25::build) fn shared_model_homes(car: &str) -> Vec<String> {
    model_home_of(car).into_iter().chain(fom_copy_of(car)).collect()
}

/// The archive paths in the game folder's copy of `car`'s folder, as `<folder>/<name>`.
pub(in crate::games::f1_25::build) fn on_disk_specials(game_dir: &Path, car: &str) -> Vec<String> {
    let Some((dir, _)) = car.rsplit_once('/') else {
        return Vec::new();
    };
    let names: Vec<String> = std::fs::read_dir(game_dir.join(dir))
        .into_iter()
        .flatten()
        .flatten()
        .filter_map(|e| e.file_name().into_string().ok())
        .map(|n| format!("{dir}/{n}"))
        .collect();
    specials_of(car, &names)
}

fn digest(path: &Path) -> String {
    match std::fs::read(path) {
        Ok(data) => hex(&Sha256::digest(&data)),
        Err(_) => "missing".to_owned(),
    }
}

/// Applies the winning `car.*` ops of `ops` to their cars: per car, removes, then parts, then textures, then paint, with the
/// car's specials getting the removes and parts. Each op is atomic, so a failing one leaves its car as it was and
/// gives a warning; `winner` says which ops the conflicts left in.
pub fn apply(
    erps: &mut ErpBuild,
    ops: &[Op],
    winner: &dyn Fn(&Op) -> bool,
    job: &Job,
    warnings: &mut Vec<String>,
) -> Result<()> {
    let mut cars: BTreeMap<String, (String, Vec<&Op>)> = BTreeMap::new();
    for op in ops.iter().filter(|op| winner(op)) {
        let AssetOp::Car(c) = &op.op else {
            continue;
        };
        cars.entry(c.car().to_ascii_lowercase())
            .or_insert_with(|| (c.car().to_owned(), Vec::new()))
            .1
            .push(op);
    }
    for (rel, mut group) in cars.into_values() {
        group.sort_by_key(|op| match &op.op {
            AssetOp::Car(CarOp::Remove { .. }) => 0,
            AssetOp::Car(CarOp::Part { .. } | CarOp::Model { .. }) => 1,
            AssetOp::Car(CarOp::Wheel { .. }) => 2,
            AssetOp::Car(CarOp::Texture { .. }) => 3,
            AssetOp::Car(CarOp::Paint { .. } | CarOp::Wing { .. }) => 4,
            _ => 5,
        });
        let structural: Vec<&Op> = group
            .iter()
            .copied()
            .filter(|op| {
                !matches!(
                    op.op,
                    AssetOp::Car(CarOp::Texture { .. } | CarOp::Paint { .. } | CarOp::Shape { .. })
                )
            })
            .collect();
        let model_in = model_home_of(&rel).filter(|home| erps.holds(home, FOM_MODEL));
        let mut archives = vec![(rel.clone(), Role::Car { model_in })];
        if let Some(copy) = fom_copy_of(&rel).filter(|copy| erps.holds(copy, FOM_MODEL)) {
            archives.push((copy, Role::Companion));
        }
        archives.extend((job.specials)(&rel).into_iter().map(|s| (s, Role::Special)));
        for (arch, role) in archives {
            let ops: &[&Op] = if role == Role::Special {
                &structural
            } else {
                &group
            };
            if let Err(e) = apply_archive(erps, &arch, &role, ops, job, warnings) {
                let who = group.last().map(|op| (job.name)(&op.origin)).unwrap_or_default();
                warnings.push(format!("{who}: {arch} is not changed: {e}"));
            }
        }
    }
    Ok(())
}

fn apply_archive(
    erps: &mut ErpBuild,
    arch: &str,
    role: &Role,
    ops: &[&Op],
    job: &Job,
    warnings: &mut Vec<String>,
) -> Result<()> {
    let Some(origin) = ops.last().map(|op| op.origin.to_string()) else {
        return Ok(());
    };
    let Some(key) = erps.car_key(arch)? else {
        let mut notes = Notes::default();
        compose(erps, arch, &origin, ops, role, job, &mut notes)?;
        warnings.extend(notes.lines());
        return Ok(());
    };
    let cached = job.cache.join(format!(
        "car-{}.erp",
        hex(&cache_key(&key, arch, role, ops, job)?)
    ));
    if let Ok(bytes) = std::fs::read(&cached) {
        if let Some((noted, erp)) = decode_cached(&bytes)
            && erps
                .edit_car(arch, &origin, &mut |car| car.put_changed(erp))
                .is_ok()
        {
            warnings.extend(noted);
            return Ok(());
        }
        std::fs::remove_file(&cached).ok();
    }
    let mut notes = Notes::default();
    let car = compose(erps, arch, &origin, ops, role, job, &mut notes)?;
    warnings.extend(notes.lines());
    if notes.failed.is_empty()
        && let Err(e) = store_cached(job.cache, &cached, &notes.noted, &car)
    {
        warnings.push(format!(
            "{origin}: {arch}: the result could not be kept for next time: {e}"
        ));
    }
    Ok(())
}

/// What composing a car archive said: the operations that failed, which left their slot stock and are never cached,
/// and the notes on the operations that succeeded, which a cached archive keeps with it.
#[derive(Default)]
struct Notes {
    failed: Vec<String>,
    noted: Vec<String>,
}

impl Notes {
    fn lines(&self) -> Vec<String> {
        self.failed.iter().chain(&self.noted).cloned().collect()
    }
}

/// A cached archive's file: the length of its notes as eight little-endian bytes, the notes as JSON, then the
/// archive's changed resources.
fn encode_cached(noted: &[String], erp: &[u8]) -> Result<Vec<u8>> {
    let notes = serde_json::to_vec(noted).map_err(|e| Error::Other(e.to_string()))?;
    let mut out = (notes.len() as u64).to_le_bytes().to_vec();
    out.extend_from_slice(&notes);
    out.extend_from_slice(erp);
    Ok(out)
}

/// Splits a cached file into its notes and archive bytes; `None` for a file that does not have that shape.
fn decode_cached(bytes: &[u8]) -> Option<(Vec<String>, &[u8])> {
    let len = usize::try_from(u64::from_le_bytes(bytes.get(..8)?.try_into().ok()?)).ok()?;
    let end = 8usize.checked_add(len)?;
    let notes = bytes.get(8..end)?;
    let erp = bytes.get(end..)?;
    Some((serde_json::from_slice(notes).ok()?, erp))
}

/// The cache key of a car archive's composed result: its content key, the winning ops and their sources, and the
/// pipeline version.
fn cache_key(
    key: &str,
    arch: &str,
    role: &Role,
    ops: &[&Op],
    job: &Job,
) -> Result<sha2::digest::Output<Sha256>> {
    let mut h = Sha256::new();
    h.update(VERSION.to_le_bytes());
    h.update(env!("SWOFTY_PIPELINE"));
    h.update(key.as_bytes());
    h.update(arch.to_ascii_lowercase());
    h.update(role.tag());
    for op in ops {
        h.update(serde_json::to_vec(&op.op).map_err(|e| Error::Other(e.to_string()))?);
        h.update(op.origin.to_string());
        if let AssetOp::Car(c) = &op.op {
            for src in c.sources() {
                h.update(digest(&(job.source)(op, src).unwrap_or_default()));
            }
            for rel in c.archives() {
                h.update(digest(&(job.archives)(rel)));
            }
            if let CarOp::Wheel {
                car, lights: Some(_), ..
            } = c
            {
                for common in commons_of(car, job) {
                    h.update(digest(&common));
                }
            }
        }
    }
    Ok(h.finalize())
}

/// Writes a composed car's changed resources and its notes to `cached` through a temporary file, so a crash leaves no
/// torn file.
fn store_cached(dir: &Path, cached: &Path, noted: &[String], car: &CarResources) -> Result<()> {
    std::fs::create_dir_all(dir).map_err(|e| Error::Other(e.to_string()))?;
    let tmp = cached.with_extension("erp.tmp");
    std::fs::write(&tmp, encode_cached(noted, &car.changed_archive()?)?)
        .map_err(|e| Error::Other(e.to_string()))?;
    std::fs::rename(&tmp, cached).map_err(|e| Error::Other(e.to_string()))
}

fn compose(
    erps: &mut ErpBuild,
    arch: &str,
    origin: &str,
    ops: &[&Op],
    role: &Role,
    job: &Job,
    notes: &mut Notes,
) -> Result<CarResources> {
    erps.edit_car(arch, origin, &mut |car| {
        // Without a model that can be read there is nothing to count, and the op itself says what is wrong.
        let stock = job.swap.index_counts(&*car).ok();
        for op in ops {
            let before = car.clone();
            let who = (job.name)(&op.origin);
            let done = apply_op(car, op, role, job).and_then(|lines| {
                if let Some(stock) = &stock
                    && !matches!(op.op, AssetOp::Car(CarOp::Texture { .. } | CarOp::Wing { .. }))
                {
                    job.swap.compact(car, stock).map_err(|e| e.to_string())?;
                }
                Ok(lines)
            });
            match done {
                Ok(lines) => notes
                    .noted
                    .extend(lines.into_iter().map(|l| format!("{who}: {arch}: {l}"))),
                Err(why) => {
                    *car = before;
                    notes
                        .failed
                        .push(format!("{who}: {arch}: {why}; the slot stays stock"));
                }
            }
        }
        if stock.is_some() {
            let before = car.clone();
            if let Err(why) = job.swap.refresh_parts(car) {
                *car = before;
                notes
                    .noted
                    .push(format!("{arch}: parts that come off keep their old shape: {why}"));
            }
        }
        Ok(())
    })
}

/// What an op that changes the car's shape leaves on an archive without a car model.
fn no_model(role: &Role) -> std::result::Result<Vec<String>, String> {
    match role {
        Role::Car { model_in: Some(home) } => {
            Err(format!("this archive has no car model; the model is in {home}"))
        }
        Role::Car { model_in: None } => Err("this archive has no car model".to_owned()),
        _ => Ok(Vec::new()),
    }
}

fn read_source(op: &Op, source: &Source, job: &Job) -> std::result::Result<Vec<u8>, String> {
    let path = (job.source)(op, source).map_err(|e| e.to_string())?;
    std::fs::read(&path).map_err(|e| format!("{}: {e}", source.path))
}

/// The shared archives that may hold the rev lights of the car `rel`: its own teams folder's, then the game's.
fn commons_of(rel: &str, job: &Job) -> Vec<PathBuf> {
    let own = rel
        .split_once("/teams/")
        .map(|(package, _)| format!("{package}/teams/common.erp"));
    let game = ["2026", "2025"].map(|y| format!("2025_asset_groups/f1_{y}_vehicle_package/teams/common.erp"));
    own.into_iter()
        .chain(game)
        .map(|rel| (job.archives)(&rel))
        .collect()
}

fn apply_op(
    car: &mut CarResources,
    op: &Op,
    role: &Role,
    job: &Job,
) -> std::result::Result<Vec<String>, String> {
    let AssetOp::Car(c) = &op.op else {
        return Ok(Vec::new());
    };
    let slot_name = |slot: CarSlot| format!("slot {}", slot.name());
    if let (Role::Special, CarOp::Part { .. } | CarOp::Model { .. } | CarOp::Remove { .. }) = (role, c)
        && !CarModel::is_in(&*car)
    {
        return Ok(Vec::new());
    }
    if let (
        Role::Car { model_in: Some(home) },
        CarOp::Part { .. } | CarOp::Model { .. } | CarOp::Remove { .. },
    ) = (role, c)
        && !CarModel::is_in(&*car)
    {
        return Err(format!("this archive has no car model; the model is in {home}"));
    }
    match c {
        CarOp::Remove { slot, .. } => {
            car_model_call(job.swap.remove(car, model_slot(*slot)), &slot_name(*slot))
        }
        CarOp::Part {
            slot,
            from,
            offset,
            scale,
            rotate,
            finish,
            ..
        } => {
            let finish = match finish {
                CarFinish::Livery => Finish::Livery,
                CarFinish::Carbon => Finish::Carbon,
                CarFinish::Own => {
                    return Err(format!(
                        "{}: its own materials aren't supported yet",
                        slot_name(*slot)
                    ));
                }
            };
            let part = Part {
                slot: model_slot(*slot),
                offset: *offset,
                scale: *scale,
                rotate: *rotate,
                finish,
            };
            let source = match (&from.archive, &from.source) {
                (Some(archive), None) => {
                    let path = (job.archives)(archive);
                    if !path.is_file() {
                        return Err(format!(
                            "{archive} is not in the game or an add-on, so {} is not taken",
                            slot_name(*slot)
                        ));
                    }
                    CarResources::open(&path).map_err(|e| e.to_string())?
                }
                (None, Some(src)) => {
                    let path = (job.source)(op, src).map_err(|e| e.to_string())?;
                    CarResources::open(&path).map_err(|e| e.to_string())?
                }
                _ => return Err("from needs exactly one of archive or source".to_owned()),
            };
            car_model_call(job.swap.swap(car, &source, &part), &slot_name(*slot))
        }
        CarOp::Texture { resource, source, .. } => {
            match role {
                Role::Special => return Ok(Vec::new()),
                Role::Companion if car.kind(resource).is_none() => return Ok(Vec::new()),
                _ => {}
            }
            let path = (job.source)(op, source).map_err(|e| e.to_string())?;
            let src = CarResources::open(&path).map_err(|e| e.to_string())?;
            let res = src
                .resource(resource)
                .cloned()
                .ok_or_else(|| format!("texture {resource} is not in {}", source.path))?;
            car.put_resource(res)
                .map(|()| Vec::new())
                .map_err(|e| e.to_string())
        }
        // The handling step sets it, before the archives are composed.
        CarOp::Wing { .. } => Ok(Vec::new()),
        CarOp::Wheel {
            car: rel,
            model,
            colour,
            surface,
            lights,
        } => {
            if !CarModel::is_in(&*car) {
                return no_model(role);
            }
            let read = |s: &Source| read_source(op, s, job);
            let (model, colour, surface) = (read(model)?, read(colour)?, read(surface)?);
            let made = wheel::Made {
                car: rel,
                model: &model,
                colour: &colour,
                surface: &surface,
                lights: lights.as_deref(),
            };
            wheel::apply(car, &made, &commons_of(rel, job))
                .map(|()| Vec::new())
                .map_err(|e| format!("the steering wheel can't be used: {e}"))
        }
        CarOp::Model { slot, model, .. } => {
            if !CarModel::is_in(&*car) {
                return no_model(role);
            }
            let bytes = read_source(op, model, job)?;
            let part = car_model::ModelPart::parse(&bytes).map_err(|e| e.to_string())?;
            car_model::fit_model(car, model_slot(*slot), &part)
                .map(|_| Vec::new())
                .map_err(|e| format!("{}: the model can't be used: {e}", slot_name(*slot)))
        }
        CarOp::Shape { recipe, .. } => {
            if !CarModel::is_in(&*car) {
                return no_model(role);
            }
            let bytes = read_source(op, recipe, job)?;
            shape::apply(car, &bytes)
                .map(|()| Vec::new())
                .map_err(|e| format!("the shape can't be used: {e}"))
        }
        CarOp::Paint {
            layout,
            colour,
            surface,
            ..
        } => {
            if !CarModel::is_in(&*car) {
                return no_model(role);
            }
            let read = |s: &Source| read_source(op, s, job);
            let surface = surface.as_ref().map(read).transpose()?;
            paint::apply(car, &read(layout)?, &read(colour)?, surface.as_deref())
                .map(|()| Vec::new())
                .map_err(|e| format!("the paint can't be used: {e}"))
        }
    }
}

fn car_model_call(
    result: swofty_formats::Result<Vec<String>>,
    what: &str,
) -> std::result::Result<Vec<String>, String> {
    result.map_err(|e| format!("{what} cannot be taken: {e}"))
}

impl Pipeline<'_, '_> {
    /// Applies the build's `car.*` ops to the car archives in `erps`, once the ERP ops are.
    pub(super) fn apply_cars(&mut self, erps: &mut ErpBuild, cars: &[Op], bases: &Bases) -> Result<()> {
        let run = self.run;
        let who = self.planner.who_writes();
        let winner = |op: &Op| match &op.op {
            AssetOp::Car(c) => who.last_writer(&[car_target(c)]).is_some_and(|o| *o == op.origin),
            _ => false,
        };
        let name = |o: &Origin| run.origin_name(&o.to_string());
        let archives = |rel: &str| bases.path(rel);
        let source = |op: &Op, s: &Source| Ok(s.resolve(&source_dir(run.store, &op.origin.addon, s.root))?);
        let puts: Vec<String> = bases.puts.keys().cloned().collect();
        let game = run.game.dir.clone();
        let specials = |rel: &str| {
            let mut found = on_disk_specials(&game, rel);
            found.extend(specials_of(rel, &puts));
            found.sort();
            found.dedup();
            found
        };
        let cache = run.store.root.join("cache").join(crate::cache::ARCHIVES_DIR);
        let job = Job {
            name: &name,
            archives: &archives,
            source: &source,
            specials: &specials,
            cache: &cache,
            swap: &CarModelSwap,
        };
        let mut warnings = Vec::new();
        apply(erps, cars, &winner, &job, &mut warnings)?;
        self.built.warnings.extend(warnings);
        Ok(())
    }
}

/// Every archive the `car.*` ops `cars` change or read from, for the build to treat as edited: each car, the specials
/// of the cars a part or a remove changes (from the game folder and from the archives `files` put), and the
/// `common.erp` copy of the shared model beside a `common_fom.erp` car. Sorted. `cars` must be spelled.
pub(in crate::games::f1_25::build) fn car_edits(game_dir: &Path, cars: &[Op], files: &[Op]) -> Vec<String> {
    let puts: Vec<String> = files
        .iter()
        .filter_map(|op| match &op.op {
            AssetOp::File(FileOp::Put { target, .. }) => Some(target.clone()),
            _ => None,
        })
        .collect();
    let mut out: Vec<String> = Vec::new();
    for op in cars {
        let AssetOp::Car(c) = &op.op else {
            continue;
        };
        out.push(c.car().to_owned());
        out.extend(fom_copy_of(c.car()));
        if let CarOp::Part { .. } | CarOp::Remove { .. } = c {
            out.extend(on_disk_specials(game_dir, c.car()));
            out.extend(specials_of(c.car(), &puts));
        }
    }
    out.sort();
    out.dedup();
    out
}

/// The game folder's spelling of `rel`, each folder and the file as the game has them, matched without regard to case;
/// a name the folder does not have stays as written.
pub(in crate::games::f1_25) fn game_spelling(game_dir: &Path, rel: &str) -> String {
    let mut here = game_dir.to_path_buf();
    let mut parts = Vec::new();
    for comp in rel.split('/') {
        let found = std::fs::read_dir(&here)
            .into_iter()
            .flatten()
            .flatten()
            .filter_map(|e| e.file_name().into_string().ok())
            .find(|n| n.eq_ignore_ascii_case(comp))
            .unwrap_or_else(|| comp.to_owned());
        here.push(&found);
        parts.push(found);
    }
    parts.join("/")
}

/// Gives the car and game archive paths of each `car.*` op in `ops` the game folder's spelling.
pub(in crate::games::f1_25::build) fn spell_cars(game_dir: &Path, ops: &mut [Op]) {
    for op in ops {
        if let AssetOp::Car(c) = &mut op.op {
            c.map_paths(|p| game_spelling(game_dir, p));
        }
    }
}

/// The `car.*` ops of `cars` with their paths in the game folder's spelling, as the build reads them.
pub(in crate::games::f1_25::build) fn spelled_cars(game_dir: &Path, cars: &[Op]) -> Vec<Op> {
    let mut out = cars.to_vec();
    spell_cars(game_dir, &mut out);
    out
}

mod paint;
mod shape;
#[cfg(test)]
mod tests;
mod wheel;
