//! `car.wheel`: a steering wheel made in the editor, with its own sheets and rev lights, on one car.

use std::path::PathBuf;

use sha2::{Digest, Sha256};
use swofty_formats::car_model::{CarFile, WheelModel, fit_wheel};
use swofty_formats::erp::Resource;
use swofty_formats::surface::{Surface, stream_descriptor};
use swofty_formats::texture;

use super::paint::{IMAGE, fail, put, sheet};
use crate::Result;
use crate::games::f1_25::erp::CarResources;
use crate::games::f1_25::hud::textures::decode_png;

const LAMPS: usize = 15;
const LIT: &str = "rev_lights_on.tif";

/// The file name of the texture `name`, without its ending, when it is one of the car's steering wheel sheets.
fn wheel_sheet(name: &str) -> Option<&str> {
    let stem = name.strip_suffix(IMAGE)?.rsplit('/').next()?;
    stem.contains("steering").then_some(stem)
}

/// The sheet with its roughness where the game's wheel sheets have it. Theirs hold the roughness in red, the metalness
/// in blue and the same 92 in green all over.
fn surface_sheet(png: &[u8]) -> Result<Surface> {
    let mut art = decode_png(png)?;
    for px in art.rgba.chunks_exact_mut(4) {
        px[0] = px[1];
        px[1] = 92;
    }
    sheet(art, false)
}

pub(super) struct Made<'a> {
    /// The car archive the op names.
    pub car: &'a str,
    pub model: &'a [u8],
    pub colour: &'a [u8],
    pub surface: &'a [u8],
    pub lights: Option<&'a [String; LAMPS]>,
}

/// Puts the wheel `made` on `car`. `commons` are the teams' shared archives, one of which has the
/// game's rev lights.
pub(super) fn apply(car: &mut CarResources, made: &Made, commons: &[PathBuf]) -> Result<()> {
    let wheel = WheelModel::parse(made.model)?;
    let colour = sheet(decode_png(made.colour)?, true)?;
    let surface = surface_sheet(made.surface)?;
    let names = car.names();
    let sheets: Vec<(&String, &str)> = names.iter().filter_map(|n| Some((n, wheel_sheet(n)?))).collect();
    if !sheets.iter().any(|(_, stem)| stem.ends_with("_d")) {
        return Err(fail("the car has no sheet for its steering wheel"));
    }
    fit_wheel(car, &wheel)?;
    let flat = Surface::from_rgba(&[128, 128, 255, 255].repeat(64), 8, 8, false, true)?;
    let clear = Surface::from_rgba(&[0; 256], 8, 8, true, true)?;
    for (name, stem) in sheets {
        let new = match stem.rsplit('_').next() {
            Some("d") => &colour,
            Some("s") => &surface,
            Some("n") => &flat,
            // The labels are drawn for the car's own buttons.
            Some("da") => &clear,
            _ => continue,
        };
        put(car, name, new)?;
    }
    match made.lights {
        Some(lights) => light(car, made.car, lights, commons),
        None => Ok(()),
    }
}

