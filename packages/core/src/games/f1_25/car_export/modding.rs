//! Imports a mod into the editor's folders: one ERP, or a zip (a `.swoftyaddon` is one) holding ERPs. Each car or paint
//! set of the mod becomes a folder `<prefix>-<n>` of the output, as a stock car does, and the result is listed as JSON.
//!
//! A mod is untrusted. Its archives are only read from the import's own scratch folder, and its names are never used as
//! a path: an entry whose name would leave a folder fails the whole mod. Sizes are capped, and a car that does not read
//! is reported under `unread` and left out, so nothing a mod holds can stop the rest.

use std::collections::BTreeMap;
use std::fs::File;
use std::io::{Read, Write};
use std::path::{Path, PathBuf};

use regex::Regex;
use serde_json::{Map, Value, json};
use swofty_formats::car_model::CarModel;
use swofty_formats::erp::ErpFile;
use swofty_formats::texture::{Image, side_file};
use zip::ZipArchive;

use super::archive::Loaded;
use super::model;
use super::run::write_car;
use super::sheets::{self, write_png};
use super::wing;
use crate::{Error, Result, io_err};

/// The most cars one mod may bring, and the most bytes of its cars.
pub const MAX_ERPS: usize = 60;
pub const MAX_BYTES: u64 = 3 << 30;
/// The largest registry file, and the largest detail level, a mod may hold.
const MAX_JSON: u64 = 64 << 20;
const MAX_MIP: u64 = 1 << 28;
/// The longest name given to a car, and to a mod.
const MAX_NAME: usize = 60;
const MAX_TITLE: usize = 80;
const MAX_PREFIX: usize = 32;

/// What the registry of a zip says about one of its archives.
#[derive(Debug, Clone, PartialEq)]
struct Known {
    name: String,
    archive: String,
    season: Value,
}

/// The loose detail levels of a zip, by the lowercase file name they are looked up by, as the index of the entry.
type Mips = BTreeMap<String, usize>;

/// Imports `file` as the mod `prefix`, writing its folders into `out`, and returns the JSON the launcher reads: `cars`,
/// `unread`, and the mod's `name` when it has one. `shown` names a single ERP, which has no name of its own.
pub fn import(file: &Path, out: &Path, prefix: &str, shown: &str) -> Result<Value> {
    if !valid_prefix(prefix) {
        return Err(Error::Other(
            "The id must be 1 to 32 letters, digits, dashes or underscores, starting with a letter or a digit.".into(),
        ));
    }
    let head = read_head(file)?;
    if head.starts_with(b"ERPK") {
        return import_erp(file, out, prefix, shown);
    }
    if head.starts_with(b"PK") {
        return import_zip(file, out, prefix);
    }
    Err(Error::Other(
        "This file is not an F1 25 archive or a zip of them.".into(),
    ))
}

fn valid_prefix(prefix: &str) -> bool {
    let b = prefix.as_bytes();
    !b.is_empty()
        && b.len() <= MAX_PREFIX
        && b[0].is_ascii_alphanumeric()
        && b.iter()
            .all(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || *c == b'-' || *c == b'_')
}

fn read_head(file: &Path) -> Result<Vec<u8>> {
    let mut head = vec![0u8; 4];
    let mut f = File::open(file).map_err(io_err(file))?;
    let n = f.read(&mut head).map_err(io_err(file))?;
    head.truncate(n);
    Ok(head)
}

fn truncated() -> Error {
    Error::Other("This archive is cut short or damaged.".into())
}

/// A single ERP: its car or paint set, shown under the name it was given.
fn import_erp(file: &Path, out: &Path, prefix: &str, shown: &str) -> Result<Value> {
    if ErpFile::open(file).is_err() {
        return Err(truncated());
    }
    let work = scratch(out, prefix)?;
    let folder = out.join(format!("{prefix}-0"));
    let mut cars = Vec::new();
    let mut unread = Vec::new();
    let made = make(file, &folder, &work, &mut |_, _| false);
    settle(
        made,
        &folder,
        &mut cars,
        &mut unread,
        &label_of(file),
        shown,
        None,
    );
    let _ = std::fs::remove_dir_all(&work);
    Ok(json!({ "cars": cars, "unread": unread }))
}

