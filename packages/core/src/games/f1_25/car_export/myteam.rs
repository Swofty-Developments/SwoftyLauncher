//! The My Team designs of the game: every design that has a picture of its suit, gloves, helmet or boots in the game's
//! livery folders. Written to `kits/myteam/kit.json` with the full pictures and a small preview of each. A piece that is a
//! plain colour is left out of the pictures and listed under `flat`, as the game colours it from its masks.

use std::path::Path;

use regex::Regex;
use serde_json::{Value, json};
use swofty_formats::texture::Image;

use super::index::{Entry, Index};
use super::kits::{decode, open};
use super::sheets::write_png;
use super::wheel::resize_bicubic;
use crate::{Error, Result, io_err};

/// The folder of the designs in kits, and of the previews inside it.
pub const FOLDER: &str = "myteam";
/// The side of a preview, in pixels.
const PREVIEW: u32 = 256;

/// The categories a design is listed under, by the folder of its archive.
const CATEGORIES: [(&str, &str); 9] = [
    ("tier01", "Tier 1"),
    ("tier02", "Tier 2"),
    ("tier03", "Tier 3"),
    ("tier04", "Tier 4"),
    ("tier05", "Tier 5"),
    ("titlesponsor", "Title sponsor"),
    ("replica", "Replica"),
    ("novelty", "Extra"),
    ("unassigned", "Unassigned"),
];

/// The pieces of a design, by the suffix of their picture, as the editor names them.
fn piece_of(suffix: &str) -> Option<&'static str> {
    Some(match suffix {
        "livery_v2" => "suit",
        "glove" | "gloves" => "gloves",
        "helmet" => "helmet",
        "boots" => "boots",
        _ => return None,
    })
}

fn category_of(folder: &str) -> Option<&'static str> {
    CATEGORIES
        .iter()
        .find(|(k, _)| *k == folder)
        .map(|(_, name)| *name)
}

/// The folder of an archive's path: its second part, as `livery_package/tier01/...` gives `tier01`.
fn folder_of(archive: &str) -> &str {
    archive.split('/').nth(1).unwrap_or_default()
}

/// Writes the My Team kit into `dir`: the designs' pictures, their previews, and kit.json.
pub fn write(game: &Path, index: &Index, dir: &Path) -> Result<()> {
    let pattern = Regex::new(r"^(.+)_(livery_v2|glove|gloves|helmet|boots)_d$").expect("a valid pattern");
    let previews = dir.join("previews");
    std::fs::create_dir_all(&previews).map_err(io_err(&previews))?;
    let mut designs: Vec<(String, Value)> = Vec::new();
    let mut flat = Vec::new();
    for base in index.bases().map(str::to_owned).collect::<Vec<_>>() {
        let Some(caps) = pattern.captures(&base) else {
            continue;
        };
        let (design, suffix) = (caps[1].to_owned(), caps[2].to_owned());
        if design.starts_with("charname") || design.starts_with("gender") {
            continue;
        }
        let Some(piece) = piece_of(&suffix) else {
            continue;
        };
        let entries: Vec<&Entry> = index.named(&base).collect();
        let Some(first) = entries.first() else {
            continue;
        };
        let Some(category) = category_of(folder_of(&first.archive)) else {
            continue;
        };
        let cat = folder_of(&first.archive).to_owned();
        let rels: Vec<&Entry> = entries
            .into_iter()
            .filter(|e| folder_of(&e.archive) == cat)
            .collect();
        if !designs.iter().any(|(id, _)| *id == design) {
            designs.push((
                design.clone(),
                json!({
                    "id": design,
                    "category": category,
                    "name": design.replace('_', " "),
                    "pieces": {},
                }),
            ));
        }
        let first = rels[0];
        let archive = open(game, &first.archive, |n, _| n == first.name)?;
        let Some((resource, image)) = decode(game, &archive, &base)? else {
            continue;
        };
        if is_plain(&image) {
            flat.push(json!({ "design": design, "piece": piece, "colour": mean(&image) }));
            continue;
        }
        let file = format!("{design}_{piece}_d.png");
        write_png(&dir.join(&file), &image)?;
        let preview = preview_of(&image);
        let preview_file = format!("{design}_{piece}.png");
        write_png(&previews.join(&preview_file), &preview)?;
        let masked = index.has(&format!("{design}_{suffix}_m"))
            || (suffix == "glove" && index.has(&format!("{design}_glove_m")));
        let places: Vec<Value> = rels.iter().map(|e| json!([e.archive, e.name])).collect();
        let entry = json!({
            "resource": resource,
            "full_px": [image.width, image.height],
            "file": file,
            "preview": format!("previews/{preview_file}"),
            "masked": masked,
            "places": places,
        });
        if let Some((_, value)) = designs.iter_mut().find(|(id, _)| *id == design) {
            value["pieces"][piece] = entry;
        }
    }
    let designs: Vec<Value> = designs
        .into_iter()
        .map(|(_, v)| v)
        .filter(|v| v["pieces"].as_object().is_some_and(|p| !p.is_empty()))
        .collect();
    if designs.is_empty() {
        return Err(Error::Other("the game has no My Team designs".into()));
    }
    let kit = json!({
        "team": FOLDER,
        "pictures": {},
        "drivers": [],
        "designs": designs,
        "flat": flat,
    });
    let file = dir.join("kit.json");
    let text = serde_json::to_vec(&kit).map_err(|e| Error::Other(format!("kit.json: {e}")))?;
    std::fs::write(&file, text).map_err(io_err(&file))
}