/// Gives the car rev lights of its own. Every car shares the game's picture of lit lamps, so this car gets a copy of
/// the material and of the picture, under names of the same length as the game's.
fn light(car: &mut CarResources, rel: &str, lights: &[String; LAMPS], commons: &[PathBuf]) -> Result<()> {
    let names = car.names();
    let material = names
        .iter()
        .find(|n| n.contains("/vehicle_revs_type") && n.ends_with(".material"))
        .cloned()
        .ok_or_else(|| fail("the car has no material for its rev lights"))?;
    let bytes = car.fragment(&material, 0)?;
    let lit = texts(&bytes)
        .find(|t| t.ends_with(LIT))
        .ok_or_else(|| fail(format!("{material} names no picture of lit lamps")))?;
    let picture_in = |archive: &CarResources| {
        let held = |name: &str| archive.resource(name).cloned();
        Some((held(&format!("{lit}.image"))?, held(&lit)?))
    };
    // A 2025 car holds the picture itself; the cars of 2026 share one.
    let (image, view) = picture_in(car)
        .or_else(|| {
            let shared = commons.iter().filter(|path| path.is_file());
            shared
                .filter_map(|path| CarResources::open(path).ok())
                .find_map(|a| picture_in(&a))
        })
        .ok_or_else(|| fail(format!("{lit} is not in the car's or the teams' shared archive")))?;
    // The cars of My Team share one model, so the names come from the car's file.
    let tag: String = Sha256::digest(rel.to_ascii_lowercase())
        .iter()
        .take(3)
        .map(|b| format!("{b:02x}"))
        .collect();
    let own_lit = lit.replace("rev_lights_on", &format!("s{tag}_on_on"));
    let own_material = material.replace("/vehicle_revs_type", &format!("/s{tag}_revs_type"));
    debug_assert!(own_lit.len() == lit.len() && own_material.len() == material.len());

    let mut picture = texture::decode(&image)?;
    let width = picture.width as usize;
    for (i, px) in picture.rgba.chunks_exact_mut(4).enumerate() {
        let lamp = (i % width * LAMPS / width).min(LAMPS - 1);
        let bright = px[..3].iter().copied().max().unwrap_or(0) as u32;
        for (k, c) in px[..3].iter_mut().enumerate() {
            let of = u8::from_str_radix(&lights[lamp][1 + 2 * k..3 + 2 * k], 16)
                .map_err(|_| fail("a rev light is not a colour"))?;
            *c = (bright * of as u32 / 255) as u8;
        }
    }
    let made = Surface::from_rgba(&picture.rgba, picture.width, picture.height, true, true)?;
    let own_image = format!("{own_lit}.image");
    let mut data = vec![made.header().to_vec(), made.pixels.clone()];
    if image.fragments.len() > 2 {
        data.push(stream_descriptor(
            "",
            own_lit.strip_prefix("eaid://").unwrap_or(&own_lit),
        ));
    }
    car.add_resource(Resource::like(&own_image, &image, &data)?)?;
    car.add_resource(Resource::like(&own_lit, &view, &[made.srv_data(&own_image)])?)?;
    let template = car
        .resource(&material)
        .cloned()
        .ok_or_else(|| fail(format!("{material} is not in the car archive")))?;
    car.add_resource(Resource::like(
        &own_material,
        &template,
        &[swapped(&bytes, &lit, &own_lit)],
    )?)?;
    for name in names {
        if car.kind(&name).as_deref() == Some("GfxMatBindRes") {
            let held = car.fragment(&name, 0)?;
            let new = swapped(&held, &material, &own_material);
            if new != held {
                car.set_fragment(&name, 0, new)?;
            }
        }
    }
    Ok(())
}

/// The texts in a resource that end in a zero byte.
fn texts(bytes: &[u8]) -> impl Iterator<Item = String> + '_ {
    bytes
        .split(|&b| b == 0)
        .filter_map(|t| std::str::from_utf8(t).ok().map(str::to_owned))
}

/// `bytes` with each whole text `from` as `to`, which is as long.
fn swapped(bytes: &[u8], from: &str, to: &str) -> Vec<u8> {
    let whole: Vec<u8> = from.bytes().chain([0]).collect();
    let mut out = bytes.to_vec();
    let mut at = 0;
    while at + whole.len() <= out.len() {
        if out[at..].starts_with(&whole) && (at == 0 || out[at - 1] == 0) {
            out[at..at + to.len()].copy_from_slice(to.as_bytes());
            at += whole.len();
        } else {
            at += 1;
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_wheels_sheets_are_found_by_name() {
        let at = |stem: &str| wheel_sheet(&format!("eaid://x/textures/{stem}.tif.image")).is_some();
        assert!(at("haas_steering_wheel_d") && at("lotus_steering_wheel_decal_da"));
        assert!(!at("haas_paint_d") && wheel_sheet("eaid://x/haas_steering_wheel_d.tif").is_none());
    }

    #[test]
    fn only_whole_texts_are_swapped() {
        let out = swapped(b"ab\0abc\0xab\0ab\0", "ab", "zz");
        assert_eq!(out, b"zz\0abc\0xab\0zz\0");
    }
}
