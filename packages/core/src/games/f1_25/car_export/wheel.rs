//! The steering wheel of a car for the editor: each material the wheel's pieces wear, with its pictures as PNG, the uv
//! set each picture is drawn on and the extents of its pieces. Written as wheel/wheel.json beside the car.

use std::collections::BTreeMap;
use std::path::Path;
use std::sync::OnceLock;

use regex::Regex;
use serde::Serialize;
use swofty_formats::emb;
use swofty_formats::erp::Resource;
use swofty_formats::material::{Material, constants};
use swofty_formats::texture::Image;

use super::archive::Loaded;
use super::model::Piece;
use super::sheets::{picture, write_png};
use crate::{Error, Result, io_err};

/// The pieces of the steering wheel: the wheel itself, its paddles and its two dials.
pub const BONES: [&str; 5] = [
    "steering_wheel",
    "left_paddle",
    "right_paddle",
    "mix_dial",
    "tyre_dial",
];

/// The texture slots each role is read from, the first one the material has.
const ROLES: [(&str, &[&str]); 5] = [
    ("diffuse", &["me_diffuseMap", "me_albedoMap"]),
    ("label", &["me_logoMap"]),
    ("emissive", &["me_diffuseOnMap"]),
    ("surface", &["me_surfaceMap", "me_paintSurfaceMap"]),
    ("normal", &["me_normalMap"]),
];

/// The shaders that sample the second uv set, and the label layer, which always does.
const SECOND_UV: [&str; 2] = ["vehicle_floating_decal", "vehicle_steering"];

/// One wheel material as the editor reads it.
#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct Look {
    pub material: Option<String>,
    pub bones: Vec<String>,
    pub pieces: usize,
    pub shader: Option<String>,
    pub diffuse: Option<String>,
    pub label: Option<String>,
    pub emissive: Option<String>,
    pub surface: Option<String>,
    pub normal: Option<String>,
    pub uv: BTreeMap<String, String>,
    pub tint: BTreeMap<String, Vec<f64>>,
    pub uv_rect: BTreeMap<String, [f64; 4]>,
    pub size: [f64; 3],
    #[serde(skip_serializing_if = "Option::is_none")]
    pub diffuse_source: Option<String>,
}

/// The archives a wheel's pictures and materials are looked up in, in order: the car's own, then the season's shared
/// ones. The first archive that holds a name gives it.
pub struct Sources<'a> {
    pub car: &'a Loaded,
    pub shared: &'a [Loaded],
}

impl Sources<'_> {
    fn find(&self, name: &str) -> Option<&Resource> {
        std::iter::once(self.car)
            .chain(self.shared.iter())
            .find_map(|a| a.get(name))
    }
}

/// The colour-like constants the editor tints with.
fn tint_name() -> &'static Regex {
    static RE: OnceLock<Regex> = OnceLock::new();
    RE.get_or_init(|| Regex::new(r"(?i)colou?r|tint").expect("a valid pattern"))
}

/// A value rounded to five places, as the wheel file writes its numbers.
fn round5(x: f64) -> f64 {
    (x * 1e5).round() / 1e5
}

/// The steering wheel's looks and pictures of a car: the `wheel.json` map, and the PNGs it names, written into `dir`.
pub fn write(
    game: &Path,
    dir: &Path,
    sources: &Sources<'_>,
    stem: &str,
    pieces: &[Piece],
    blob: &[u8],
) -> Result<()> {
    let wheel: Vec<&Piece> = pieces
        .iter()
        .filter(|p| BONES.contains(&p.part.as_str()))
        .collect();
    if wheel.is_empty() {
        return Err(Error::Other("the car has no steering wheel pieces".into()));
    }
    std::fs::create_dir_all(dir).map_err(io_err(dir))?;
    let slots = slot_map(sources, stem)?;
    let mut pictures = Pictures {
        game,
        sources,
        written: BTreeMap::new(),
    };
    let mut looks = BTreeMap::new();
    let mut names: Vec<String> = wheel.iter().map(|p| p.material.clone()).collect();
    names.sort();
    names.dedup();
    for name in names {
        let mine: Vec<&Piece> = wheel.iter().copied().filter(|p| p.material == name).collect();
        let look = look(&mut pictures, &slots, &name, &mine, blob)?;
        looks.insert(name, look);
    }
    for (fname, image) in &pictures.written {
        write_png(&dir.join(fname), image)?;
    }
    let file = dir.join("wheel.json");
    let text = serde_json::to_vec(&looks).map_err(|e| Error::Other(format!("wheel.json: {e}")))?;
    std::fs::write(&file, text).map_err(io_err(&file))
}

