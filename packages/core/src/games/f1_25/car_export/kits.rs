//! The kit folders of the editor, one per team and season: the team's suit, gloves, harness and boots and its pit crew as
//! PNGs, and each driver's helmet, visor and cap. `kit.json` says each picture's file and size, and where every copy of it
//! lives in the game: `places` is a list of [archive, resource name], archives relative to `2025_asset_groups`.

use std::collections::HashMap;
use std::path::{Path, PathBuf};

use regex::Regex;
use serde_json::{Value, json};
use swofty_formats::texture::Image;

use super::archive::Loaded;
use super::index::{Entry, Index, base};
use super::sheets::{picture, write_png};
use super::wheel::resize_bicubic;
use crate::{Error, Result, io_err};

/// The folder of the team archives in the game, relative to `2025_asset_groups`.
pub const TEAM_ROOT: &str = "character_package/team_livery";
/// The folder of the driver archives in the game, relative to `2025_asset_groups`.
pub const DRIVERS: &str = "character_package/drivers";
/// The largest side a kit picture is kept at.
const MAX_SIDE: u32 = 2048;

/// The team pictures of a kit: the key the editor reads, and the picture's name in the team's archive after its folder.
const TEAM_PICTURES: [(&str, &str); 6] = [
    ("suit_d", "livery_v2_d"),
    ("suit_s", "livery_v2_s"),
    ("suit_logo_d", "logo_01_d"),
    ("gloves_d", "glove_d"),
    ("harness_d", "harness_v2_d"),
    ("boots_d", "boots_d"),
];

/// The pit crew pictures of a kit, and the suffix of each in the pit stop archive after the team's folder.
const CREW_PICTURES: [(&str, &str); 6] = [
    ("crew_d", "_pitcrew_d"),
    ("crew_n", "_pitcrew_n"),
    ("crew_s", "_pitcrew_s"),
    ("crew_helmet_d", "_pitcrew_helmet_d"),
    ("crew_helmet_n", "_pitcrew_helmet_n"),
    ("crew_helmet_s", "_pitcrew_helmet_s"),
];

/// One team of the game's kits: its folder under team_livery (`2026-ferrari`), its key (`ferrari`) and its season.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Team {
    pub dir: String,
    pub key: String,
    pub season: u32,
}

impl Team {
    /// The folder the kit is written to: the key and the last two digits of the season, as `ferrari26`.
    pub fn folder(&self) -> String {
        format!("{}{:02}", self.key, self.season % 100)
    }
}

/// The teams the game has a kit archive for, sorted by folder name, as the kit folders of the game are read.
pub fn teams(game: &Path) -> Result<Vec<Team>> {
    let root = game.join("2025_asset_groups").join(TEAM_ROOT);
    let mut names: Vec<String> = match std::fs::read_dir(&root) {
        Ok(read) => read
            .filter_map(|e| e.ok())
            .map(|e| e.file_name().to_string_lossy().into_owned())
            .collect(),
        Err(e) => return Err(io_err(&root)(e)),
    };
    names.sort();
    let mut out = Vec::new();
    for dir in names {
        let Some(team) = parse_team(&dir) else {
            continue;
        };
        if root.join(&dir).join(format!("{dir}.erp")).is_file() {
            out.push(team);
        }
    }
    Ok(out)
}

/// A folder name of the form `2025-ferrari`: a season of 2025 or 2026, a dash, and a key of lowercase letters, digits and
/// underscores that does not begin with `f2` (the feeder series).
/// The team of a folder name such as `2026-ferrari`, or nothing when it is not a kit the editor shows.
pub fn parse_team(dir: &str) -> Option<Team> {
    let (year, key) = dir.split_once('-')?;
    let season: u32 = match year {
        "2025" => 2025,
        "2026" => 2026,
        _ => return None,
    };
    let fine = !key.is_empty()
        && key
            .bytes()
            .all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b == b'_')
        && !key.starts_with("f2");
    fine.then(|| Team {
        dir: dir.to_owned(),
        key: key.to_owned(),
        season,
    })
}

/// Where the copies of a picture are, as the game has them: every archive in the character folder that holds a picture
/// of the same name as `resource` (or, for a suit or gloves, a picture of one of the drivers of that team and season),
/// in the order the names were first seen.
pub fn copies(index: &Index, resource: &str, own: Option<&Regex>) -> Vec<[String; 2]> {
    let mut order: Vec<&str> = Vec::new();
    let mut archives: HashMap<&str, Vec<&str>> = HashMap::new();
    for e in index
        .entries()
        .iter()
        .filter(|e| e.archive.starts_with("character_package") && e.name.ends_with("_d.tif.image"))
    {
        archives
            .entry(e.name.as_str())
            .or_insert_with(|| {
                order.push(e.name.as_str());
                Vec::new()
            })
            .push(e.archive.as_str());
    }
    let mut out = Vec::new();
    for name in order {
        if name == resource || own.is_some_and(|r| r.is_match(name)) {
            for archive in &archives[name] {
                out.push([(*archive).to_owned(), name.to_owned()]);
            }
        }
    }
    out
}

