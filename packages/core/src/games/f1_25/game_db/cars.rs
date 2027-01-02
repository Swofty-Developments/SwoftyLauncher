//! The cars a profile has: the game's own and the ones its addons add or replace, read from the database of the
//! profile's last build, with the cars DLL code registers at boot merged in from the core's `effective.json`.

use std::cell::{OnceCell, RefCell};
use std::collections::{BTreeMap, HashMap, HashSet};
use std::path::{Component, Path, PathBuf};

use serde::Deserialize;
use serde_json::Value;
use swofty_formats::erp::ErpFile;
use swofty_formats::gvdb::Gvdb;
use swofty_formats::lng::Lng;

use crate::asset::{AssetOp, FileKind, FileOp, OpFile};
use crate::build::source_dir;
use crate::launcher::{ProfileCar, ProfileCars};
use crate::manifest::AddonManifest;
use crate::store::Store;
use crate::{Result, io_err};

const PACKAGES: &str = "entrants.vehicles.vehicle_packages.vehicle_package";
const VEHICLES: &str = "entrants.vehicles.vehicle";
const ENTRANTS: &str = "entrants.entrant_lists.entrants.entrant";
const TEAMS: &str = "entrants.teams.team";
const LINEUP: &str = "entrants.entrant_lists.entrant_list";
const REFERENCE: &str = "entrant_reference";
const ARCHIVES: &str = "2025_asset_groups";
const FILENAME: &str = "[FILENAME]";
const GAME_PREFIX: &str = "game/";
const REGISTERED: &str = "vehicle";
const LOCALISED: &str = "lng_";
const LANGUAGE: &str = "eng";
const COMMON_MODEL: &str = "common_fom.erp";

#[derive(Deserialize, Default)]
struct Listing {
    #[serde(default)]
    addons: BTreeMap<String, String>,
    #[serde(default)]
    replace: BTreeMap<String, PathBuf>,
    #[serde(default)]
    add: BTreeMap<String, PathBuf>,
    #[serde(default)]
    loader: BTreeMap<String, PathBuf>,
}

/// An add-on the build holds, with the folders its sources sit in and its place in the profile's load order.
#[derive(Debug, Clone, PartialEq)]
struct Owner {
    addon: String,
    name: Option<String>,
    version: String,
    rank: usize,
    dirs: Vec<PathBuf>,
}

/// What a build put in place of the game's own files, and which add-on put each of them.
#[derive(Debug, Default)]
struct Build {
    files: BTreeMap<String, PathBuf>,
    owners: Vec<Owner>,
}

impl Build {
    /// The build's file for the game path `rel`, matched ignoring ASCII case, with the spelling the build has.
    fn file(&self, rel: &str) -> Option<(&str, &PathBuf)> {
        self.files
            .iter()
            .find(|(k, _)| k.eq_ignore_ascii_case(rel))
            .map(|(k, v)| (k.as_str(), v))
    }

    fn owner(&self, src: &Path) -> Option<&Owner> {
        self.owners
            .iter()
            .find(|o| o.dirs.iter().any(|d| src.starts_with(d)))
    }
}

/// The car rows of a profile, sorted as [`for_profile`] returns them: the game's own before any add-on's.
type Key = (bool, usize, String, String);

/// What the profile's add-ons and build give a car: the rest of its inputs are in the database.
struct Ctx<'a> {
    db: &'a Gvdb,
    build: &'a Build,
    game: &'a Path,
    original: &'a dyn Fn(&str) -> PathBuf,
    /// The add-on in load order whose `file.put` writes an archive, and the file it names, when one does.
    put: &'a dyn Fn(&str) -> Option<(String, PathBuf)>,
    addons: &'a BTreeMap<String, AddonManifest>,
    enabled: &'a [String],
    english: &'a HashMap<String, String>,
    models: &'a Models,
}

/// The model archive each archive resolves to in one call, by its lowercased game path.
#[derive(Default)]
struct Models(RefCell<HashMap<String, Option<String>>>);

impl Ctx<'_> {
    /// The add-on that owns `archive` in the build, with the file it puts. A game path the build does not touch is the
    /// game's own. When the build's file is an add-on's, that add-on owns it; otherwise the add-on whose `file.put` the
    /// build edited does.
    fn owner_of(&self, archive: &str) -> Option<(Owner, PathBuf)> {
        let (_, src) = self.build.file(archive)?;
        if let Some(owner) = self.build.owner(src) {
            return Some((owner.clone(), src.clone()));
        }
        let (id, path) = (self.put)(archive)?;
        let owner = self.build.owners.iter().find(|o| o.addon == id)?.clone();
        Some((owner, path))
    }

    fn rank(&self, addon: &str) -> usize {
        self.enabled.iter().position(|e| e == addon).unwrap_or(usize::MAX)
    }

    /// The game path `rel` spelled as the game folder has it, which Linux matches exactly; `rel` when the folder has none.
    fn spelled(&self, rel: &str) -> String {
        real_case(&self.game.join(rel))
            .and_then(|p| {
                p.strip_prefix(self.game)
                    .ok()
                    .map(|r| r.to_string_lossy().into_owned())
            })
            .unwrap_or_else(|| rel.to_owned())
    }

    /// Where the game path `rel` can be read now: the add-on's file when it owns `rel`, else the stock file.
    fn file_of(&self, rel: &str) -> Option<PathBuf> {
        self.owner_of(rel)
            .map(|(_, p)| p)
            .filter(|p| p.is_file())
            .or_else(|| Some((self.original)(rel)).filter(|p| p.is_file()))
    }

    /// The archive that holds the model of the car archive `archive`, remembered for the call.
    fn model_of(&self, archive: &str) -> Option<String> {
        let key = archive.to_ascii_lowercase();
        if let Some(found) = self.models.0.borrow().get(&key) {
            return found.clone();
        }
        let found = model_of_with(
            archive,
            &|rel| self.file_of(rel).is_some_and(|p| model_in(&p)),
            &|rel| self.spelled(rel),
        );
        self.models.0.borrow_mut().insert(key, found.clone());
        found
    }

    /// The English name of the team row `team`: its `display_name` read through the English table when it is a key.
    fn team_name(&self, team: &str) -> Option<String> {
        let row = row_of(self.db, TEAMS, team)?;
        let name = field(self.db, &row, "display_name")?;
        match name.starts_with(LOCALISED) {
            true => self.english.get(&name).cloned(),
            false => Some(name),
        }
    }

    /// One car's row, from the archive it names and the add-on that owns it. `owner` is the record's add-on when
    /// no build puts the archive; the add-on that puts it is the owner.
    fn car(&self, label: String, parts: Parts, owner: Option<&str>) -> (Key, ProfileCar) {
        let archive = self.spelled(&parts.archive);
        let (addon, addon_name, addon_version, rank, file) = match self.owner_of(&archive) {
            Some((o, path)) => (Some(o.addon), o.name, Some(o.version), o.rank, Some(path)),
            None => match owner {
                Some(id) => {
                    let m = self.addons.get(id);
                    (
                        Some(id.to_owned()),
                        m.map(|m| m.name.clone()),
                        m.map(|m| m.version.to_string()),
                        self.rank(id),
                        None,
                    )
                }
                None => (None, None, None, 0, None),
            },
        };
        let file = file
            .filter(|p| p.is_file())
            .or_else(|| Some((self.original)(&archive)).filter(|p| p.is_file()));
        let model = self.model_of(&archive);
        let model_file = model.as_deref().and_then(|m| self.file_of(m));
        let key = (addon.is_some(), rank, parts.package.clone(), label.clone());
        let car = ProfileCar {
            file,
            model,
            model_file,
            stock: self.build.file(&archive).is_none(),
            specials: specials(&archive, &parts.asset, self.build, self.game),
            class: parts.class,
            addon,
            addon_name,
            addon_version,
            label,
            package: parts.package,
            name: parts.team.as_ref().and_then(|t| self.team_name(t)),
            team: parts.team,
            archive,
        };
        (key, car)
    }
}

/// The archive holding the model of the car archive `archive`: itself when `has` says it holds one, else the
/// `common_fom.erp` in the nearest `teams` folder above it when that one does. `spell` gives that file's game spelling.
fn model_of_with(
    archive: &str,
    has: &dyn Fn(&str) -> bool,
    spell: &dyn Fn(&str) -> String,
) -> Option<String> {
    if has(archive) {
        return Some(archive.to_owned());
    }
    let parts: Vec<&str> = archive.split('/').collect();
    let dirs = &parts[..parts.len().saturating_sub(1)];
    let teams = dirs.iter().rposition(|p| p.eq_ignore_ascii_case("teams"))?;
    let common = spell(&format!("{}/{COMMON_MODEL}", parts[..=teams].join("/")));
    has(&common).then_some(common)
}