/// The slots of the car's binding, by name: the last one of a name wins, as a dictionary keeps it.
fn slot_map(sources: &Sources<'_>, stem: &str) -> Result<BTreeMap<String, String>> {
    let base = stem.strip_suffix(".idf").unwrap_or(stem);
    let Some(res) = sources.car.get(&format!("{base}.emb?context=default")) else {
        return Err(Error::Other(format!(
            "{stem}: no binding for the car's materials"
        )));
    };
    let pairs = emb::parse(&res.fragments[0].data()?)?;
    Ok(pairs.into_iter().collect())
}

/// The slot a material name is bound to: its own name, else the slot whose key the material's key matches.
fn slot_for<'a>(slots: &'a BTreeMap<String, String>, name: &str) -> Option<&'a String> {
    slots.get(name).or_else(|| {
        let key = slot_key(name);
        slots.iter().find(|(k, _)| slot_key(k) == key).map(|(_, v)| v)
    })
}

/// A name with its non-alphanumeric runs as single underscores, and none at the ends.
fn slot_key(name: &str) -> String {
    let lower = name.to_lowercase();
    let mut out = String::new();
    let mut gap = false;
    for c in lower.chars() {
        if c.is_ascii_lowercase() || c.is_ascii_digit() {
            if gap && !out.is_empty() {
                out.push('_');
            }
            out.push(c);
            gap = false;
        } else {
            gap = true;
        }
    }
    out
}

/// The uv set a role's picture is drawn on, for a shader.
pub fn uv_set(shader: &str, role: &str) -> &'static str {
    if role == "label" || SECOND_UV.iter().any(|s| shader.starts_with(s)) {
        "uv1"
    } else {
        "uv0"
    }
}

/// The pictures of one wheel, by file name, written once each.
struct Pictures<'a> {
    game: &'a Path,
    sources: &'a Sources<'a>,
    written: BTreeMap<String, Image>,
}

impl Pictures<'_> {
    /// The file name of the picture at `path`, which is decoded on first use; `None` when the game has no such picture.
    fn texture(&mut self, path: &str) -> Result<Option<String>> {
        let base = path.rsplit('/').next().unwrap_or(path);
        let fname = format!("{}.png", base.rsplit_once('.').map_or(base, |(stem, _)| stem));
        if self.written.contains_key(&fname) {
            return Ok(Some(fname));
        }
        let Some(res) = self.sources.find(&format!("{path}.image")) else {
            return Ok(None);
        };
        let Some(image) = picture(res, self.game)? else {
            return Ok(None);
        };
        self.written.insert(fname.clone(), image);
        Ok(Some(fname))
    }
}