fn places_json(places: &[[String; 2]]) -> Value {
    Value::Array(places.iter().map(|[a, n]| json!([a, n])).collect())
}

/// Opens an archive of the game by its path relative to `2025_asset_groups`.
pub fn open(game: &Path, rel: &str, want: impl Fn(&str, &str) -> bool) -> Result<Loaded> {
    Loaded::open(&game.join("2025_asset_groups").join(rel), want)
}

/// The picture of the surface whose name is `stem` and its `.tif.image` suffix, with its resource name, at the size a kit
/// keeps it. `None` when the archive has no such picture or the editor does not show its format.
pub fn decode(game: &Path, archive: &Loaded, stem: &str) -> Result<Option<(String, Image)>> {
    let want = format!("{stem}.tif.image");
    let Some(surface) = archive
        .resources
        .iter()
        .find(|r| r.name.rsplit('/').next() == Some(want.as_str()))
    else {
        return Ok(None);
    };
    let Some(image) = picture(surface, game)? else {
        return Ok(None);
    };
    Ok(Some((surface.name.clone(), fit(image))))
}

/// The picture of [`decode`] written to `dir/file`, as the `{resource, file, full_px}` of kit.json.
fn save(game: &Path, archive: &Loaded, stem: &str, dir: &Path, file: &str) -> Result<Option<Value>> {
    let Some((resource, image)) = decode(game, archive, stem)? else {
        return Ok(None);
    };
    let path: PathBuf = dir.join(file);
    write_png(&path, &image)?;
    Ok(Some(json!({
        "resource": resource,
        "file": file,
        "full_px": [image.width, image.height],
    })))
}

/// A picture no larger than [`MAX_SIDE`] on either side, each side clamped on its own as the kits were made.
fn fit(image: Image) -> Image {
    if image.width <= MAX_SIDE && image.height <= MAX_SIDE {
        return image;
    }
    let (w, h) = (image.width.min(MAX_SIDE), image.height.min(MAX_SIDE));
    let channel = |c: usize| -> Vec<u8> {
        let plane: Vec<u8> = image.rgba.iter().skip(c).step_by(4).copied().collect();
        resize_bicubic(
            &plane,
            image.width as usize,
            image.height as usize,
            w as usize,
            h as usize,
        )
    };
    let (r, g, b, a) = (channel(0), channel(1), channel(2), channel(3));
    let rgba = (0..(w * h) as usize)
        .flat_map(|i| [r[i], g[i], b[i], a[i]])
        .collect();
    Image {
        width: w,
        height: h,
        rgba,
    }
}

/// Writes the kit folder of `team` into `dir`: its pictures, and kit.json.
pub fn write(game: &Path, index: &Index, team: &Team, dir: &Path) -> Result<()> {
    let archive_rel = format!("{TEAM_ROOT}/{0}/{0}.erp", team.dir);
    let archive = open(game, &archive_rel, |n, _| n.ends_with(".tif.image"))?;
    let mut pictures = serde_json::Map::new();
    for (key, suffix) in TEAM_PICTURES {
        let stem = format!("{}_{suffix}", team.dir);
        if let Some(mut pic) = save(game, &archive, &stem, dir, &format!("{key}.png"))? {
            let resource = pic["resource"].as_str().unwrap_or_default().to_owned();
            let own = own_pattern(team, key);
            if resource.ends_with("_d.tif.image") {
                pic["places"] = places_json(&copies(index, &resource, own.as_ref()));
            }
            pictures.insert(key.to_owned(), pic);
        }
    }
    let mut drivers = Vec::new();
    for (sex, folder, driver) in drivers_of(game, team)? {
        drivers.push(driver_kit(game, index, sex, &folder, &driver, dir)?);
    }
    let crew = crew_pictures(game, index, team, dir, &mut pictures)?;
    let kit = json!({
        "team": team.key,
        "season": team.season,
        "archive": archive_rel,
        "pictures": pictures,
        "drivers": drivers,
        "crew": { "pictures": crew },
    });
    let file = dir.join("kit.json");
    let text = serde_json::to_vec(&kit).map_err(|e| Error::Other(format!("kit.json: {e}")))?;
    std::fs::write(&file, text).map_err(io_err(&file))
}

/// The folder of a suit or gloves picture that a driver of the team may wear in its place.
fn own_pattern(team: &Team, key: &str) -> Option<Regex> {
    let own = match key {
        "suit_d" => "livery_v2",
        "gloves_d" => "glove",
        _ => return None,
    };
    let pattern = format!(
        r"/drivers/[^/]+/{}-{}_[^/]+/textures/[^/]+_{own}_d\.tif\.image$",
        team.season,
        regex::escape(&team.key)
    );
    Regex::new(&pattern).ok()
}