/// A zip: the ERPs its registry names, or every ERP it holds when it has no registry.
fn import_zip(file: &Path, out: &Path, prefix: &str) -> Result<Value> {
    let handle = File::open(file).map_err(io_err(file))?;
    let mut zip = ZipArchive::new(handle).map_err(|_| truncated())?;
    let mut erps: Vec<(usize, String, u64)> = Vec::new();
    for i in 0..zip.len() {
        let entry = zip.by_index(i).map_err(|_| truncated())?;
        let name = entry_name(&entry)?;
        if !safe_name(&name) {
            return Err(Error::Other(
                "This mod holds a path that leaves its folder.".into(),
            ));
        }
        if !entry.is_dir() && name.to_ascii_lowercase().ends_with(".erp") {
            erps.push((i, name, entry.size()));
        }
    }
    let registry = registry(&mut zip);
    erps.retain(|(_, name, _)| registry.is_empty() || registry.contains_key(name));
    let total = erps.iter().fold(0u64, |sum, e| sum.saturating_add(e.2));
    if erps.len() > MAX_ERPS || total > MAX_BYTES {
        return Err(Error::Other(
            "This mod holds too many cars to import at once.".into(),
        ));
    }
    let title = read_json(&mut zip, "swofty.json")
        .and_then(|j| j.get("name").and_then(Value::as_str).map(str::to_owned));
    let mips = mips_of(&zip);
    // One file of the mod can be a level of many pictures, so what is written is counted, not what the mod holds.
    let mut left = MAX_BYTES;
    let work = scratch(out, prefix)?;
    let mut cars = Vec::new();
    let mut unread = Vec::new();
    for (n, (index, label, _)) in erps.iter().enumerate() {
        let path = work.join(format!("{n}.erp"));
        if let Err(e) = extract(&mut zip, *index, &path) {
            unread.push(format!("{}: {e}", basename(label)));
            continue;
        }
        let folder = out.join(format!("{prefix}-{n}"));
        let known = registry.get(label).cloned();
        let mut take = |name: &str, dest: &Path| -> bool {
            let Some(&index) = mips.get(name) else {
                return false;
            };
            extract_mip(&mut zip, index, dest, &mut left)
        };
        let made = make(&path, &folder, &work, &mut take);
        settle(made, &folder, &mut cars, &mut unread, label, "", known);
        let _ = std::fs::remove_file(&path);
    }
    let _ = std::fs::remove_dir_all(&work);
    if !registry.is_empty() {
        cars.sort_by_key(name_of);
    }
    let mut result = Map::new();
    result.insert("cars".into(), Value::Array(cars));
    result.insert("unread".into(), json!(unread));
    if let Some(t) = title {
        result.insert("name".into(), Value::String(t.chars().take(MAX_TITLE).collect()));
    }
    Ok(Value::Object(result))
}

/// The name of a zip entry, which must be UTF-8: any other name leaves the mod refused.
fn entry_name(entry: &zip::read::ZipFile<'_, File>) -> Result<String> {
    entry
        .name()
        .map(|n| n.into_owned())
        .map_err(|_| Error::Other("This mod holds a path that leaves its folder.".into()))
}

fn name_of(car: &Value) -> String {
    car.get("name")
        .and_then(Value::as_str)
        .unwrap_or_default()
        .to_owned()
}

/// Files a made car into the list of cars, or its archive into `unread`, and removes the folder of any that left nothing.
fn settle(
    made: std::thread::Result<Result<Option<Value>>>,
    folder: &Path,
    cars: &mut Vec<Value>,
    unread: &mut Vec<String>,
    label: &str,
    shown: &str,
    known: Option<Known>,
) {
    match made {
        Ok(Ok(Some(mut car))) => {
            match known {
                Some(k) => apply(&mut car, &k),
                None if !shown.is_empty() => {
                    car["name"] = Value::String(shown.chars().take(MAX_NAME).collect())
                }
                None => {}
            }
            cars.push(car);
        }
        Ok(Ok(None)) => {
            let _ = std::fs::remove_dir_all(folder);
        }
        _ => {
            let _ = std::fs::remove_dir_all(folder);
            unread.push(format!("{}: unreadable", basename(label)));
        }
    }
}