fn look(
    pictures: &mut Pictures<'_>,
    slots: &BTreeMap<String, String>,
    name: &str,
    mine: &[&Piece],
    blob: &[u8],
) -> Result<Look> {
    let mut bones: Vec<String> = mine.iter().map(|p| p.part.clone()).collect();
    bones.sort();
    bones.dedup();
    let material = slot_for(slots, name).cloned();
    let mut look = Look {
        material: material.clone(),
        bones,
        pieces: mine.len(),
        shader: None,
        diffuse: None,
        label: None,
        emissive: None,
        surface: None,
        normal: None,
        uv: BTreeMap::new(),
        tint: BTreeMap::new(),
        uv_rect: BTreeMap::new(),
        size: [0.0; 3],
        diffuse_source: None,
    };
    let sources = pictures.sources;
    if let Some(res) = material.as_deref().and_then(|p| sources.find(p)) {
        let bytes = res.fragments[0].data()?;
        let m = Material::parse(&bytes)
            .map_err(|e| Error::Other(format!("{}: {e}", material.as_deref().unwrap_or_default())))?;
        let shader = m.shader.rsplit('/').next().unwrap_or(&m.shader).to_owned();
        for (role, keys) in ROLES {
            let Some(slot) = keys.iter().find(|k| m.texture(k).is_some()) else {
                continue;
            };
            let file = match m.texture(slot) {
                Some(texture) => pictures.texture(texture)?,
                None => None,
            };
            set_role(&mut look, role, file);
            look.uv.insert(role.to_owned(), uv_set(&shader, role).to_owned());
        }
        if shader.starts_with("vehicle_carbon") {
            if let Some(raw) = look.diffuse.clone().filter(|d| pictures.written.contains_key(d)) {
                let source = pictures.written.remove(&raw).expect("checked above");
                look.diffuse_source = Some(raw.replace(".png", ".tif"));
                look.diffuse = Some("carbon.png".to_owned());
                pictures.written.insert("carbon.png".to_owned(), carbon(&source));
            }
        }
        let values = constants(&bytes).map_err(|e| Error::Other(format!("wheel constants: {e}")))?;
        for c in values {
            if tint_name().is_match(&c.name) && (1..=4).contains(&c.width) {
                let values = (0..c.width)
                    .map(|i| {
                        f32::from_le_bytes(bytes[c.at + i * 4..c.at + i * 4 + 4].try_into().expect("4 bytes"))
                            as f64
                    })
                    .collect::<Vec<_>>();
                look.tint.insert(c.name, values.into_iter().map(round5).collect());
            }
        }
        look.shader = Some(shader);
    }
    let (uv0, uv1) = extents(mine, blob)?;
    if let (Some(a), Some(b)) = (uv0, uv1) {
        look.uv_rect.insert("uv0".to_owned(), a);
        look.uv_rect.insert("uv1".to_owned(), b);
    }
    look.size = size(mine, blob);
    Ok(look)
}

fn set_role(look: &mut Look, role: &str, file: Option<String>) {
    match role {
        "diffuse" => look.diffuse = file,
        "label" => look.label = file,
        "emissive" => look.emissive = file,
        "surface" => look.surface = file,
        _ => look.normal = file,
    }
}

/// The smallest and largest of each uv set over the pieces, as [min u, min v, max u, max v].
fn extents(pieces: &[&Piece], blob: &[u8]) -> Result<(Option<[f64; 4]>, Option<[f64; 4]>)> {
    let mut a = [f64::INFINITY, f64::INFINITY, f64::NEG_INFINITY, f64::NEG_INFINITY];
    let mut b = a;
    let mut any = false;
    for p in pieces {
        for v in 0..p.verts {
            let at = p.uv + v * 16;
            let f = |k: usize| {
                f32::from_le_bytes(blob[at + k * 4..at + k * 4 + 4].try_into().expect("4 bytes")) as f64
            };
            any = true;
            let (x, y, z, w) = (f(0), f(1), f(2), f(3));
            for (set, (s, t)) in [(&mut a, (x, y)), (&mut b, (z, w))] {
                set[0] = set[0].min(s);
                set[1] = set[1].min(t);
                set[2] = set[2].max(s);
                set[3] = set[3].max(t);
            }
        }
    }
    if !any {
        return Ok((None, None));
    }
    Ok((Some(a.map(round5)), Some(b.map(round5))))
}

/// The size of the pieces' positions along each axis, rounded to five places.
fn size(pieces: &[&Piece], blob: &[u8]) -> [f64; 3] {
    let mut lo = [f64::INFINITY; 3];
    let mut hi = [f64::NEG_INFINITY; 3];
    for p in pieces {
        for v in 0..p.verts {
            for k in 0..3 {
                let at = p.pos + (v * 3 + k) * 4;
                let x = f32::from_le_bytes(blob[at..at + 4].try_into().expect("4 bytes")) as f64;
                lo[k] = lo[k].min(x);
                hi[k] = hi[k].max(x);
            }
        }
    }
    [0, 1, 2].map(|k| if lo[k] > hi[k] { 0.0 } else { round5(hi[k] - lo[k]) })
}