/// Whether the archive at `path` has a model resource, read from its index alone.
fn model_in(path: &Path) -> bool {
    ErpFile::open(path).is_ok_and(|file| file.erp.resources.iter().any(|r| is_model(&r.name)))
}

/// A model resource: a `/teams/` path ending in `.idf?render` with no `&`.
fn is_model(name: &str) -> bool {
    name.contains("/teams/") && name.ends_with(".idf?render") && !name.contains('&')
}

/// The parts of a car row that [`Ctx::car`] resolves.
struct Parts {
    archive: String,
    asset: String,
    package: String,
    class: String,
    team: Option<String>,
}

/// The rows of the table at `path`, as their prefix: `path_0`, `path_1` and so on.
fn instances(db: &Gvdb, path: &str) -> Vec<String> {
    let (container, row) = path.rsplit_once('.').unwrap_or(("", path));
    (0..db.instance_count(container, row).unwrap_or(0))
        .map(|i| format!("{path}_{i}"))
        .collect()
}

fn field(db: &Gvdb, row: &str, name: &str) -> Option<String> {
    db.get_text(&format!("{row}.{name}"))
        .map(|t| t.trim().to_owned())
        .filter(|t| !t.is_empty())
}

/// The row of the table at `path` whose `_metadata_` is `label`.
fn row_of(db: &Gvdb, path: &str, label: &str) -> Option<String> {
    instances(db, path)
        .into_iter()
        .find(|row| field(db, row, "_metadata_").as_deref() == Some(label))
}

fn archive_of(resource: &str, asset: &str) -> String {
    format!("{ARCHIVES}/{}.erp", resource.replace(FILENAME, asset))
}

/// The team each vehicle is driven for by the line-ups: the team that has more than half of the line-up rows that
/// name the vehicle. A row's own field wins; an empty one is the field of the entrant template its `entrant_reference`
/// names, and a reference that names no template gives none. A vehicle no team has more than half of has no entry.
fn entered_teams(db: &Gvdb) -> HashMap<String, String> {
    let templates: HashMap<String, String> = instances(db, ENTRANTS)
        .into_iter()
        .filter_map(|row| Some((field(db, &row, "_metadata_")?, row)))
        .collect();
    let mut lineups: HashMap<String, Vec<Option<String>>> = HashMap::new();
    for list in instances(db, LINEUP) {
        for row in instances(db, &format!("{list}.entrant")) {
            let template = field(db, &row, REFERENCE).and_then(|r| templates.get(&r));
            let own =
                |name: &str| field(db, &row, name).or_else(|| template.and_then(|t| field(db, t, name)));
            let Some(vehicle) = own("vehicle") else {
                continue;
            };
            lineups.entry(vehicle).or_default().push(own("team"));
        }
    }
    lineups
        .into_iter()
        .filter_map(|(vehicle, teams)| {
            let total = teams.len();
            let mut counts: BTreeMap<String, usize> = BTreeMap::new();
            for team in teams.into_iter().flatten() {
                *counts.entry(team).or_default() += 1;
            }
            counts
                .into_iter()
                .find(|(_, n)| n * 2 > total)
                .map(|(team, _)| (vehicle, team))
        })
        .collect()
}

/// The game-relative paths of the special liveries beside `archive`, `<asset>_<suffix>.erp` in its folder, matched
/// ignoring ASCII case, from the build's files and the game's own folder.
fn specials(archive: &str, asset: &str, build: &Build, game: &Path) -> Vec<String> {
    let Some((dir, _)) = archive.rsplit_once('/') else {
        return Vec::new();
    };
    let prefix = format!("{dir}/{asset}_").to_ascii_lowercase();
    let is_special = |rel: &str| {
        rel.to_ascii_lowercase()
            .strip_prefix(&prefix)
            .and_then(|rest| rest.strip_suffix(".erp"))
            .is_some_and(|suffix| !suffix.is_empty() && !suffix.contains('/'))
    };
    let mut out: BTreeMap<String, String> = BTreeMap::new();
    for rel in build.files.keys().filter(|rel| is_special(rel)) {
        out.entry(rel.to_ascii_lowercase()).or_insert_with(|| rel.clone());
    }
    if let Ok(entries) = std::fs::read_dir(game.join(dir)) {
        for entry in entries.flatten() {
            let rel = format!("{dir}/{}", entry.file_name().to_string_lossy());
            if is_special(&rel) {
                out.entry(rel.to_ascii_lowercase()).or_insert(rel);
            }
        }
    }
    out.into_values().collect()
}

/// The cars of the database: one per vehicle row that names a package row and an asset file, so a car several rows
/// use comes once per row.
fn rows(ctx: &Ctx) -> Vec<(Key, ProfileCar)> {
    let db = ctx.db;
    let packages: HashMap<String, String> = instances(db, PACKAGES)
        .into_iter()
        .filter_map(|row| Some((field(db, &row, "_metadata_")?, field(db, &row, "resource_path")?)))
        .collect();
    let entered = entered_teams(db);
    let mut out = Vec::new();
    for row in instances(db, VEHICLES) {
        let (Some(label), Some(package), Some(asset)) = (
            field(db, &row, "_metadata_"),
            field(db, &row, "vehicle_package"),
            field(db, &row, "asset_filename"),
        ) else {
            continue;
        };
        let Some(resource) = packages.get(&package) else {
            continue;
        };
        let parts = Parts {
            archive: archive_of(resource, &asset),
            class: field(db, &row, "performance_class").unwrap_or_default(),
            team: entered.get(&label).cloned(),
            package,
            asset,
        };
        out.push(ctx.car(label, parts, None));
    }
    out
}

/// The cars `effective.json` holds under `vehicle` that DLL code registers at boot. Only a record with status `ok`
/// whose owner is an add-on on in the profile counts. Its package and asset come from the record, else from its donor
/// car row. Labels the database already has are left out.
fn registered(ctx: &Ctx, text: &str, taken: &HashSet<String>) -> Vec<(Key, ProfileCar)> {
    let Ok(Value::Object(map)) = serde_json::from_str::<Value>(text) else {
        return Vec::new();
    };
    let section = |name: &str| map.get(name).and_then(Value::as_object);
    let text_at = |v: &Value, path: &[&str]| {
        path.iter()
            .try_fold(v, |v, key| v.get(*key))
            .and_then(Value::as_str)
            .filter(|s| !s.is_empty())
            .map(str::to_owned)
    };
    let strip = |s: String| s.strip_prefix(GAME_PREFIX).map_or(s.clone(), str::to_owned);
    let mut teams: HashMap<String, String> = HashMap::new();
    for rec in section("content.package").into_iter().flatten().map(|(_, r)| r) {
        if text_at(rec, &["status"]).as_deref() != Some("ok") {
            continue;
        }
        let Some(entries) = rec.pointer("/value/teams").and_then(Value::as_array) else {
            continue;
        };
        for entry in entries {
            if let (Some(vehicle), Some(team)) = (text_at(entry, &["vehicle"]), text_at(entry, &["team"])) {
                let label = team.rsplit('/').next().unwrap_or(&team).to_owned();
                teams.entry(vehicle).or_insert(label);
            }
        }
    }
    let mut out = Vec::new();
    for (key, rec) in section(REGISTERED).into_iter().flatten() {
        if text_at(rec, &["status"]).as_deref() != Some("ok") {
            continue;
        }
        let Some(owner) = text_at(rec, &["owner"]).filter(|o| ctx.enabled.contains(o)) else {
            continue;
        };
        let Some(value) = rec.get("value") else {
            continue;
        };
        let label =
            text_at(value, &["label"]).unwrap_or_else(|| key.rsplit('/').next().unwrap_or(key).to_owned());
        if taken.contains(&label) {
            continue;
        }
        let donor = text_at(value, &["donor"])
            .map(strip)
            .and_then(|d| row_of(ctx.db, VEHICLES, &d));
        let package = text_at(value, &["package"]).map(strip).or_else(|| {
            donor
                .as_ref()
                .and_then(|row| field(ctx.db, row, "vehicle_package"))
        });
        let resource = package.as_deref().and_then(|p| {
            row_of(ctx.db, PACKAGES, p)
                .and_then(|row| field(ctx.db, &row, "resource_path"))
                .or_else(|| registry_resource(section("vehicle.package"), p))
        });
        let asset = text_at(value, &["ai", "asset_filename"]).or_else(|| {
            donor
                .as_ref()
                .and_then(|row| field(ctx.db, row, "asset_filename"))
        });
        let (Some(resource), Some(asset), Some(package)) = (resource, asset, package) else {
            continue;
        };
        let class = text_at(value, &["performance_class"])
            .or_else(|| {
                donor
                    .as_ref()
                    .and_then(|row| field(ctx.db, row, "performance_class"))
            })
            .unwrap_or_default();
        let parts = Parts {
            archive: archive_of(&resource, &asset),
            asset,
            package,
            class,
            team: teams.get(key).cloned(),
        };
        out.push(ctx.car(label, parts, Some(&owner)));
    }
    out
}