/// Copies the registry's name, archive and season into a car's entry: the name and archive when they are not empty, the
/// season when it is a value.
fn apply(car: &mut Value, k: &Known) {
    if !k.name.is_empty() {
        car["name"] = Value::String(k.name.clone());
    }
    if !k.archive.is_empty() {
        car["archive"] = Value::String(k.archive.clone());
    }
    if truthy(&k.season) {
        car["season"] = k.season.clone();
    }
}

fn truthy(v: &Value) -> bool {
    match v {
        Value::Null => false,
        Value::Bool(b) => *b,
        Value::Number(n) => n.as_f64().is_some_and(|x| x != 0.0),
        Value::String(s) => !s.is_empty(),
        Value::Array(a) => !a.is_empty(),
        Value::Object(o) => !o.is_empty(),
    }
}

fn label_of(file: &Path) -> String {
    file.file_name()
        .map(|n| n.to_string_lossy().into_owned())
        .unwrap_or_default()
}

fn basename(label: &str) -> String {
    label
        .replace('\\', "/")
        .rsplit('/')
        .next()
        .unwrap_or(label)
        .to_owned()
}

/// A name a mod gives is safe when it has no empty, `.` or `..` part, no drive, and no leading slash.
fn safe_name(name: &str) -> bool {
    !name.contains('\0')
        && !name.starts_with(['/', '\\'])
        && name
            .split(['/', '\\'])
            .all(|part| !part.contains(':') && part != ".." && part != ".")
}

/// The folder this import extracts its archives into, inside the output folder. It is removed when the import ends.
fn scratch(out: &Path, prefix: &str) -> Result<PathBuf> {
    let work = out.join(format!(".{prefix}-import"));
    let _ = std::fs::remove_dir_all(&work);
    std::fs::create_dir_all(&work).map_err(io_err(&work))?;
    Ok(work)
}

/// Copies one entry of the zip to `path`, and no more than its declared size.
fn extract(zip: &mut ZipArchive<File>, index: usize, path: &Path) -> Result<()> {
    let entry = zip.by_index(index).map_err(|_| truncated())?;
    let limit = entry.size();
    let mut file = File::create(path).map_err(io_err(path))?;
    let written = std::io::copy(&mut entry.take(limit), &mut file).map_err(io_err(path))?;
    file.flush().map_err(io_err(path))?;
    if written != limit {
        return Err(truncated());
    }
    Ok(())
}

/// Copies a loose detail level of the zip to `dest`, when it is small enough to be one and fits in the `left` bytes the
/// import may still write for them.
fn extract_mip(zip: &mut ZipArchive<File>, index: usize, dest: &Path, left: &mut u64) -> bool {
    let Ok(entry) = zip.by_index(index) else {
        return false;
    };
    let size = entry.size();
    if size > MAX_MIP || size > *left {
        return false;
    }
    drop(entry);
    *left -= size;
    if let Some(parent) = dest.parent() {
        if std::fs::create_dir_all(parent).is_err() {
            return false;
        }
    }
    extract(zip, index, dest).is_ok()
}

fn mips_of(zip: &ZipArchive<File>) -> Mips {
    let mut mips = Mips::new();
    for i in 0..zip.len() {
        let Some(Ok(name)) = zip.name_for_index(i) else {
            continue;
        };
        if name.to_ascii_lowercase().ends_with(".mipmaps") && !name.ends_with('/') {
            let base = basename(&name).to_ascii_lowercase();
            mips.entry(base).or_insert(i);
        }
    }
    mips
}

/// A loose detail level's path from the archive, when it can be written under the levels folder: a relative path of
/// plain names, as the game writes it.
fn level_path(side: &str) -> Option<PathBuf> {
    let side = side.replace('\\', "/");
    if side.starts_with('/') || side.contains(':') || side.split('/').any(|p| p == ".." || p.is_empty()) {
        return None;
    }
    Some(side.split('/').collect())
}

