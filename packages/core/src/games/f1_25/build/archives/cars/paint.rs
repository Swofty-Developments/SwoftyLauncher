//! `car.paint`: a design's own sheets on a car's painted body, which first gets the layout the sheets are drawn in.

use swofty_formats::car_model::{self, Layout};
use swofty_formats::surface::{Surface, stream_descriptor};
use swofty_formats::texture;

use crate::games::f1_25::erp::CarResources;
use crate::games::f1_25::hud::textures::{Art, decode_png};
use crate::{Error, Result};

pub(super) const IMAGE: &str = ".tif.image";
/// The square sizes a clear place on the sponsor sheet is looked for in, in texels of a sheet of 1024, largest first.
const CLEAR_SIZES: [u32; 4] = [64, 32, 16, 8];

pub(super) fn fail(why: impl Into<String>) -> Error {
    Error::Other(why.into())
}

/// A car's paint sheet: `<team>_paint_d` on a game car, `swofty_<car>_paint_01_d` and its copies per driver on a
/// season car. Some cars keep a copy of the colour for their metallic paint in `<team>_paint_c`.
fn is_colour(name: &str) -> bool {
    let Some(stem) = name.strip_suffix(IMAGE).and_then(|n| n.rsplit('/').next()) else {
        return false;
    };
    match stem.starts_with("swofty_") {
        true => stem
            .split_once("_paint_01_d")
            .is_some_and(|(_, rest)| rest.is_empty() || rest.starts_with("_numctx")),
        false => stem.ends_with("_paint_d") || stem.ends_with("_paint_c"),
    }
}

fn ends(name: &str, end: &str) -> bool {
    name.strip_suffix(IMAGE).is_some_and(|n| n.ends_with(end))
}

/// A sheet with all of its levels.
pub(super) fn sheet(art: Art, srgb: bool) -> Result<Surface> {
    let Art { width, height, rgba } = art;
    let whole = |n: u32| n.is_power_of_two() && (64..=4096).contains(&n);
    if !whole(width) || !whole(height) {
        return Err(fail(format!(
            "a sheet is {width}x{height}; each side must be a power of two from 64 to 4096"
        )));
    }
    Ok(Surface::from_rgba(&rgba, width, height, srgb, true)?)
}

/// Puts `surface` in place of the texture `image`, and its format and levels in the view the materials name.
pub(super) fn put(car: &mut CarResources, image: &str, surface: &Surface) -> Result<()> {
    let found = |name: &str, car: &CarResources| {
        car.resource(name)
            .cloned()
            .ok_or_else(|| fail(format!("{name} is not in the car archive")))
    };
    let mut res = found(image, car)?;
    res.set_fragment(0, &surface.header())?;
    res.set_fragment(1, &surface.pixels)?;
    if res.fragments.len() > 2 {
        // The game's larger levels are in a file of their own. The new sheet holds all of its levels itself.
        let stem = image.strip_suffix(IMAGE).unwrap_or(image);
        res.set_fragment(
            2,
            &stream_descriptor("", stem.strip_prefix("eaid://").unwrap_or(stem)),
        )?;
    }
    let view = image.strip_suffix(".image").unwrap_or(image);
    let mut srv = found(view, car)?;
    srv.set_fragment(0, &surface.srv_data(image))?;
    car.put_resource(res)?;
    car.put_resource(srv)
}

/// The middle of the largest empty square of the car's sponsor sheet, as texture coordinates.
fn clear_place(car: &CarResources) -> Result<[f32; 2]> {
    use swofty_formats::car_model::CarFile;
    let Some(name) = car.names().into_iter().find(|n| ends(n, "_decal_da")) else {
        return Ok([0.0; 2]);
    };
    let decal = texture::decode(car.resource(&name).expect("named above"))?;
    let empty = |x: u32, y: u32, n: u32| {
        (y..y + n).all(|y| (x..x + n).all(|x| decal.rgba[((y * decal.width + x) * 4 + 3) as usize] == 0))
    };
    for size in CLEAR_SIZES {
        let n = (size * decal.width / 1024).max(4);
        for y in (0..decal.height.saturating_sub(n - 1)).step_by(n as usize) {
            for x in (0..decal.width.saturating_sub(n - 1)).step_by(n as usize) {
                if empty(x, y, n) {
                    let mid = |at: u32, whole: u32| (at as f32 + n as f32 / 2.0) / whole as f32;
                    return Ok([mid(x, decal.width), mid(y, decal.height)]);
                }
            }
        }
    }
    Err(fail("the car's sponsor sheet has no empty place"))
}

/// Lays the car's body out as `layout` says and puts the sheets on it.
pub(super) fn apply(
    car: &mut CarResources,
    layout: &[u8],
    colour: &[u8],
    surface: Option<&[u8]>,
) -> Result<()> {
    use swofty_formats::car_model::CarFile;
    let layout = Layout::parse(layout)?;
    let colour = sheet(decode_png(colour)?, true)?;
    let surface = surface.map(|s| sheet(decode_png(s)?, false)).transpose()?;
    let names = car.names();
    let sheets: Vec<&String> = names.iter().filter(|n| is_colour(n)).collect();
    if sheets.is_empty() {
        return Err(fail("the car has no paint sheet"));
    }
    let clear = clear_place(car)?;
    car_model::repaint(car, &layout, clear)?;
    for name in sheets {
        put(car, name, &colour)?;
    }
    // The car's own surface sheet is drawn for the old layout, so a design without one gets an even gloss.
    let gloss = match surface {
        Some(s) => s,
        None => Surface::from_rgba(&[0, 92, 0, 255].repeat(64), 8, 8, false, true)?,
    };
    for name in names.iter().filter(|n| ends(n, "_paint_s")) {
        put(car, name, &gloss)?;
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_cars_colour_sheets_are_found_by_name() {
        let at = |stem: &str| is_colour(&format!("eaid://x/textures/{stem}.tif.image"));
        for yes in [
            "gm_cadillac_paint_d",
            "gm_cadillac_paint_c",
            "swofty_zz_paint_01_d",
            "swofty_zz_paint_01_d_numctx12_n1",
        ] {
            assert!(at(yes), "{yes}");
        }
        for no in [
            "gm_cadillac_paint_s",
            "gm_cadillac_decal_da",
            "swofty_zz_paint_02_d",
            "swofty_zz_paint_01_s",
        ] {
            assert!(!at(no), "{no}");
        }
    }
}