/// Whether every pixel of the picture's colour is the same, as a plain base is: the spread of each channel is under 2.
fn is_plain(image: &Image) -> bool {
    let n = (image.width * image.height) as f64;
    (0..3).all(|c| {
        let values = image.rgba.iter().skip(c).step_by(4).map(|&v| v as f64);
        let mean = values.clone().sum::<f64>() / n;
        let var = values.map(|v| (v - mean).powi(2)).sum::<f64>() / n;
        var.sqrt() < 2.0
    })
}

/// The mean colour of the picture, rounded to whole levels per channel.
fn mean(image: &Image) -> Vec<f64> {
    let n = (image.width * image.height) as f64;
    (0..3)
        .map(|c| {
            let sum: f64 = image.rgba.iter().skip(c).step_by(4).map(|&v| v as f64).sum();
            (sum / n).round()
        })
        .collect()
}

/// The preview of a picture: it fits within [`PREVIEW`] on both sides, keeping its proportions, and is never enlarged.
/// As the imaging library makes thumbnails, the picture is first reduced by a whole factor with a box filter, then
/// resized with the bicubic filter.
fn preview_of(image: &Image) -> Image {
    let (w, h) = (image.width, image.height);
    if w <= PREVIEW && h <= PREVIEW {
        return Image {
            width: w,
            height: h,
            rgba: image.rgba.clone(),
        };
    }
    let (nw, nh) = if w >= h {
        (PREVIEW, ((h as u64 * PREVIEW as u64 / w as u64) as u32).max(1))
    } else {
        (((w as u64 * PREVIEW as u64 / h as u64) as u32).max(1), PREVIEW)
    };
    let (fx, fy) = (((w / nw) / 2).max(1), ((h / nh) / 2).max(1));
    let (rw, rh) = (w.div_ceil(fx), h.div_ceil(fy));
    let channel = |c: usize| -> Vec<u8> {
        let plane: Vec<u8> = image.rgba.iter().skip(c).step_by(4).copied().collect();
        let reduced = box_reduce(&plane, w as usize, h as usize, (fx as usize, fy as usize));
        resize_bicubic(&reduced, rw as usize, rh as usize, nw as usize, nh as usize)
    };
    let (r, g, b, a) = (channel(0), channel(1), channel(2), channel(3));
    let rgba = (0..(nw * nh) as usize)
        .flat_map(|i| [r[i], g[i], b[i], a[i]])
        .collect();
    Image {
        width: nw,
        height: nh,
        rgba,
    }
}

/// One channel reduced by a whole factor per axis: every block of the factor's size becomes its rounded mean.
fn box_reduce(src: &[u8], w: usize, h: usize, (fx, fy): (usize, usize)) -> Vec<u8> {
    let (ow, oh) = (w.div_ceil(fx), h.div_ceil(fy));
    let mut out = vec![0u8; ow * oh];
    for oy in 0..oh {
        for ox in 0..ow {
            let (mut sum, mut n) = (0u32, 0u32);
            for y in oy * fy..((oy + 1) * fy).min(h) {
                for x in ox * fx..((ox + 1) * fx).min(w) {
                    sum += src[y * w + x] as u32;
                    n += 1;
                }
            }
            out[oy * ow + ox] = ((sum + n / 2) / n) as u8;
        }
    }
    out
}