/// Makes the car or paint set of one ERP into `folder`. `mip` copies a loose detail level of a mod, by its base name, to
/// the path it is given, and says whether it did. `None` when the archive holds no team and nothing to paint.
fn make(
    erp: &Path,
    folder: &Path,
    work: &Path,
    mip: &mut dyn FnMut(&str, &Path) -> bool,
) -> std::thread::Result<Result<Option<Value>>> {
    std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| build(erp, folder, work, mip)))
}

fn build(
    erp: &Path,
    folder: &Path,
    work: &Path,
    mip: &mut dyn FnMut(&str, &Path) -> bool,
) -> Result<Option<Value>> {
    let archive = Loaded::open(erp, |_, _| true)?;
    let Some((season, team)) = team_of(&archive) else {
        return Ok(None);
    };
    let levels = work.join("levels");
    for r in &archive.resources {
        if !r.name.ends_with(".image") || r.fragments.len() < 3 {
            continue;
        }
        let Some(side) = side_file(r)? else {
            continue;
        };
        let Some(rel) = level_path(&side.path) else {
            continue;
        };
        let dest = levels.join(&rel);
        let base = basename(&side.path).to_ascii_lowercase();
        if !dest.exists() {
            mip(&base, &dest);
        }
    }
    std::fs::create_dir_all(folder).map_err(io_err(folder))?;
    let model = CarModel::read(&archive).ok();
    let mut sheets = sheets::write_sheets(&archive, &levels, folder)?;
    let kind = match model {
        Some(model) => {
            let mut blob = Vec::new();
            let pieces = model::pieces(&model, &mut blob)?;
            for (key, rgba) in [("paint_d", [205u8, 207, 212, 255]), ("decal_da", [0, 0, 0, 0])] {
                if !sheets.iter().any(|k| k == key) {
                    let image = Image {
                        width: 8,
                        height: 8,
                        rgba: rgba.iter().copied().cycle().take(8 * 8 * 4).collect(),
                    };
                    write_png(&folder.join(format!("{key}.png")), &image)?;
                    sheets.push(key.to_owned());
                }
            }
            write_car(folder, &blob, &pieces, &sheets, wing::of(&archive))?;
            "car"
        }
        None => {
            if !sheets.iter().any(|k| k == "paint_d" || k == "decal_da") {
                return Ok(None);
            }
            "paint"
        }
    };
    Ok(Some(json!({
        "id": folder.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default(),
        "season": season,
        "team": team,
        "kind": kind,
        "sheets": sheets,
    })))
}

/// The season and team of an archive, from the vehicle folders its resources name: the most common one wins, and the
/// first one seen wins a tie.
fn team_of(archive: &Loaded) -> Option<(u32, String)> {
    let pattern = Regex::new(r"(?:f1|sw)_(20\d\d|19\d\d)_vehicle_package/teams/([a-z0-9_]+)/").ok()?;
    let mut counts: Vec<((u32, String), usize)> = Vec::new();
    for r in &archive.resources {
        let Some(c) = pattern.captures(&r.name) else {
            continue;
        };
        let team = c[2].to_owned();
        if team.starts_with("fom_car") {
            continue;
        }
        let season: u32 = c[1].parse().ok()?;
        match counts.iter_mut().find(|(k, _)| k.0 == season && k.1 == team) {
            Some((_, n)) => *n += 1,
            None => counts.push(((season, team), 1)),
        }
    }
    let mut best: Option<&((u32, String), usize)> = None;
    for entry in &counts {
        if best.is_none_or(|b| entry.1 > b.1) {
            best = Some(entry);
        }
    }
    best.map(|(k, _)| k.clone())
}