/// The resource path of the `vehicle.package` registry record whose key is `label` or ends in `/label`.
fn registry_resource(section: Option<&serde_json::Map<String, Value>>, label: &str) -> Option<String> {
    section?
        .iter()
        .find(|(k, _)| k.as_str() == label || k.ends_with(&format!("/{label}")))
        .and_then(|(_, rec)| rec.pointer("/value/resource_path")?.as_str())
        .map(|s| s.strip_prefix(GAME_PREFIX).unwrap_or(s).to_owned())
}

/// The add-ons the build holds, in load order.
fn owners(
    store: &Store,
    enabled: &[String],
    listing: &Listing,
    addons: &BTreeMap<String, AddonManifest>,
) -> Vec<Owner> {
    let mut out: Vec<Owner> = listing
        .addons
        .iter()
        .map(|(id, version)| Owner {
            addon: id.clone(),
            name: addons.get(id).map(|m| m.name.clone()),
            version: version.clone(),
            rank: enabled.iter().position(|p| p == id).unwrap_or(usize::MAX),
            dirs: vec![
                store.addon_dir(id),
                store.addon_data_dir(id),
                store.addon_cache_dir(id),
            ],
        })
        .collect();
    out.sort_by(|a, b| (a.rank, &a.addon).cmp(&(b.rank, &b.addon)));
    out
}

/// The `file.put` targets of the profile's add-ons, read once per profile: each target maps to every add-on that puts
/// it, in load order, with the file it puts.
struct Puts<'a> {
    store: &'a Store,
    enabled: &'a [String],
    addons: &'a BTreeMap<String, AddonManifest>,
    built: &'a BTreeMap<String, String>,
    by_target: OnceCell<HashMap<String, Vec<(String, PathBuf)>>>,
}

impl Puts<'_> {
    /// The add-on that puts `rel` last in load order, with the file it puts there, matched ignoring ASCII case.
    fn by(&self, rel: &str) -> Option<(String, PathBuf)> {
        self.by_target
            .get_or_init(|| self.collect())
            .get(&rel.to_ascii_lowercase())?
            .last()
            .cloned()
    }

    /// Reads the op files of each add-on in the build that names a `file.put`, and keeps those puts whose source exists.
    fn collect(&self) -> HashMap<String, Vec<(String, PathBuf)>> {
        let mut out: HashMap<String, Vec<(String, PathBuf)>> = HashMap::new();
        for id in self.enabled.iter().filter(|id| self.built.contains_key(*id)) {
            let Some(m) = self.addons.get(id) else {
                continue;
            };
            let dir = self.store.addons_dir().join(id);
            let mut ops: Vec<AssetOp> = m.operations.file_ops().collect();
            for (kind, file) in m.operations.op_files().filter(|(kind, _)| *kind != FileKind::Erp) {
                let Some(bytes) = std::fs::read(dir.join(file))
                    .ok()
                    .filter(|b| contains(b, b"file.put"))
                else {
                    continue;
                };
                if let Some(doc) = serde_json::from_slice(&bytes)
                    .ok()
                    .and_then(|doc| OpFile::from_value(doc, kind).ok())
                {
                    ops.extend(doc.ops);
                }
            }
            for op in ops {
                let AssetOp::File(FileOp::Put { source, target }) = op else {
                    continue;
                };
                let Ok(resolved) = source.resolve(&source_dir(self.store, id, source.root)) else {
                    continue;
                };
                let Some(path) = real_case(&resolved) else {
                    continue;
                };
                out.entry(target.to_ascii_lowercase())
                    .or_default()
                    .push((id.clone(), path));
            }
        }
        out
    }
}

fn contains(haystack: &[u8], needle: &[u8]) -> bool {
    haystack.windows(needle.len()).any(|w| w == needle)
}

/// The path with each component spelled as the file system has it, matched ignoring ASCII case; None when no file
/// has that name.
fn real_case(path: &Path) -> Option<PathBuf> {
    if path.is_file() {
        return Some(path.to_path_buf());
    }
    let mut out = PathBuf::new();
    for part in path.components() {
        match part {
            Component::Normal(name) => {
                let want = name.to_string_lossy();
                let found = std::fs::read_dir(&out)
                    .ok()?
                    .flatten()
                    .map(|e| e.file_name())
                    .find(|n| n.to_string_lossy().eq_ignore_ascii_case(&want))?;
                out.push(found);
            }
            other => out.push(other.as_os_str()),
        }
    }
    out.is_file().then_some(out)
}

/// The English table's entries, read from the game's own `language_eng.lng`; empty when the game has none.
fn english(store: &Store, game: &crate::install::Game) -> HashMap<String, String> {
    let Ok(path) =
        crate::game_folder::baseline::original_lang(&store.root, &game.dir, &game.identity, LANGUAGE)
    else {
        return HashMap::new();
    };
    let Ok(bytes) = std::fs::read(&path) else {
        return HashMap::new();
    };
    let Ok(lng) = Lng::parse(&bytes) else {
        return HashMap::new();
    };
    lng.entries.into_iter().map(|e| (e.key, e.value)).collect()
}

const LANGUAGE_FILE: &str = "language_eng.lng";

/// The English table with the build's copy laid over it: each key the build's file holds wins, the rest stay the
/// game's own.
fn build_english(mut table: HashMap<String, String>, build: &Build) -> HashMap<String, String> {
    let file = build.files.iter().find(|(rel, _)| {
        let rel = rel.to_ascii_lowercase();
        rel == LANGUAGE_FILE || rel.ends_with(&format!("/{LANGUAGE_FILE}"))
    });
    if let Some((_, path)) = file
        && let Ok(bytes) = std::fs::read(path)
        && let Ok(lng) = Lng::parse(&bytes)
    {
        table.extend(lng.entries.into_iter().map(|e| (e.key, e.value)));
    }
    table
}

