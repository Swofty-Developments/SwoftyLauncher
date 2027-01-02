//! The shared 2025 slick tyres, which the editor sets on each car's own rims: their mesh as the game has it, and the
//! tread and sidewall pictures.

use std::path::Path;

use serde::Serialize;
use swofty_formats::car_model::CarModel;
use swofty_formats::texture::{Codec, decode_pixels, header};

use super::archive::Loaded;
use super::model::{flat3, flat4, put};
use super::sheets::write_png;
use crate::{Error, Result, io_err};

/// The archive of the shared tyres, relative to the game folder.
pub const ARCHIVE: &str = "2025_asset_groups/f1_2025_vehicle_package/teams/common_fom.erp";
/// The tyre mesh's name without its level.
const MESH: &str = "eaid://f1_2025_vehicle_package/shared/tyres/idf/tyres.idf";
const TREAD: &str = "slick_diffuse.tif.image";
const WALL: &str = "sidewall_diffuse.texarray.image";

/// One tyre piece: the mesh as the game holds it, in its own space, with offsets into car.bin.
#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct Piece {
    pub material: String,
    pub part: String,
    pub verts: usize,
    pub tris: usize,
    pub pos: usize,
    pub nrm: usize,
    pub uv: usize,
    pub idx: usize,
}

#[derive(Serialize)]
struct TyreJson<'a> {
    pieces: &'a [Piece],
}

/// The part a tyre piece is: its corner, from the sign of its vertices' mean position. The front is the +z side and the
/// left the +x side, as the editor expects.
pub fn part_of(mean: [f64; 3]) -> String {
    let front = if mean[2] > 0.0 { 'f' } else { 'b' };
    let left = if mean[0] > 0.0 { 'l' } else { 'r' };
    format!("tyre_{front}{left}")
}

/// Writes the tyres folder into `dir`: car.bin, car.json and the pictures.
pub fn write(game: &Path, dir: &Path) -> Result<()> {
    let archive = Loaded::open(&game.join(ARCHIVE), |name, _| {
        name.starts_with(MESH) || name.ends_with(TREAD) || name.ends_with(WALL)
    })?;
    let model = CarModel::read_meshes(&archive, MESH, 1)?;
    let mut blob = Vec::new();
    let mut pieces = Vec::new();
    for (ri, rec) in model.lod(0)?.records.iter().enumerate() {
        let verts = model.record_vertices(0, ri)?;
        let tris = model.triangles(0, ri)?;
        let mut used: Vec<u32> = tris.iter().flatten().copied().collect();
        used.sort_unstable();
        used.dedup();
        let mean = used.iter().fold([0.0f64; 3], |acc, &v| {
            let p = verts[v as usize].pos;
            [acc[0] + p[0] as f64, acc[1] + p[1] as f64, acc[2] + p[2] as f64]
        });
        let n = used.len().max(1) as f64;
        let part = part_of(mean.map(|x| x / n));
        let idx: Vec<u32> = tris
            .iter()
            .flatten()
            .map(|v| used.binary_search(v).expect("every index is used") as u32)
            .collect();
        let picked: Vec<_> = used.iter().map(|&v| verts[v as usize]).collect();
        pieces.push(Piece {
            material: rec.name.clone(),
            part,
            verts: used.len(),
            tris: idx.len() / 3,
            pos: put(
                &mut blob,
                &picked.iter().map(|v| v.pos).collect::<Vec<_>>(),
                flat3,
            ),
            nrm: put(
                &mut blob,
                &picked.iter().map(|v| v.normal).collect::<Vec<_>>(),
                flat3,
            ),
            uv: put(&mut blob, &picked.iter().map(|v| v.uv).collect::<Vec<_>>(), flat4),
            idx: put(&mut blob, &idx, u32::to_le_bytes),
        });
    }
    let bin = dir.join("car.bin");
    std::fs::write(&bin, &blob).map_err(io_err(&bin))?;
    let json = dir.join("car.json");
    let text = serde_json::to_vec(&TyreJson { pieces: &pieces })
        .map_err(|e| Error::Other(format!("tyres car.json: {e}")))?;
    std::fs::write(&json, text).map_err(io_err(&json))?;
    pictures(&archive, dir)
}

/// The tread as tread.png, and the two sidewall layers as wall.png and wall1.png, decoded from BC7.
fn pictures(archive: &Loaded, dir: &Path) -> Result<()> {
    let tread = archive.resources.iter().find(|r| r.name.ends_with(TREAD));
    let wall = archive.resources.iter().find(|r| r.name.ends_with(WALL));
    let (Some(tread), Some(wall)) = (tread, wall) else {
        return Err(Error::Other(
            "the shared tyres have no tread or sidewall picture".into(),
        ));
    };
    let head = header(tread)?;
    let data = tread
        .fragments
        .get(1)
        .ok_or_else(|| Error::Other("the tread has no picture data".into()))?
        .data()?;
    let rgba = decode_pixels(Codec::Bc7, head.width, head.height, &data)?;
    write_png(
        &dir.join("tread.png"),
        &swofty_formats::texture::Image {
            width: head.width,
            height: head.height,
            rgba,
        },
    )?;
    let head = header(wall)?;
    let data = wall
        .fragments
        .get(1)
        .ok_or_else(|| Error::Other("the sidewall has no picture data".into()))?
        .data()?;
    let layers = 2usize;
    let n = data.len() / layers;
    for i in 0..layers {
        let slice = data
            .get(n * i..n * (i + 1))
            .ok_or_else(|| Error::Other("a sidewall layer is missing".into()))?;
        let rgba = decode_pixels(Codec::Bc7, head.width, head.height, slice)?;
        let name = if i == 0 {
            "wall.png".to_owned()
        } else {
            format!("wall{i}.png")
        };
        write_png(
            &dir.join(name),
            &swofty_formats::texture::Image {
                width: head.width,
                height: head.height,
                rgba,
            },
        )?;
    }
    Ok(())
}