/// A JSON file of the zip, when it is there, is small enough, and parses.
fn read_json(zip: &mut ZipArchive<File>, name: &str) -> Option<Value> {
    let entry = zip.by_name(name).ok()?;
    let mut data = Vec::new();
    // The size an entry says it has can be a lie, so the reading itself stops.
    entry.take(MAX_JSON + 1).read_to_end(&mut data).ok()?;
    if data.len() as u64 > MAX_JSON {
        return None;
    }
    serde_json::from_slice(&data).ok()
}

/// The registry of a zip: for each ERP it names, its name, the archive it is installed as, and the season of its pack.
/// A registry that does not have the shape the launcher writes gives no names at all.
fn registry(zip: &mut ZipArchive<File>) -> BTreeMap<String, Known> {
    registry_of(zip).unwrap_or_default()
}

fn registry_of(zip: &mut ZipArchive<File>) -> Option<BTreeMap<String, Known>> {
    let is_registry = Regex::new(r"^registry/[^/]+\.json$").ok()?;
    let names: Vec<String> = zip
        .file_names()
        .filter_map(|n| n.ok().map(|c| c.into_owned()))
        .collect();
    let mut reg: BTreeMap<String, Map<String, Value>> = BTreeMap::new();
    for n in names.iter().filter(|n| is_registry.is_match(n)) {
        match read_json(zip, n) {
            Some(Value::Object(obj)) => {
                for (k, v) in obj {
                    if let Value::Object(inner) = v {
                        reg.entry(k).or_default().extend(inner);
                    }
                }
            }
            Some(_) => return None,
            None => {}
        }
    }
    let (texts, target) = operations(zip)?;
    let text = |key: &Value| -> Option<String> {
        match texts.get(key.as_str()?) {
            Some(Value::String(s)) => Some(s.clone()),
            Some(Value::Object(o)) => o
                .get("eng")
                .filter(|v| truthy(v))
                .or(o.get("en"))
                .and_then(Value::as_str)
                .map(str::to_owned),
            _ => None,
        }
    };
    let get = |kind: &str, key: &Value| -> Option<Map<String, Value>> {
        match reg.get(kind).and_then(|m| m.get(&short(key))) {
            None | Some(Value::Null) => Some(Map::new()),
            Some(Value::Object(o)) => Some(o.clone()),
            Some(_) => None,
        }
    };
    let mut cars: BTreeMap<String, Known> = BTreeMap::new();
    for pack in reg.get("content.package").into_iter().flat_map(|m| m.values()) {
        let pack = pack.as_object()?;
        let teams = match pack.get("teams") {
            None | Some(Value::Null) => Vec::new(),
            Some(Value::Array(a)) => a.clone(),
            Some(_) => return None,
        };
        for t in &teams {
            let t = t.as_object()?;
            let v = get("vehicle", t.get("vehicle").unwrap_or(&Value::Null))?;
            let h = get("vehicle.handling", v.get("handling").unwrap_or(&Value::Null))?;
            let erp = match h.get("vtf") {
                Some(Value::Object(o)) => o.get("erp").cloned().unwrap_or(Value::Null),
                Some(v) => v.clone(),
                None => Value::Null,
            };
            let identity = get("team.identity", t.get("team").unwrap_or(&Value::Null))?;
            let names = match identity.get("names") {
                Some(Value::Object(o)) => o.clone(),
                _ => Map::new(),
            };
            let title = names.get("title").cloned().unwrap_or(Value::Null);
            let literal = match &title {
                Value::Object(o) => o
                    .get("literal")
                    .filter(|v| truthy(v))
                    .and_then(Value::as_str)
                    .map(str::to_owned),
                other => text(other),
            };
            let shown = literal
                .filter(|s| !s.is_empty())
                .unwrap_or_else(|| py_title(&py_str(t.get("key").unwrap_or(&Value::Null)).replace('_', " ")));
            let Some(erp) = erp.as_str().filter(|e| e.ends_with(".erp")) else {
                continue;
            };
            let Some(archive) = target.get(erp) else {
                continue;
            };
            cars.entry(erp.to_owned()).or_insert(Known {
                name: shown.chars().take(MAX_NAME).collect(),
                archive: archive.clone(),
                season: pack.get("season").cloned().unwrap_or(Value::Null),
            });
        }
    }
    Some(cars)
}