/// The drivers of a team's season, male then female, each as (sex, folder name, driver key).
fn drivers_of(game: &Path, team: &Team) -> Result<Vec<(&'static str, String, String)>> {
    let prefix = format!("{}-{}_", team.season, team.key);
    let mut out = Vec::new();
    for sex in ["male", "female"] {
        let dir = game.join("2025_asset_groups").join(DRIVERS).join(sex);
        let Ok(read) = std::fs::read_dir(&dir) else {
            continue;
        };
        let mut names: Vec<String> = read
            .filter_map(|e| e.ok())
            .map(|e| e.file_name().to_string_lossy().into_owned())
            .filter(|n| n.starts_with(&prefix))
            .collect();
        names.sort();
        for folder in names {
            let driver = folder[prefix.len()..].to_owned();
            out.push((sex, folder, driver));
        }
    }
    Ok(out)
}

/// One driver's entry in kit.json: the helmet pictures from the driver's helmet archive, with the cap and the visor's
/// copies in the driver's own folder.
fn driver_kit(
    game: &Path,
    index: &Index,
    sex: &str,
    folder: &str,
    driver: &str,
    dir: &Path,
) -> Result<Value> {
    let archive_rel = format!("{DRIVERS}/{sex}/{folder}/{driver}_helmet.erp");
    let mut entry = json!({
        "driver": driver,
        "sex": sex,
        "archive": archive_rel,
        "helmet": {},
    });
    let folder_rel = format!("{DRIVERS}/{sex}/{folder}/");
    if !game.join("2025_asset_groups").join(&archive_rel).is_file() {
        return Ok(entry);
    }
    let helmet = open(game, &archive_rel, |n, _| n.ends_with(".tif.image"))?;
    let mut helmets = serde_json::Map::new();
    for (key, stem, file) in [
        (
            "d",
            format!("{driver}_helmet_d"),
            format!("helmet_{driver}_d.png"),
        ),
        (
            "wing_d",
            format!("{driver}_helmet_wing_d"),
            format!("helmet_{driver}_wing_d.png"),
        ),
        (
            "visor_d",
            format!("{driver}_visor_d"),
            format!("helmet_{driver}_visor_d.png"),
        ),
    ] {
        let Some(mut pic) = save(game, &helmet, &stem, dir, &file)? else {
            continue;
        };
        let resource = pic["resource"].as_str().unwrap_or_default().to_owned();
        match key {
            "d" => pic["places"] = places_json(&copies(index, &resource, None)),
            "visor_d" => pic["places"] = places_json(&in_folder(index, &stem, &folder_rel)),
            _ => {}
        }
        helmets.insert(key.to_owned(), pic);
    }
    if let Some(visor) = helmets
        .get("visor_d")
        .and_then(|v| v["resource"].as_str())
        .map(str::to_owned)
    {
        let cap = base(&visor).replace("_visor_d", "_cap_d");
        let hits = in_folder(index, &cap, &folder_rel);
        if let Some([archive, name]) = hits.first() {
            let own = open(game, archive, |n, _| n == name)?;
            if let Some(mut pic) = save(game, &own, &cap, dir, &format!("helmet_{driver}_cap_d.png"))? {
                pic["places"] = places_json(&hits);
                helmets.insert("cap_d".to_owned(), pic);
            }
        }
    }
    entry["helmet"] = Value::Object(helmets);
    Ok(entry)
}

/// The copies of the picture `stem` whose archive lies in `folder` (a driver's own folder).
fn in_folder(index: &Index, stem: &str, folder: &str) -> Vec<[String; 2]> {
    index
        .named(stem)
        .filter(|e| e.archive.starts_with(folder))
        .map(|e| [e.archive.clone(), e.name.clone()])
        .collect()
}

/// The pit crew pictures of the team, found in the pit stop archives, added to `pictures`. Returns their keys, sorted.
fn crew_pictures(
    game: &Path,
    index: &Index,
    team: &Team,
    dir: &Path,
    pictures: &mut serde_json::Map<String, Value>,
) -> Result<Vec<String>> {
    let mut got = Vec::new();
    for (key, suffix) in CREW_PICTURES {
        let stem = format!("{}{suffix}", team.dir);
        let hits: Vec<Entry> = index
            .named(&stem)
            .filter(|e| e.archive.starts_with("animation_package/scenes/pitstops/"))
            .cloned()
            .collect();
        let Some(first) = hits.first() else {
            continue;
        };
        let archive = open(game, &first.archive, |n, _| n == first.name)?;
        let Some(mut pic) = save(game, &archive, &stem, dir, &format!("{key}.png"))? else {
            continue;
        };
        pic["places"] = Value::Array(hits.iter().map(|e| json!([e.archive, e.name])).collect());
        pictures.insert(key.to_owned(), pic);
        got.push(key.to_owned());
    }
    got.sort();
    Ok(got)
}
