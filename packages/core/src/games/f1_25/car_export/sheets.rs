//! The pictures of a car: each sheet is the first surface of its kind in the archive, at the largest size the game
//! keeps (its loose mip file, up to 2048 px a side), written as PNG.

use std::path::Path;

use regex::Regex;
use swofty_formats::erp::Resource;
use swofty_formats::texture::{self, Codec, Image, SideFile, decode_pixels, side_file};

use super::archive::Loaded;
use crate::Result;

/// The largest side a loose mip level is read at.
pub const MOST: u32 = 2048;
/// The largest side of a header the game writes.
const MAX_SIDE: u32 = 8192;
/// The most loose mip levels a surface's side table may list.
const MAX_LEVELS: usize = 32;
/// The largest loose level read, in bytes.
const MAX_LEVEL_BYTES: usize = 1 << 28;

/// A sheet the editor reads: its file name, its pattern on the surface's base name, and a word the name must not
/// end with before the match (the game's own wheel pictures are not the car's body sheets).
pub struct Sheet {
    pub key: &'static str,
    pub pattern: &'static str,
    pub not_after: Option<&'static str>,
}

/// The sheets of a car, in the order car.json lists them.
pub const SHEETS: [Sheet; 6] = [
    Sheet {
        key: "paint_d",
        pattern: r"_paint(?:_01)?_d\.",
        not_after: None,
    },
    Sheet {
        key: "decal_da",
        pattern: r"_decal_da\.",
        not_after: Some("wheel"),
    },
    Sheet {
        key: "wheel_d",
        pattern: r"_wheel_d\.",
        not_after: Some("steering"),
    },
    Sheet {
        key: "wheel_s",
        pattern: r"_wheel_s\.",
        not_after: Some("steering"),
    },
    Sheet {
        key: "details_d",
        pattern: r"_details?_d\.",
        not_after: None,
    },
    Sheet {
        key: "details_s",
        pattern: r"_details?_s\.",
        not_after: None,
    },
];

impl Sheet {
    fn regex(&self) -> Regex {
        Regex::new(self.pattern).expect("a valid sheet pattern")
    }

    /// Whether a surface's base name is this sheet: the pattern matches, and the word before it is not `not_after`.
    pub fn takes(&self, base: &str) -> bool {
        let re = self.regex();
        re.find_iter(base)
            .any(|m| self.not_after.is_none_or(|w| !base[..m.start()].ends_with(w)))
    }
}

fn base(name: &str) -> Option<&str> {
    name.rsplit('/').next()
}

/// The first surface of the archive that `sheet` takes, in the archive's order.
pub fn surface_for<'a>(archive: &'a Loaded, sheet: &Sheet) -> Option<&'a Resource> {
    archive
        .resources
        .iter()
        .find(|r| r.name.ends_with(".image") && base(&r.name).is_some_and(|b| sheet.takes(b)))
}

/// A surface's picture at the largest size its loose mip file holds up to [`MOST`], or its own header size. `None`
/// when the surface is not a format the editor shows.
pub fn picture(surface: &Resource, root: &Path) -> Result<Option<Image>> {
    let head = texture::header(surface)?;
    let (w, h) = (head.width, head.height);
    let Some(codec) = head.codec() else {
        return Ok(None);
    };
    if surface.fragments.len() < 2 || !(0 < w && w <= MAX_SIDE) || !(0 < h && h <= MAX_SIDE) {
        return Ok(None);
    }
    if let Some((w, h, raw)) = larger(surface, root, codec, w, h)? {
        let rgba = decode_pixels(codec, w, h, &raw)?;
        return Ok(Some(Image {
            width: w,
            height: h,
            rgba,
        }));
    }
    let data = surface.fragments[1].data()?;
    let rgba = decode_pixels(codec, w, h, &data)?;
    Ok(Some(Image {
        width: w,
        height: h,
        rgba,
    }))
}

/// The largest loose level of the surface that is a whole power of two of its header, up to [`MOST`] a side, read
/// from the game folder. `None` when the surface has no loose file or the file is not there.
fn larger(
    surface: &Resource,
    root: &Path,
    codec: Codec,
    w: u32,
    h: u32,
) -> Result<Option<(u32, u32, Vec<u8>)>> {
    if surface.fragments.len() < 3 {
        return Ok(None);
    }
    let Some(side) = side_file(surface)? else {
        return Ok(None);
    };
    if !root.join(&side.path).is_file() {
        return Ok(None);
    }
    Ok(find_level(&side, root, codec, w, h))
}

pub fn find_level(side: &SideFile, root: &Path, codec: Codec, w: u32, h: u32) -> Option<(u32, u32, Vec<u8>)> {
    for (i, level) in side.levels.iter().take(MAX_LEVELS).enumerate() {
        let matched = (1..7u32).find_map(|k| {
            let (big_w, big_h) = (w << k, h << k);
            (codec.level_bytes(big_w, big_h) == level.size as usize).then_some((big_w, big_h))
        });
        let Some((big_w, big_h)) = matched else {
            continue;
        };
        if big_w.max(big_h) > MOST || level.size as usize > MAX_LEVEL_BYTES {
            continue;
        }
        if let Ok(raw) = side.read(root, i) {
            if raw.len() == codec.level_bytes(big_w, big_h) {
                return Some((big_w, big_h, raw));
            }
        }
    }
    None
}

/// Writes the PNG of an RGBA picture to `path`.
pub fn write_png(path: &Path, image: &Image) -> Result<()> {
    let file = std::fs::File::create(path).map_err(crate::io_err(path))?;
    let mut enc = png::Encoder::new(std::io::BufWriter::new(file), image.width, image.height);
    enc.set_color(png::ColorType::Rgba);
    enc.set_depth(png::BitDepth::Eight);
    enc.write_header()
        .and_then(|mut w| w.write_image_data(&image.rgba))
        .map_err(|e| crate::Error::Other(format!("{}: {e}", path.display())))
}

/// Writes every sheet the archive has into `out` and returns the keys written, in [`SHEETS`] order.
pub fn write_sheets(archive: &Loaded, root: &Path, out: &Path) -> Result<Vec<String>> {
    let mut done = Vec::new();
    for sheet in &SHEETS {
        let Some(surface) = surface_for(archive, sheet) else {
            continue;
        };
        if let Some(image) = picture(surface, root)? {
            write_png(&out.join(format!("{}.png", sheet.key)), &image)?;
            done.push(sheet.key.to_owned());
        }
    }
    Ok(done)
}