/// The texts and the installed names that swofty.json's operations give: `lang.set` keys and `file.put` targets.
fn operations(zip: &mut ZipArchive<File>) -> Option<(BTreeMap<String, Value>, BTreeMap<String, String>)> {
    let mut texts: BTreeMap<String, Value> = BTreeMap::new();
    let mut target: BTreeMap<String, String> = BTreeMap::new();
    let Some(swofty) = read_json(zip, "swofty.json") else {
        return Some((texts, target));
    };
    let assets = match swofty.get("operations") {
        None | Some(Value::Null) => Vec::new(),
        Some(Value::Object(ops)) => match ops.get("assets") {
            Some(Value::Array(a)) => a.clone(),
            None | Some(Value::Null) => Vec::new(),
            Some(_) => return None,
        },
        Some(_) => return None,
    };
    for name in assets.iter().filter_map(Value::as_str) {
        let Some(doc) = read_json(zip, name) else {
            continue;
        };
        let ops = match &doc {
            Value::Object(o) => {
                match o
                    .get("ops")
                    .filter(|v| truthy(v))
                    .or(o.get("operations").filter(|v| truthy(v)))
                {
                    Some(Value::Array(a)) => a.clone(),
                    None => Vec::new(),
                    Some(_) => return None,
                }
            }
            Value::Array(a) => a.clone(),
            _ => Vec::new(),
        };
        for o in &ops {
            let o = o.as_object()?;
            match o.get("op").and_then(Value::as_str) {
                Some("file.put") => {
                    if let (Some(s), Some(t)) = (
                        o.get("source").and_then(Value::as_str),
                        o.get("target").and_then(Value::as_str),
                    ) {
                        target.insert(s.to_owned(), t.to_owned());
                    }
                }
                Some("lang.set") => {
                    if let Some(k) = o.get("key").and_then(Value::as_str) {
                        let value = o
                            .get("value")
                            .filter(|v| truthy(v))
                            .or(o.get("text"))
                            .cloned()
                            .unwrap_or(Value::Null);
                        texts.insert(k.to_owned(), value);
                    }
                }
                _ => {}
            }
        }
    }
    Some((texts, target))
}

/// The last part of a value as a string, as the launcher's registry names its references: `a/b/c` gives `c`.
fn short(v: &Value) -> String {
    py_str(v).rsplit('/').next().unwrap_or_default().to_owned()
}

/// A value as Python writes it in a string: text as it is, null as `None`.
fn py_str(v: &Value) -> String {
    match v {
        Value::String(s) => s.clone(),
        Value::Null => "None".into(),
        Value::Bool(b) => (if *b { "True" } else { "False" }).into(),
        other => other.to_string(),
    }
}

/// Python's `str.title()`: each run of letters starts with a capital and goes on in small letters.
fn py_title(s: &str) -> String {
    let mut out = String::new();
    let mut in_word = false;
    for c in s.chars() {
        if c.is_alphabetic() {
            if in_word {
                out.extend(c.to_lowercase());
            } else {
                out.extend(c.to_uppercase());
            }
            in_word = true;
        } else {
            out.push(c);
            in_word = false;
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_level_is_copied_only_while_the_import_has_room_for_it() {
        let dir = std::env::temp_dir().join(format!("car-export-levels-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let path = dir.join("mod.zip");
        let mut zip = zip::ZipWriter::new(File::create(&path).unwrap());
        zip.start_file("a.mipmaps", zip::write::SimpleFileOptions::default())
            .unwrap();
        zip.write_all(&[7; 100]).unwrap();
        zip.finish().unwrap();
        let mut zip = ZipArchive::new(File::open(&path).unwrap()).unwrap();
        let mut left = 250;
        let copied = [0, 1, 2].map(|i| extract_mip(&mut zip, 0, &dir.join(i.to_string()), &mut left));
        assert_eq!(copied, [true, true, false]);
        assert_eq!(left, 50);
        assert!(!dir.join("2").exists());
        std::fs::remove_dir_all(&dir).unwrap();
    }
}