/// The cars `profile` has, from the database of its last build, or the game's own database with `built` false
/// before its first build.
pub fn for_profile(store: &Store, game: &crate::install::Game, profile: &str) -> Result<ProfileCars> {
    let plan = crate::cache::latest_plan(&store.root.join("cache/overlay").join(profile));
    let listing: Listing = plan
        .as_deref()
        .and_then(|p| crate::read_json(p).ok())
        .unwrap_or_default();
    let db_path = plan
        .as_deref()
        .and_then(Path::parent)
        .map(|d| d.join(crate::build::GVDB))
        .filter(|p| p.is_file())
        .unwrap_or_else(|| crate::build::original(&store.root, game, crate::build::GVDB));
    let bytes = std::fs::read(&db_path).map_err(io_err(&db_path))?;
    let db = Gvdb::parse(&bytes)?;
    let enabled: Vec<String> = store.profile(profile)?.enabled().map(str::to_owned).collect();
    let addons = store.addons()?;
    let build = Build {
        files: listing
            .replace
            .iter()
            .chain(&listing.add)
            .chain(&listing.loader)
            .map(|(rel, src)| (rel.clone(), src.clone()))
            .collect(),
        owners: owners(store, &enabled, &listing, &addons),
    };
    let original = |rel: &str| crate::build::original(&store.root, game, rel);
    let models = Models::default();
    let puts = Puts {
        store,
        enabled: &enabled,
        addons: &addons,
        built: &listing.addons,
        by_target: OnceCell::new(),
    };
    let put = |rel: &str| puts.by(rel);
    let english = build_english(english(store, game), &build);
    let ctx = Ctx {
        db: &db,
        build: &build,
        game: &game.dir,
        original: &original,
        put: &put,
        addons: &addons,
        enabled: &enabled,
        english: &english,
        models: &models,
    };
    let mut cars = rows(&ctx);
    let taken: HashSet<String> = cars.iter().map(|(_, c)| c.label.clone()).collect();
    let effective = crate::stdlib::reports::path(&store.root, crate::stdlib::reports::EFFECTIVE);
    let text = std::fs::read_to_string(&effective).unwrap_or_default();
    cars.extend(registered(&ctx, &text, &taken));
    cars.sort_by(|a, b| a.0.cmp(&b.0));
    Ok(ProfileCars {
        built: plan.is_some(),
        cars: cars.into_iter().map(|(_, car)| car).collect(),
    })
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::game_folder::baseline::Identity;
    use swofty_formats::gvdb::Record;
    use swofty_formats::lng::{Entry, Lng as Table};

    const STOCK: &str = "2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/wep/ferrari.erp";
    const RED_BULL: &str = "2025_asset_groups/f1_2025_vehicle_package/teams/redbull/wep/redbull.erp";
    const TEAM_KEY: &str = "lng_team_fer_title";

    fn none(_: &str) -> Option<(String, PathBuf)> {
        None
    }

    fn dir(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("swofty-cars-{name}-{}", std::process::id()));
        std::fs::remove_dir_all(&d).ok();
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    fn put(root: &Path, rel: &str) -> PathBuf {
        let path = root.join(rel);
        std::fs::create_dir_all(path.parent().unwrap()).unwrap();
        std::fs::write(&path, b"erp").unwrap();
        path
    }

    /// A database with `packages` (label, resource path), `vehicles` (label, package, asset file, class),
    /// `teams` (label, display name) and `entrants` (vehicle, team).
    const LINEUP_0: &str = "entrants.entrant_lists.entrant_list_0";

    /// A line-up row: its `vehicle`, `team` and `entrant_reference`, where an empty string is an empty field.
    type LineUp<'a> = (&'a str, &'a str, &'a str);

    /// A database whose entrant templates are `templates` as `(label, vehicle, team)`, and whose line-ups are `lineups`,
    /// one list of rows as `(vehicle, team, reference)`.
    fn lineup_db(templates: &[(&str, &str, &str)], lineups: &[LineUp]) -> Gvdb {
        let mut records = Vec::new();
        records.push(Record::new(
            "entrants.entrant_lists.entrants._entrant_instancecount_",
            0,
            templates.len().to_string(),
        ));
        for (i, (label, vehicle, team)) in templates.iter().enumerate() {
            records.push(Record::new(&format!("{ENTRANTS}_{i}._metadata_"), 2, *label));
            records.push(Record::new(&format!("{ENTRANTS}_{i}.vehicle"), 2, *vehicle));
            records.push(Record::new(&format!("{ENTRANTS}_{i}.team"), 2, *team));
        }
        records.push(Record::new(
            "entrants.entrant_lists._entrant_list_instancecount_",
            0,
            "1",
        ));
        records.push(Record::new(
            &format!("{LINEUP_0}._entrant_instancecount_"),
            0,
            lineups.len().to_string(),
        ));
        for (i, (vehicle, team, reference)) in lineups.iter().enumerate() {
            records.push(Record::new(
                &format!("{LINEUP_0}.entrant_{i}.vehicle"),
                2,
                *vehicle,
            ));
            records.push(Record::new(&format!("{LINEUP_0}.entrant_{i}.team"), 2, *team));
            records.push(Record::new(
                &format!("{LINEUP_0}.entrant_{i}.{REFERENCE}"),
                2,
                *reference,
            ));
        }
        Gvdb::from(records)
    }

    #[test]
    fn a_line_up_row_names_its_own_vehicle_and_team() {
        let db = lineup_db(&[], &[("ferrari_2025", "ferrari", "")]);
        assert_eq!(
            entered_teams(&db).get("ferrari_2025").map(String::as_str),
            Some("ferrari")
        );
    }

    #[test]
    fn an_empty_field_of_a_line_up_row_is_the_field_of_the_template_it_names() {
        let db = lineup_db(
            &[("ferrari_tpl", "ferrari_2026", "ferrari_26")],
            &[("", "", "ferrari_tpl")],
        );
        assert_eq!(
            entered_teams(&db).get("ferrari_2026").map(String::as_str),
            Some("ferrari_26")
        );
    }

    #[test]
    fn a_line_up_row_s_own_field_wins_over_the_template() {
        let db = lineup_db(
            &[("lotus_tpl", "lotus_2025", "lotus")],
            &[("lotus_2025", "renault", "lotus_tpl")],
        );
        assert_eq!(
            entered_teams(&db).get("lotus_2025").map(String::as_str),
            Some("renault")
        );
    }

    #[test]
    fn the_team_with_more_than_half_of_a_vehicle_s_line_up_rows_is_the_team() {
        let db = lineup_db(
            &[],
            &[
                ("williams_2025", "williams", ""),
                ("williams_2025", "williams", ""),
                ("williams_2025", "mpmotorsport_24", ""),
            ],
        );
        assert_eq!(
            entered_teams(&db).get("williams_2025").map(String::as_str),
            Some("williams")
        );
    }

    #[test]
    fn a_vehicle_no_team_has_more_than_half_of_is_in_no_team() {
        let db = lineup_db(
            &[],
            &[
                ("f2_car_24", "a", ""),
                ("f2_car_24", "b", ""),
                ("f2_car_24", "c", ""),
            ],
        );
        assert!(!entered_teams(&db).contains_key("f2_car_24"));
    }

    #[test]
    fn a_tie_between_two_teams_is_in_no_team() {
        let db = lineup_db(&[], &[("car", "ferrari", ""), ("car", "mercedes", "")]);
        assert!(!entered_teams(&db).contains_key("car"));
    }

    #[test]
    fn a_reference_that_names_no_template_gives_no_team_and_no_vehicle() {
        let db = lineup_db(
            &[("ferrari_tpl", "ferrari_2026", "ferrari_26")],
            &[("", "", "nobody"), ("ferrari_2026", "", "nobody")],
        );
        assert!(entered_teams(&db).is_empty());
    }

    #[test]
    fn a_shared_team_is_found_through_templates_in_a_majority_of_line_ups() {
        let db = lineup_db(
            &[("tpl_a", "gm_cadillac_2026", "gm_cadillac_26")],
            &[
                ("", "", "tpl_a"),
                ("", "", "tpl_a"),
                ("gm_cadillac_2026", "haas", "tpl_a"),
            ],
        );
        assert_eq!(
            entered_teams(&db).get("gm_cadillac_2026").map(String::as_str),
            Some("gm_cadillac_26")
        );
    }

    fn db(
        packages: &[(&str, &str)],
        vehicles: &[(&str, &str, Option<&str>, &str)],
        teams: &[(&str, &str)],
        entrants: &[(&str, &str)],
    ) -> Gvdb {
        let mut records = Vec::new();
        let count = |records: &mut Vec<Record>, container: &str, row: &str, n: usize| {
            records.push(Record::new(
                &format!("{container}._{row}_instancecount_"),
                0,
                n.to_string(),
            ));
        };
        count(
            &mut records,
            "entrants.vehicles.vehicle_packages",
            "vehicle_package",
            packages.len(),
        );
        for (i, (label, resource)) in packages.iter().enumerate() {
            records.push(Record::new(&format!("{PACKAGES}_{i}._metadata_"), 2, *label));
            records.push(Record::new(
                &format!("{PACKAGES}_{i}.resource_path"),
                2,
                *resource,
            ));
        }
        count(&mut records, "entrants.vehicles", "vehicle", vehicles.len());
        for (i, (label, package, asset, class)) in vehicles.iter().enumerate() {
            records.push(Record::new(&format!("{VEHICLES}_{i}._metadata_"), 2, *label));
            records.push(Record::new(
                &format!("{VEHICLES}_{i}.vehicle_package"),
                2,
                *package,
            ));
            if let Some(asset) = asset {
                records.push(Record::new(&format!("{VEHICLES}_{i}.asset_filename"), 2, *asset));
            }
            records.push(Record::new(
                &format!("{VEHICLES}_{i}.performance_class"),
                2,
                *class,
            ));
        }
        count(&mut records, "entrants.teams", "team", teams.len());
        for (i, (label, name)) in teams.iter().enumerate() {
            records.push(Record::new(&format!("{TEAMS}_{i}._metadata_"), 2, *label));
            records.push(Record::new(&format!("{TEAMS}_{i}.display_name"), 2, *name));
        }
        count(&mut records, "entrants.entrant_lists", "entrant_list", 1);
        count(&mut records, LINEUP_0, "entrant", entrants.len());
        for (i, (vehicle, team)) in entrants.iter().enumerate() {
            records.push(Record::new(
                &format!("{LINEUP_0}.entrant_{i}.vehicle"),
                2,
                *vehicle,
            ));
            records.push(Record::new(&format!("{LINEUP_0}.entrant_{i}.team"), 2, *team));
        }
        Gvdb::from(records)
    }

    fn stock_db() -> Gvdb {
        db(
            &[(
                "f1_2025",
                "f1_2025_vehicle_package/teams/[FILENAME]/wep/[FILENAME]",
            )],
            &[("ferrari_2025", "f1_2025", Some("ferrari"), "A")],
            &[("ferrari_26", TEAM_KEY), ("mclaren_26", "McLaren")],
            &[("ferrari_2025", "ferrari_26")],
        )
    }

    fn english() -> HashMap<String, String> {
        HashMap::from([(TEAM_KEY.to_owned(), "Scuderia Ferrari".to_owned())])
    }

    fn owner(root: &Path, id: &str, rank: usize) -> Owner {
        Owner {
            addon: id.into(),
            name: Some("Car Addon".into()),
            version: "1.0.0".into(),
            rank,
            dirs: vec![root.join("addons").join(id)],
        }
    }

    /// The cars of `db` with the build, the puts, the English table, the profile's enabled add-ons and the
    /// `effective.json` text, sorted as [`for_profile`] sorts them.
    fn cars(
        db: &Gvdb,
        build: &Build,
        game: &Path,
        put: &dyn Fn(&str) -> Option<(String, PathBuf)>,
        english: &HashMap<String, String>,
        enabled: &[String],
        effective: &str,
    ) -> Vec<ProfileCar> {
        let original = |rel: &str| game.join(rel);
        let addons = BTreeMap::<String, AddonManifest>::new();
        let ctx = Ctx {
            db,
            build,
            game,
            original: &original,
            put,
            addons: &addons,
            enabled,
            english,
            models: &Models::default(),
        };
        let mut rows = rows(&ctx);
        let taken: HashSet<String> = rows.iter().map(|(_, c)| c.label.clone()).collect();
        rows.extend(registered(&ctx, effective, &taken));
        rows.sort_by(|a, b| a.0.cmp(&b.0));
        rows.into_iter().map(|(_, car)| car).collect()
    }

    fn one(db: &Gvdb, build: &Build, game: &Path) -> ProfileCar {
        let mut cars = cars(db, build, game, &none, &english(), &[], "");
        assert_eq!(cars.len(), 1);
        cars.remove(0)
    }

    #[test]
    fn stock_cars_come_from_the_database_and_the_game_file() {
        let game = dir("stock");
        put(&game, STOCK);
        let car = one(&stock_db(), &Build::default(), &game);
        assert_eq!(car.label, "ferrari_2025");
        assert_eq!(car.archive, STOCK);
        assert_eq!(car.file, Some(game.join(STOCK)));
        assert_eq!(car.package, "f1_2025");
        assert_eq!(car.class, "A");
        assert_eq!(car.team.as_deref(), Some("ferrari_26"));
        assert_eq!(car.name.as_deref(), Some("Scuderia Ferrari"));
        assert!(car.stock);
        assert_eq!(car.addon, None);
        assert!(car.specials.is_empty());
    }

    #[test]
    fn a_team_name_is_english_when_the_table_has_the_key_and_none_otherwise() {
        let game = dir("names");
        put(&game, STOCK);
        let database = db(
            &[(
                "f1_2025",
                "f1_2025_vehicle_package/teams/[FILENAME]/wep/[FILENAME]",
            )],
            &[
                ("keyed", "f1_2025", Some("ferrari"), "A"),
                ("literal", "f1_2025", Some("ferrari"), "A"),
                ("no_entry", "f1_2025", Some("ferrari"), "A"),
            ],
            &[
                ("keyed_team", TEAM_KEY),
                ("literal_team", "McLaren"),
                ("missing_team", "lng_team_nobody_title"),
            ],
            &[
                ("keyed", "keyed_team"),
                ("literal", "literal_team"),
                ("no_entry", "missing_team"),
            ],
        );
        let names: Vec<(String, Option<String>)> =
            cars(&database, &Build::default(), &game, &none, &english(), &[], "")
                .into_iter()
                .map(|c| (c.label, c.name))
                .collect();
        assert_eq!(
            names,
            [
                ("keyed".to_owned(), Some("Scuderia Ferrari".to_owned())),
                ("literal".to_owned(), Some("McLaren".to_owned())),
                ("no_entry".to_owned(), None),
            ]
        );
    }

    #[test]
    fn an_add_on_put_over_a_stock_slot_is_the_file_it_names() {
        let root = dir("put");
        put(&root, STOCK);
        let addon_file = put(&root, "addons/t.car/ferrari.erp");
        let mut build = Build::default();
        build.files.insert(STOCK.into(), addon_file.clone());
        build.owners.push(owner(&root, "t.car", 0));
        let car = one(&stock_db(), &build, &root);
        assert_eq!(car.file, Some(addon_file));
        assert_eq!(car.addon.as_deref(), Some("t.car"));
        assert_eq!(car.addon_name.as_deref(), Some("Car Addon"));
        assert_eq!(car.addon_version.as_deref(), Some("1.0.0"));
        assert!(!car.stock);
    }

    #[test]
    fn an_archive_an_add_on_puts_and_the_build_edits_is_the_add_on_s_own_file() {
        let root = dir("edited");
        put(&root, STOCK);
        let built = put(&root, "overlay/ferrari-built.erp");
        let addon_file = put(&root, "addons/t.car/ferrari.erp");
        let mut build = Build::default();
        build.files.insert(STOCK.into(), built);
        build.owners.push(owner(&root, "t.car", 0));
        let put_by_addon = |rel: &str| (rel == STOCK).then(|| ("t.car".to_owned(), addon_file.clone()));
        let car = cars(&stock_db(), &build, &root, &put_by_addon, &english(), &[], "").remove(0);
        assert_eq!(car.addon.as_deref(), Some("t.car"));
        assert_eq!(car.addon_name.as_deref(), Some("Car Addon"));
        assert_eq!(car.file, Some(addon_file));
        assert!(!car.stock);
    }

    #[test]
    fn an_archive_only_the_erp_ops_edit_has_no_add_on_and_the_stock_file() {
        let root = dir("erp-only");
        put(&root, STOCK);
        let built = put(&root, "overlay/ferrari-built.erp");
        let mut build = Build::default();
        build.files.insert(STOCK.into(), built);
        let car = one(&stock_db(), &build, &root);
        assert_eq!(car.addon, None);
        assert_eq!(car.file, Some(root.join(STOCK)));
        assert!(!car.stock);
    }

    #[test]
    fn a_season_car_is_read_from_the_slot_folder_it_names_and_not_the_team_s() {
        let game = dir("season");
        let archive = "2025_asset_groups/f1_2024_vehicle_package/teams/redbull/wep/redbull.erp";
        put(&game, archive);
        let season = db(
            &[(
                "f1_2024",
                "f1_2024_vehicle_package/teams/[FILENAME]/wep/[FILENAME]",
            )],
            &[("ferrari_2024", "f1_2024", Some("redbull"), "B")],
            &[],
            &[],
        );
        let car = one(&season, &Build::default(), &game);
        assert_eq!(car.archive, archive);
        assert_eq!(car.file, Some(game.join(archive)));
        assert_eq!(car.team, None);
    }

    #[test]
    fn a_car_with_no_game_file_and_no_build_has_no_file() {
        let game = dir("missing");
        let car = one(&stock_db(), &Build::default(), &game);
        assert_eq!(car.file, None);
        assert!(car.stock);
    }

    #[test]
    fn specials_are_the_liveries_beside_the_archive_named_by_the_asset_file() {
        let game = dir("specials");
        let folder = "2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/wep";
        put(&game, STOCK);
        put(&game, &format!("{folder}/ferrari_special.erp"));
        put(&game, &format!("{folder}/ferrari_.erp"));
        put(&game, &format!("{folder}/other_special.erp"));
        let mut build = Build::default();
        let added = format!("{folder}/ferrari_livery.erp");
        build.files.insert(added.clone(), game.join(&added));
        let car = one(&stock_db(), &build, &game);
        assert_eq!(
            car.specials,
            [
                format!("{folder}/ferrari_livery.erp"),
                format!("{folder}/ferrari_special.erp")
            ]
        );
    }

    #[test]
    fn a_broken_row_is_skipped_and_the_rest_are_listed() {
        let game = dir("broken");
        let broken = db(
            &[(
                "f1_2025",
                "f1_2025_vehicle_package/teams/[FILENAME]/wep/[FILENAME]",
            )],
            &[
                ("no_asset", "f1_2025", None, "A"),
                ("no_package", "f1_2019", Some("ferrari"), "A"),
                ("good", "f1_2025", Some("ferrari"), "A"),
            ],
            &[],
            &[],
        );
        let labels: Vec<String> = cars(&broken, &Build::default(), &game, &none, &english(), &[], "")
            .into_iter()
            .map(|c| c.label)
            .collect();
        assert_eq!(labels, ["good"]);
    }

    #[test]
    fn a_car_several_rows_use_is_listed_once_per_row() {
        let game = dir("my-team");
        let mine = db(
            &[(
                "f1_2025",
                "f1_2025_vehicle_package/teams/[FILENAME]/wep/[FILENAME]",
            )],
            &[
                ("ferrari_2025", "f1_2025", Some("ferrari"), "A"),
                ("ferrari_2025_mt", "f1_2025", Some("ferrari"), "A"),
            ],
            &[],
            &[],
        );
        let cars = cars(&mine, &Build::default(), &game, &none, &english(), &[], "");
        assert_eq!(cars.len(), 2);
        assert_eq!(cars[0].archive, cars[1].archive);
    }

    #[test]
    fn stock_cars_come_before_add_on_cars_and_add_ons_in_load_order() {
        let root = dir("order");
        let listed = db(
            &[(
                "f1_2025",
                "f1_2025_vehicle_package/teams/[FILENAME]/wep/[FILENAME]",
            )],
            &[
                ("later_addon", "f1_2025", Some("redbull"), "A"),
                ("stock_car", "f1_2025", Some("mclaren"), "A"),
                ("first_addon", "f1_2025", Some("ferrari"), "A"),
            ],
            &[],
            &[],
        );
        let first = put(&root, "addons/t.first/ferrari.erp");
        let later = put(&root, "addons/t.later/redbull.erp");
        let mut build = Build::default();
        build.files.insert(STOCK.into(), first);
        build.files.insert(RED_BULL.into(), later);
        build.owners.push(owner(&root, "t.later", 1));
        build.owners.push(owner(&root, "t.first", 0));
        let labels: Vec<String> = cars(&listed, &build, &root, &none, &english(), &[], "")
            .into_iter()
            .map(|c| c.label)
            .collect();
        assert_eq!(labels, ["stock_car", "first_addon", "later_addon"]);
    }

    /// An `effective.json` with one `vehicle` record of the sample's shape and its `content.package` and
    /// `vehicle.package` entries.
    fn season_record(status: &str, owner: &str, label: &str) -> String {
        format!(
            r#"{{
  "vehicle": {{
    "swofty.swofty-seasons-2008/ferrari": {{
      "status": "{status}",
      "value": {{ "label": "{label}", "donor": "game/sw08_seed_ferrari",
                  "package": "game/f1cg_f2_2017_vehicle_package", "ai": {{ "asset_filename": "mclaren" }},
                  "livery": "swofty.swofty-seasons-2008-real/ferrari" }},
      "origins": {{ "/livery": "swofty.swofty-seasons-2008-real" }},
      "owner": "{owner}"
    }}
  }},
  "content.package": {{
    "swofty.swofty-seasons-2008/sw_2008": {{
      "status": "ok",
      "value": {{ "teams": [ {{ "key": "ferrari", "team": "swofty.swofty-seasons-2008/sw08_ferrari",
                              "vehicle": "swofty.swofty-seasons-2008/ferrari" }} ] }}
    }}
  }},
  "vehicle.package": {{
    "f1cg_f2_2017_vehicle_package": {{ "status": "ok",
      "value": {{ "resource_path": "game/f1cg_f2_2017_vehicle_package/teams/[FILENAME]/wep/[FILENAME]" }} }}
  }}
}}"#
        )
    }

    /// The donor car row the record names, which the database holds.
    fn donor_db() -> Gvdb {
        db(
            &[(
                "f1_2025",
                "f1_2025_vehicle_package/teams/[FILENAME]/wep/[FILENAME]",
            )],
            &[("sw08_seed_ferrari", "f1_2025", Some("ferrari"), "A")],
            &[],
            &[],
        )
    }

    #[test]
    fn a_boot_registered_car_takes_its_archive_from_the_record_and_is_sorted_with_the_rest() {
        let game = dir("registered");
        let archive = "2025_asset_groups/f1cg_f2_2017_vehicle_package/teams/mclaren/wep/mclaren.erp";
        put(&game, archive);
        let enabled = ["swofty.swofty-seasons-2008".to_owned()];
        let text = season_record("ok", "swofty.swofty-seasons-2008", "sw08_ferrari");
        let database = db(
            &[(
                "f1_2025",
                "f1_2025_vehicle_package/teams/[FILENAME]/wep/[FILENAME]",
            )],
            &[
                ("ferrari_2025", "f1_2025", Some("ferrari"), "A"),
                ("sw08_seed_ferrari", "f1_2025", Some("ferrari"), "A"),
            ],
            &[],
            &[],
        );
        let cars = cars(
            &database,
            &Build::default(),
            &game,
            &none,
            &english(),
            &enabled,
            &text,
        );
        let labels: Vec<&str> = cars.iter().map(|c| c.label.as_str()).collect();
        assert_eq!(labels, ["ferrari_2025", "sw08_seed_ferrari", "sw08_ferrari"]);
        let car = &cars[2];
        assert_eq!(car.archive, archive);
        assert_eq!(car.file, Some(game.join(archive)));
        assert_eq!(car.package, "f1cg_f2_2017_vehicle_package");
        assert_eq!(car.class, "A");
        assert_eq!(car.addon.as_deref(), Some("swofty.swofty-seasons-2008"));
        assert!(car.stock);
        assert_eq!(car.team.as_deref(), Some("sw08_ferrari"));
        assert_eq!(car.name, None, "the team row is not in this database");
    }

    #[test]
    fn boot_registered_cars_are_only_those_ok_owned_by_an_enabled_add_on_and_not_yet_listed() {
        let game = dir("registered-skip");
        let enabled = ["swofty.swofty-seasons-2008".to_owned()];
        for text in [
            season_record("ok", "swofty.other", "sw08_ferrari"),
            season_record("error", "swofty.swofty-seasons-2008", "sw08_ferrari"),
            season_record("ok", "swofty.swofty-seasons-2008", "ferrari_2025"),
        ] {
            let cars = cars(
                &donor_db(),
                &Build::default(),
                &game,
                &none,
                &english(),
                &enabled,
                &text,
            );
            assert!(cars.iter().all(|c| c.label != "sw08_ferrari"), "{cars:?}");
        }
    }

    #[test]
    fn effective_json_that_is_not_a_record_map_gives_no_registered_cars() {
        let game = dir("not-json");
        for text in ["not json", r#"{"other":{}}"#] {
            let cars = cars(
                &donor_db(),
                &Build::default(),
                &game,
                &none,
                &english(),
                &[],
                text,
            );
            assert!(cars.iter().all(|c| c.label != "sw08_ferrari"));
        }
    }

    #[test]
    fn a_team_name_comes_from_the_build_s_english_file_when_the_build_replaces_it() {
        let root = dir("for-profile-english");
        let game_dir = root.join("F1 25");
        let identity = Identity {
            build_id: "1".into(),
            exe_sha256: "0".repeat(64),
        };
        let game = crate::install::Game {
            dir: game_dir.clone(),
            user_reg: None,
            identity: identity.clone(),
        };
        std::fs::create_dir_all(game_dir.join("game_package/gamedatabases")).unwrap();
        std::fs::write(game_dir.join(crate::build::GVDB), stock_db().to_bytes()).unwrap();
        put(&game_dir, STOCK);
        let lang = root.join("data/baseline").join(identity.key()).join("lang");
        std::fs::create_dir_all(&lang).unwrap();
        let stock_table = Table {
            entries: vec![Entry {
                key: TEAM_KEY.into(),
                value: "Scuderia Ferrari".into(),
            }],
        };
        std::fs::write(lang.join("language_eng.lng"), stock_table.to_bytes()).unwrap();
        let store = Store::new(root.join("data"));

        let overlay = root.join("data/cache/overlay/default/b1");
        std::fs::create_dir_all(overlay.join("game_package/gamedatabases")).unwrap();
        std::fs::write(overlay.join(crate::build::GVDB), stock_db().to_bytes()).unwrap();
        let built_table = Table {
            entries: vec![Entry {
                key: TEAM_KEY.into(),
                value: "Built Ferrari".into(),
            }],
        };
        let built = overlay.join("language_eng.lng");
        std::fs::write(&built, built_table.to_bytes()).unwrap();
        let lang_rel = "game_package/languages/language_eng.lng";
        let plan = serde_json::json!({
            "profile": "default",
            "addons": {},
            "replace": { lang_rel: built },
            "add": {},
            "loader": {},
        });
        std::fs::write(overlay.join(crate::build::PLAN_FILE), plan.to_string()).unwrap();

        let listed = for_profile(&store, &game, "default").unwrap();
        assert!(listed.built);
        assert_eq!(listed.cars[0].name.as_deref(), Some("Built Ferrari"));
        std::fs::remove_dir_all(&root).ok();
    }

    #[test]
    fn for_profile_reads_the_stock_database_before_a_build_and_the_add_on_s_file_after() {
        let root = dir("for-profile");
        let game_dir = root.join("F1 25");
        let identity = Identity {
            build_id: "1".into(),
            exe_sha256: "0".repeat(64),
        };
        let game = crate::install::Game {
            dir: game_dir.clone(),
            user_reg: None,
            identity: identity.clone(),
        };
        std::fs::create_dir_all(game_dir.join("game_package/gamedatabases")).unwrap();
        std::fs::write(game_dir.join(crate::build::GVDB), stock_db().to_bytes()).unwrap();
        put(&game_dir, STOCK);
        let lang = root.join("data/baseline").join(identity.key()).join("lang");
        std::fs::create_dir_all(&lang).unwrap();
        let table = Table {
            entries: vec![Entry {
                key: TEAM_KEY.into(),
                value: "Scuderia Ferrari".into(),
            }],
        };
        std::fs::write(lang.join("language_eng.lng"), table.to_bytes()).unwrap();
        let store = Store::new(root.join("data"));

        let before = for_profile(&store, &game, "default").unwrap();
        assert!(!before.built);
        assert_eq!(before.cars.len(), 1);
        assert_eq!(before.cars[0].file, Some(game_dir.join(STOCK)));
        assert!(before.cars[0].stock);
        assert_eq!(before.cars[0].name.as_deref(), Some("Scuderia Ferrari"));

        let src = root.join("src/t.car");
        std::fs::create_dir_all(src.join("files")).unwrap();
        std::fs::write(
            src.join("swofty.json"),
            r#"{ "schema_version": 1, "id": "t.car", "name": "Car Addon", "version": "1.0.0", "author": "t",
                 "compat": { "game": "f1_25" }, "operations": { "assets": ["ops.json"] } }"#,
        )
        .unwrap();
        std::fs::write(
            src.join("ops.json"),
            format!(
                r#"{{"schema_version":1,"ops":[{{"op":"file.put","source":"files/ferrari.erp","target":"{STOCK}"}}]}}"#
            ),
        )
        .unwrap();
        std::fs::write(src.join("files/ferrari.erp"), b"ERPK").unwrap();
        store.install_addon(&src).unwrap();
        let mut profile = store.profile("default").unwrap();
        profile.set_enabled("t.car", true).unwrap();
        store.save_profile(&profile).unwrap();

        let overlay = root.join("data/cache/overlay/default/b1");
        std::fs::create_dir_all(overlay.join("game_package/gamedatabases")).unwrap();
        std::fs::write(overlay.join(crate::build::GVDB), stock_db().to_bytes()).unwrap();
        std::fs::write(overlay.join("ferrari-built.erp"), b"built").unwrap();
        let plan = serde_json::json!({
            "profile": "default",
            "addons": { "t.car": "1.0.0" },
            "replace": { STOCK: overlay.join("ferrari-built.erp") },
            "add": {},
            "loader": {},
        });
        std::fs::write(overlay.join(crate::build::PLAN_FILE), plan.to_string()).unwrap();

        let after = for_profile(&store, &game, "default").unwrap();
        assert!(after.built);
        let car = &after.cars[0];
        assert_eq!(car.addon.as_deref(), Some("t.car"));
        assert_eq!(car.addon_name.as_deref(), Some("Car Addon"));
        assert_eq!(car.addon_version.as_deref(), Some("1.0.0"));
        assert_eq!(car.file, Some(store.addon_dir("t.car").join("files/ferrari.erp")));
        assert!(!car.stock);
        assert_eq!(car.name.as_deref(), Some("Scuderia Ferrari"));
    }

    fn addon_with_puts(store: &Store, root: &Path, id: &str, ops: &str) -> AddonManifest {
        let src = root.join("src").join(id);
        std::fs::create_dir_all(src.join("files")).unwrap();
        std::fs::write(
            src.join("swofty.json"),
            format!(
                r#"{{ "schema_version": 1, "id": "{id}", "name": "Car Addon", "version": "1.0.0", "author": "t",
                     "compat": {{ "game": "f1_25" }}, "operations": {{ "assets": ["ops.json"] }} }}"#
            ),
        )
        .unwrap();
        std::fs::write(src.join("ops.json"), ops).unwrap();
        std::fs::write(src.join("files/ferrari.erp"), b"ERPK").unwrap();
        store.install_addon(&src).unwrap();
        store.addons().unwrap().remove(id).unwrap()
    }

    #[test]
    fn an_untouched_car_never_asks_for_a_put_and_is_no_add_on_s() {
        let game = dir("untouched");
        put(&game, STOCK);
        let asked = std::cell::Cell::new(0);
        let put_by_addon = |rel: &str| {
            asked.set(asked.get() + 1);
            (rel == STOCK).then(|| ("t.car".to_owned(), game.join(STOCK)))
        };
        let mut build = Build::default();
        build.owners.push(owner(&game, "t.car", 0));
        let car = cars(&stock_db(), &build, &game, &put_by_addon, &english(), &[], "").remove(0);
        assert_eq!(asked.get(), 0, "a car the build leaves alone asks for no put");
        assert_eq!(car.addon, None);
        assert!(car.stock);
    }

    #[test]
    fn a_build_file_is_matched_whatever_the_case_of_its_path() {
        let root = dir("build-case");
        put(&root, STOCK);
        let built = put(&root, "overlay/ferrari-built.erp");
        let mut build = Build::default();
        build.files.insert(STOCK.to_uppercase(), built);
        let car = one(&stock_db(), &build, &root);
        assert!(!car.stock);
        assert_eq!(car.file, Some(root.join(STOCK)));
    }

    #[test]
    fn an_archive_is_spelled_as_the_game_folder_has_it() {
        let game = dir("spelling");
        let disk = "2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/wep/ferrari.erp";
        put(&game, disk);
        let database = db(
            &[(
                "f1_2025",
                "F1_2025_VEHICLE_PACKAGE/teams/[FILENAME]/wep/[FILENAME]",
            )],
            &[("ferrari_2025", "f1_2025", Some("FERRARI"), "A")],
            &[],
            &[],
        );
        let car = one(&database, &Build::default(), &game);
        assert_eq!(car.archive, disk);
        assert_eq!(car.file, Some(game.join(disk)));
        assert!(car.stock);
    }

    #[test]
    fn specials_match_ignoring_case_and_keep_the_folder_s_spelling() {
        let game = dir("special-case");
        let folder = "2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/wep";
        put(&game, STOCK);
        put(&game, &format!("{folder}/Ferrari_Special.erp"));
        let car = one(&stock_db(), &Build::default(), &game);
        assert_eq!(car.specials, [format!("{folder}/Ferrari_Special.erp")]);
    }

    #[test]
    fn a_put_target_is_matched_ignoring_case_and_is_read_once_per_profile() {
        let root = dir("puts");
        let store = Store::new(root.join("data"));
        let ops = r#"{"schema_version":1,"ops":[{"op":"file.put","source":"files/ferrari.erp",
            "target":"2025_ASSET_GROUPS/F1_2025_VEHICLE_PACKAGE/teams/FERRARI/wep/ferrari.erp"}]}"#;
        let m = addon_with_puts(&store, &root, "t.car", ops);
        let addons = BTreeMap::from([("t.car".to_owned(), m)]);
        let enabled = ["t.car".to_owned()];
        let built = BTreeMap::from([("t.car".to_owned(), "1.0.0".to_owned())]);
        let puts = Puts {
            store: &store,
            enabled: &enabled,
            addons: &addons,
            built: &built,
            by_target: OnceCell::new(),
        };
        let (id, path) = puts
            .by(STOCK)
            .expect("the put matches the archive whatever its case");
        assert_eq!(id, "t.car");
        assert!(path.is_file());
        std::fs::remove_dir_all(store.addons_dir().join("t.car")).unwrap();
        assert!(
            puts.by(STOCK).is_some(),
            "the second lookup answers from the first read"
        );
    }

    #[test]
    fn the_build_english_table_is_laid_over_the_game_s_key_by_key() {
        let root = dir("english");
        let built = root.join("language_eng.lng");
        let table = Table {
            entries: vec![
                Entry {
                    key: TEAM_KEY.into(),
                    value: "Ferrari SpA".into(),
                },
                Entry {
                    key: "lng_team_added".into(),
                    value: "Added Team".into(),
                },
            ],
        };
        std::fs::write(&built, table.to_bytes()).unwrap();
        let mut build = Build::default();
        build
            .files
            .insert("game_package/languages/language_eng.lng".into(), built);
        let merged = build_english(english(), &build);
        assert_eq!(merged.get(TEAM_KEY).map(String::as_str), Some("Ferrari SpA"));
        assert_eq!(
            merged.get("lng_team_added").map(String::as_str),
            Some("Added Team")
        );
        assert_eq!(merged.len(), 2);
    }

    #[test]
    fn a_car_whose_archive_has_no_model_takes_the_teams_common_model_above_it() {
        let own = "2025_asset_groups/f1_2025_vehicle_package/teams/myteam_ferrari/wep/myteam_ferrari.erp";
        let common = "2025_asset_groups/f1_2025_vehicle_package/teams/common_fom.erp";
        let has = |rel: &str| rel == common;
        assert_eq!(
            model_of_with(own, &has, &|r| r.to_owned()).as_deref(),
            Some(common)
        );
    }

    #[test]
    fn a_car_whose_archive_has_a_model_is_its_own_model() {
        let own = "2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/wep/ferrari.erp";
        let has = |rel: &str| rel == own;
        assert_eq!(model_of_with(own, &has, &|r| r.to_owned()).as_deref(), Some(own));
    }

    #[test]
    fn a_car_with_no_model_in_its_archive_or_the_teams_common_file_has_none() {
        let own = "2025_asset_groups/f1_2025_vehicle_package/teams/myteam_ferrari/wep/myteam_ferrari.erp";
        assert_eq!(model_of_with(own, &|_| false, &|r| r.to_owned()), None);
    }

    #[test]
    fn a_common_model_is_found_whatever_the_case_of_its_teams_folder() {
        let own = "2025_asset_groups/F1_2025_VEHICLE_PACKAGE/Teams/myteam_ferrari/wep/myteam_ferrari.erp";
        let common = "2025_asset_groups/F1_2025_VEHICLE_PACKAGE/Teams/common_fom.erp";
        let has = |rel: &str| rel == "2025_asset_groups/F1_2025_VEHICLE_PACKAGE/teams/common_fom.erp";
        let spell = |rel: &str| rel.replace("Teams", "teams");
        assert_eq!(
            model_of_with(own, &has, &spell).as_deref(),
            Some(spell(common).as_str())
        );
    }

    #[test]
    fn only_a_teams_model_resource_without_an_ampersand_is_a_model() {
        assert!(is_model(
            "eaid://2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/wep/x.idf?render"
        ));
        assert!(!is_model(
            "eaid://2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/x.idf?render&lod=1"
        ));
        assert!(!is_model(
            "eaid://2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/x.idf?model"
        ));
    }

    /// Reads the game folder named by SWOFTY_REAL_GAME. Nothing may be written there: the store is a fresh folder.
    #[test]
    #[ignore]
    fn the_real_game_s_cars_have_models_and_teams() {
        let Ok(folder) = std::env::var("SWOFTY_REAL_GAME") else {
            panic!("set SWOFTY_REAL_GAME to the F1 25 folder");
        };
        let game_dir = PathBuf::from(folder);
        let identity = Identity::detect(&game_dir, None).unwrap();
        let game = crate::install::Game {
            dir: game_dir,
            user_reg: None,
            identity,
        };
        let root = dir("real-game");
        let store = Store::new(root.join("data"));
        let started = std::time::Instant::now();
        let listed = for_profile(&store, &game, "default").unwrap();
        eprintln!(
            "cars {} built {} for_profile {:?}",
            listed.cars.len(),
            listed.built,
            started.elapsed()
        );
        let with_file: Vec<&ProfileCar> = listed.cars.iter().filter(|c| c.file.is_some()).collect();
        eprintln!(
            "cars with a file {}, without {}",
            with_file.len(),
            listed.cars.len() - with_file.len()
        );

        let season = |c: &ProfileCar| c.package.starts_with("f1_2025") || c.package.starts_with("f1_2026");
        let myteam = |c: &ProfileCar| c.label.starts_with("myteam");
        let mut problems = Vec::new();
        for c in &with_file {
            if !(season(c) || myteam(c)) {
                continue;
            }
            let Some(model) = c.model.as_deref() else {
                problems.push(format!("{} has no model", c.label));
                continue;
            };
            if c.model_file.is_none() {
                problems.push(format!("{} has no model_file", c.label));
            }
            if myteam(c)
                && c.package.starts_with("f1_2025")
                && !model.ends_with("/f1_2025_vehicle_package/teams/common_fom.erp")
            {
                problems.push(format!("{} model is {model}, not teams/common_fom.erp", c.label));
            }
            if myteam(c) && c.package.starts_with("f1_2026") && model != c.archive {
                problems.push(format!("{} model is {model}, not its own archive", c.label));
            }
        }
        let myteam_cars = with_file.iter().filter(|c| myteam(c)).count();
        eprintln!(
            "season or My Team cars with a file: {}, My Team among them {myteam_cars}",
            with_file.iter().filter(|c| season(c) || myteam(c)).count()
        );
        assert!(problems.is_empty(), "model problems: {problems:#?}");

        let expected = [
            ("ferrari_2025", "ferrari"),
            ("ferrari_2026", "ferrari_26"),
            ("lotus_2025", "renault"),
            ("force_india_2026", "forceindia_26"),
            ("gm_cadillac_2026", "gm_cadillac_26"),
            ("williams_2025", "williams"),
            ("redbull_2024_story", "redbull_24"),
        ];
        let mut wrong = Vec::new();
        for (label, team) in expected {
            let got = listed
                .cars
                .iter()
                .find(|c| c.label == label)
                .and_then(|c| c.team.clone());
            if got.as_deref() != Some(team) {
                wrong.push(format!("{label} has {got:?}, not {team}"));
            }
        }
        assert!(wrong.is_empty(), "team problems: {wrong:#?}");

        let no_team: Vec<&ProfileCar> = with_file.iter().copied().filter(|c| c.team.is_none()).collect();
        let mut by_package: BTreeMap<&str, Vec<&str>> = BTreeMap::new();
        for c in &no_team {
            by_package
                .entry(c.package.as_str())
                .or_default()
                .push(c.label.as_str());
        }
        eprintln!("cars with a file and no team: {}", no_team.len());
        for (package, labels) in &by_package {
            eprintln!("  {package} ({}): {labels:?}", labels.len());
        }
        let no_name: Vec<&str> = with_file
            .iter()
            .filter(|c| c.name.is_none())
            .map(|c| c.label.as_str())
            .collect();
        eprintln!("cars with a file and no name: {}: {no_name:?}", no_name.len());
        let teams_named = with_file.iter().filter(|c| c.team.is_some()).count();
        eprintln!("cars with a file and a team: {teams_named}");
    }
}
