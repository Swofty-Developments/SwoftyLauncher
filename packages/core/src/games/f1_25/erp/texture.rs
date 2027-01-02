//! `replace-texture`: a PNG in the place of a stock texture. The texture keeps its own format family, takes the PNG's
//! size and holds every mip level inside the archive, so it needs no loose mip file.

use swofty_formats::erp::{Packer, Resource};
use swofty_formats::surface::Surface;
use swofty_formats::texture;

use super::fail;
use crate::Result;
use crate::games::f1_25::hud::textures::decode_png;

const SURFACE: &str = "GfxSurfaceRes";
const VIEW: &str = "GfxSRVResource";

/// The view of a texture resource, which is the resource's name without `.image`. `None` for a name that is no image.
pub(super) fn view_of(resource: &str) -> Option<&str> {
    resource.strip_suffix(".image")
}

fn whole(side: u32) -> bool {
    side.is_power_of_two() && (4..=4096).contains(&side)
}

/// Puts the PNG `png` in the texture `surface` and its view `view`, both copies taken from the archive. Returns the
/// new size and format. Nothing is changed when the texture is not a single surface of a format family the writer
/// makes, or when the PNG's sides are not powers of two from 4 to 4096.
pub(super) fn replace(
    packer: &Packer,
    surface: &mut Resource,
    view: &mut Resource,
    png: &[u8],
) -> Result<(u32, u32, u32)> {
    if surface.kind() != SURFACE {
        return Err(fail(format!(
            "{} is a {}, not a {SURFACE}",
            surface.name,
            surface.kind()
        )));
    }
    if view.kind() != VIEW {
        return Err(fail(format!("{} is a {}, not a {VIEW}", view.name, view.kind())));
    }
    let h = texture::header(surface).map_err(crate::Error::Formats)?;
    if h.codec().is_none() {
        return Err(fail(format!(
            "{} is format {:#x}; a replacement keeps BC1, BC3, BC5 or BC7 only",
            surface.name, h.format
        )));
    }
    if h.layers > 1 {
        return Err(fail(format!(
            "{} is a texture array of {} slices; replace-texture takes one texture",
            surface.name, h.layers
        )));
    }
    if surface.fragments.len() < 2 {
        return Err(fail(format!("{} has no pixel fragment", surface.name)));
    }
    let art = decode_png(png)?;
    if !whole(art.width) || !whole(art.height) {
        return Err(fail(format!(
            "the PNG is {}x{}; each side must be a power of two from 4 to 4096",
            art.width, art.height
        )));
    }
    let made =
        Surface::encode(h.format, &art.rgba, art.width, art.height, true).map_err(crate::Error::Formats)?;
    surface
        .set_fragment_with(packer, 0, &made.header())
        .map_err(crate::Error::Formats)?;
    surface
        .set_fragment_with(packer, 1, &made.pixels)
        .map_err(crate::Error::Formats)?;
    surface.fragments.truncate(2);
    surface.hash = surface.content_hash().map_err(crate::Error::Formats)?;
    view.set_fragment_with(packer, 0, &made.srv_data(&surface.name))
        .map_err(crate::Error::Formats)?;
    Ok((art.width, art.height, h.format))
}

#[cfg(test)]
mod tests {
    use swofty_formats::erp::{Fragment, Packer, Resource, kind};
    use swofty_formats::texture::{self, Codec};

    use super::*;

    fn png(w: u32, h: u32) -> Vec<u8> {
        let rgba: Vec<u8> = (0..w * h)
            .flat_map(|i| {
                let (x, y) = (i % w, i / w);
                [(x * 255 / (w - 1)) as u8, (y * 255 / (h - 1)) as u8, 90, 255]
            })
            .collect();
        let mut out = Vec::new();
        let mut enc = png::Encoder::new(&mut out, w, h);
        enc.set_color(png::ColorType::Rgba);
        enc.set_depth(png::BitDepth::Eight);
        enc.write_header().unwrap().write_image_data(&rgba).unwrap();
        out
    }

