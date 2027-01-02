//! The textures, materials, bindings, clips and string table the LCD's picture and bars take.

use std::path::Path;

use swofty_formats::animclip;
use swofty_formats::emb;
use swofty_formats::erp::ErpFile;
use swofty_formats::material::Material;
use swofty_formats::pkg::{Node, Pkg, Val, Value};
use swofty_formats::surface::{Surface, TextureResources};

use super::scene::{SURFACE_H, SURFACE_W};
use crate::games::f1_25::hud::textures::material_with;
use crate::{Error, Result};

pub const COMP: &str = "eaid://ui_package/art/osd/components/steering_lcd_display/";
pub const MATS: &str = "eaid://ui_package/art/osd/materials/steering_lcd_display/";
pub const TEXS: &str = "eaid://ui_package/art/osd/textures/steering_lcd_display/";
pub const SCENE: &str = "eaid://ui_package/art/osd/components/steering_lcd_display/lcd_display.idf";
pub const ACST: &str = "eaid://ui_package/art/osd/components/steering_lcd_display/lcd_display.idf?context=animstringtable&file=0";
pub const BG_MATERIAL: &str = "lcd_bg_grad.material";
pub const BAR_MATERIAL: &str = "lcd_ers_bar.material";

pub const PICTURE: &str = "cd_lcd_picture";

pub fn err(msg: impl std::fmt::Display) -> Error {
    Error::Other(format!("display: {msg}"))
}

/// Every fragment of one resource in the archive at `path`.
pub fn read_fragments(path: &Path, resource: &str) -> Result<Vec<Vec<u8>>> {
    let file = ErpFile::open(path).map_err(|e| err(format!("{}: {e}", path.display())))?;
    let res = file
        .erp
        .find(resource)
        .map_err(|e| err(format!("{resource}: {e}")))?;
    let loaded = file.load(res).map_err(|e| err(format!("{resource}: {e}")))?;
    loaded
        .fragments
        .iter()
        .map(|f| Ok(f.data().map_err(|e| err(format!("{resource}: {e}")))?.to_vec()))
        .collect()
}

/// A picture as a surface and its view: the resource names are `<name>.tif.image` and `<name>.tif`.
pub fn picture_textures(rgba: &[u8], name: &str) -> Result<TextureResources> {
    let surface = Surface::from_rgba(rgba, SURFACE_W as u32, SURFACE_H as u32, true, false)
        .map_err(|e| err(format!("picture: {e}")))?;
    Ok(TextureResources::new(&format!("{TEXS}{name}"), &surface))
}

/// A picture's view name, as its material links it.
pub fn picture_view(name: &str) -> String {
    format!("{TEXS}{name}.tif")
}

/// A picture's background material, the stock gradient with its diffuse texture set to the picture.
pub fn picture_material(stock: &[u8], name: &str) -> Result<Vec<u8>> {
    material_with(stock, &picture_view(name), None).map_err(|e| err(format!("picture material: {e}")))
}

/// A bar's fill material: the stock bar material with its colour set to `rgb`, alpha 1.
pub fn fill_material(stock: &[u8], rgb: [u8; 3]) -> Result<Vec<u8>> {
    let mut m = Material::parse(stock).map_err(|e| err(format!("bar material: {e}")))?;
    let c = [
        rgb[0] as f32 / 255.0,
        rgb[1] as f32 / 255.0,
        rgb[2] as f32 / 255.0,
        1.0,
    ];
    m.set_floats("me_colour", &c)
        .map_err(|e| err(format!("me_colour: {e}")))?;
    Ok(m.to_bytes())
}

/// The binding of one slot of a quad mesh to a material.
pub fn binding(slot: &str, material: &str) -> Vec<u8> {
    emb::write(&[(slot.to_owned(), material.to_owned())])
}

/// The string table with the names appended, and each name's index in it. The table is sorted, so the names must sort
/// after every name in it; the bar names take a `t` prefix for that.
pub fn names_in_table(stock: &[u8], names: &[String]) -> Result<(Vec<u8>, Vec<i32>)> {
    let refs: Vec<&str> = names.iter().map(String::as_str).collect();
    let (table, _) = animclip::append_strings(stock, &refs).map_err(|e| err(format!("string table: {e}")))?;
    let all = animclip::read_strings(&table).map_err(|e| err(format!("string table: {e}")))?;
    let idx = names
        .iter()
        .map(|n| {
            all.iter()
                .position(|s| s == n)
                .map(|i| i as i32)
                .ok_or_else(|| err(format!("{n} is not in the string table")))
        })
        .collect::<Result<Vec<i32>>>()?;
    Ok((table, idx))
}

/// A bar's clip, from the stock `harv_anim` clip: the channels name the bar, the position key at `syst` offset 16 is
/// the fill's origin, the scale keys at 32 and 44 run from a sliver to the full fill `full` (x and z at full), and the
/// key at 64 is the rotation. The game puts all of them on the node, so the clip must turn the bar to the camera too:
/// the stock clip moves an unturned parent, and its bar would stand edge on and not be seen.
/// The stock packets hold two channels each, which the clip reader does not take, so the stock bytes are edited.
pub fn bar_clip(
    stock_temp: &[u8],
    stock_syst: &[u8],
    node: &str,
    name_index: i32,
    origin: [f32; 3],
    rotation: [f32; 4],
    full: [f32; 3],
) -> Result<(Vec<u8>, Vec<u8>)> {
    let mut p = Pkg::parse(stock_temp).map_err(|e| err(format!("clip: {e}")))?;
    let packets = p
        .root
        .as_obj_mut()
        .and_then(|o| o.get_mut("packets"))
        .and_then(Node::as_arr_mut)
        .ok_or_else(|| err("the stock bar clip has no packets"))?;
    let mut channels = 0;
    for pk in packets.items.iter_mut() {
        let chs = pk
            .as_obj_mut()
            .and_then(|o| o.get_mut("channels"))
            .and_then(Node::as_arr_mut)
            .ok_or_else(|| err("a stock clip packet has no channels"))?;
        for ch in chs.items.iter_mut() {
            let o = ch
                .as_obj_mut()
                .ok_or_else(|| err("a stock clip channel is not an object"))?;
            o.set("name", Node::Val(Val::str(node)));
            let idx = o
                .get_mut("name_index")
                .and_then(Node::as_val_mut)
                .ok_or_else(|| err("a stock clip channel has no name_index"))?;
            idx.value = Value::Raw(name_index.to_le_bytes().to_vec());
            channels += 1;
        }
    }
    if channels == 0 {
        return Err(err("the stock bar clip has no channels"));
    }
    let temp = p.to_bytes().map_err(|e| err(format!("clip: {e}")))?;
    let mut syst = stock_syst.to_vec();
    let put = |syst: &mut Vec<u8>, at: usize, v: &[f32]| -> Result<()> {
        let dst = syst
            .get_mut(at..at + v.len() * 4)
            .ok_or_else(|| err("the stock bar clip's syst is shorter than its keys"))?;
        for (i, f) in v.iter().enumerate() {
            dst[i * 4..i * 4 + 4].copy_from_slice(&f.to_le_bytes());
        }
        Ok(())
    };
    put(&mut syst, 16, &origin)?;
    put(&mut syst, 32, &[0.001, 1.0, full[2]])?;
    put(&mut syst, 44, &[full[0], 1.0, full[2]])?;
    put(&mut syst, 64, &rotation)?;
    Ok((temp, syst))
}