/// The grey carbon weave the editor draws: a standardised blend of the packed pattern's red and blue, mapped to 46 plus
/// 12 per standard deviation, and enlarged to 256 px with the bicubic filter.
fn carbon(raw: &Image) -> Image {
    let n = (raw.width * raw.height) as usize;
    let pick = |c: usize| -> Vec<f64> { (0..n).map(|i| raw.rgba[i * 4 + c] as f64).collect() };
    let (r, b) = (pick(0), pick(2));
    let standard = |v: &[f64]| {
        let mean = v.iter().sum::<f64>() / n as f64;
        let sd = (v.iter().map(|x| (x - mean).powi(2)).sum::<f64>() / n as f64).sqrt();
        (mean, sd)
    };
    let ((mr, sr), (mb, sb)) = (standard(&r), standard(&b));
    let grey: Vec<u8> = (0..n)
        .map(|i| {
            let z = ((r[i] - mr) / (sr + 1e-6) + (b[i] - mb) / (sb + 1e-6)) / 2.0;
            (46.0 + 12.0 * z).clamp(0.0, 255.0) as u8
        })
        .collect();
    let big = resize_bicubic(&grey, raw.width as usize, raw.height as usize, 256, 256);
    let rgba = big.iter().flat_map(|&g| [g, g, g, 255]).collect();
    Image {
        width: 256,
        height: 256,
        rgba,
    }
}

/// Bicubic resize of one 8-bit channel, separable, as the imaging library does it: each pass rounds to 8 bits.
pub(super) fn resize_bicubic(src: &[u8], sw: usize, sh: usize, dw: usize, dh: usize) -> Vec<u8> {
    let horizontal = pass(src, sw, sh, dw, true);
    pass(&horizontal, dw, sh, dh, false)
}

fn kernel(x: f64) -> f64 {
    const A: f64 = -0.5;
    let x = x.abs();
    if x < 1.0 {
        ((A + 2.0) * x - (A + 3.0)) * x * x + 1.0
    } else if x < 2.0 {
        (((x - 5.0) * x + 8.0) * x - 4.0) * A
    } else {
        0.0
    }
}

fn pass(src: &[u8], sw: usize, sh: usize, out: usize, across: bool) -> Vec<u8> {
    let (in_len, lines) = if across { (sw, sh) } else { (sh, sw) };
    let scale = in_len as f64 / out as f64;
    let filter = scale.max(1.0);
    let support = 2.0 * filter;
    let taps: Vec<(usize, Vec<f64>)> = (0..out)
        .map(|o| {
            let center = (o as f64 + 0.5) * scale;
            let lo = ((center - support + 0.5).floor().max(0.0)) as usize;
            let hi = ((center + support + 0.5).floor() as usize).min(in_len);
            let mut w: Vec<f64> = (lo..hi)
                .map(|j| kernel((j as f64 + 0.5 - center) / filter))
                .collect();
            let total: f64 = w.iter().sum();
            for x in &mut w {
                *x /= total;
            }
            (lo, w)
        })
        .collect();
    let mut dst = vec![0u8; if across { out * lines } else { lines * out }];
    for line in 0..lines {
        for (o, (lo, w)) in taps.iter().enumerate() {
            let sum: f64 = w
                .iter()
                .enumerate()
                .map(|(k, &wk)| {
                    let at = if across {
                        line * sw + lo + k
                    } else {
                        (lo + k) * sw + line
                    };
                    src[at] as f64 * wk
                })
                .sum();
            let value = sum.round().clamp(0.0, 255.0) as u8;
            let at = if across { line * out + o } else { o * sw + line };
            dst[at] = value;
        }
    }
    dst
}