    fn stock(format: u32, w: u32, h: u32, fragments: usize) -> (Resource, Resource) {
        let name = "eaid://t/tex/skin_d.tif.image";
        let head = Surface::from_blocks(
            format,
            w,
            h,
            1,
            vec![0; Codec::of(format).unwrap().level_bytes(w, h)],
        )
        .unwrap()
        .header();
        let template = Resource {
            name: name.to_owned(),
            kind: kind(SURFACE).unwrap(),
            unk: Vec::new(),
            fragments: (0..fragments)
                .map(|_| Fragment::new(*b"temp", 0, 0x10, 17, Vec::new()))
                .collect(),
            hash: [0; 16],
        };
        let mut data = vec![
            head.to_vec(),
            vec![0; Codec::of(format).unwrap().level_bytes(w, h)],
        ];
        data.extend((2..fragments).map(|_| vec![1, b'x', 0, 0, 0, 0]));
        let surface = Resource::like(name, &template, &data).unwrap();
        let view_template = Resource {
            name: "eaid://t/tex/skin_d.tif".to_owned(),
            kind: kind(VIEW).unwrap(),
            unk: Vec::new(),
            fragments: vec![Fragment::new(*b"temp", 0, 0x10, 17, Vec::new())],
            hash: [0; 16],
        };
        let view = Resource::like("eaid://t/tex/skin_d.tif", &view_template, &[vec![0; 24]]).unwrap();
        (surface, view)
    }

    #[test]
    fn a_bc1_texture_takes_a_png_of_its_own_format_with_every_mip() {
        let (mut surface, mut view) = stock(54, 16, 16, 3);
        let (w, h, format) = replace(&Packer::default(), &mut surface, &mut view, &png(64, 32)).unwrap();
        assert_eq!((w, h, format), (64, 32, 54));
        assert_eq!(surface.fragments.len(), 2, "the loose mip descriptor is dropped");
        assert_eq!(surface.hash, surface.content_hash().unwrap());
        let head = surface.fragments[0].data().unwrap();
        let (fmt, width, height, levels) = Surface::parse_header(&head).unwrap();
        assert_eq!((fmt, width, height, levels), (54, 64, 32, 7));
        assert_eq!(
            surface.fragments[1].data().unwrap().len(),
            chain(Codec::Bc1, 64, 32)
        );
        let img = texture::decode(&surface).unwrap();
        assert_eq!((img.width, img.height), (64, 32));
        let view_data = view.fragments[0].data().unwrap();
        assert_eq!(&view_data[..4], &5u32.to_le_bytes());
        assert!(view_data.ends_with(b"eaid://t/tex/skin_d.tif.image\0"));
    }

    fn chain(codec: Codec, mut w: u32, mut h: u32) -> usize {
        let mut total = 0;
        loop {
            total += codec.level_bytes(w, h);
            if w == 1 && h == 1 {
                return total;
            }
            w = (w / 2).max(1);
            h = (h / 2).max(1);
        }
    }

    #[test]
    fn a_bc5_normal_map_stays_bc5() {
        let (mut surface, mut view) = stock(65, 8, 8, 2);
        let (_, _, format) = replace(&Packer::default(), &mut surface, &mut view, &png(16, 16)).unwrap();
        assert_eq!(format, 65);
        assert_eq!(texture::header(&surface).unwrap().format, 65);
    }

    #[test]
    fn a_side_that_is_not_a_power_of_two_is_refused_and_nothing_moves() {
        let (mut surface, mut view) = stock(54, 16, 16, 3);
        let before = surface.clone();
        let err = replace(&Packer::default(), &mut surface, &mut view, &png(24, 16)).unwrap_err();
        assert!(err.to_string().contains("power of two"), "{err}");
        assert_eq!(surface.fragments.len(), before.fragments.len());
        assert_eq!(surface.hash, before.hash);
    }

    #[test]
    fn a_texture_array_and_a_resource_of_another_kind_are_refused() {
        let (mut surface, mut view) = stock(54, 16, 16, 2);
        let mut head = surface.fragments[0].data().unwrap();
        head[28..32].copy_from_slice(&3u32.to_le_bytes());
        surface.set_fragment(0, &head).unwrap();
        let err = replace(&Packer::default(), &mut surface, &mut view, &png(16, 16)).unwrap_err();
        assert!(err.to_string().contains("texture array"), "{err}");
        let (mut flat, mut other) = stock(54, 16, 16, 2);
        other.kind = kind("GfxMaterialRes").unwrap();
        let err = replace(&Packer::default(), &mut flat, &mut other, &png(16, 16)).unwrap_err();
        assert!(err.to_string().contains("not a GfxSRVResource"), "{err}");
    }
}
