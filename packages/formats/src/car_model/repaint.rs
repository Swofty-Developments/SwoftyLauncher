//! A paint layout of the add-on's own for a car's painted body. The game's sheets put both sides of a car, and often
//! several panels, on the same spot, so a free design needs a sheet on which every place of the body is its own.

use std::collections::HashMap;

use super::carry::{self, CarryRef};
use super::geom;
use super::slots::{Found, Selection, Tri};
use super::swap::{self, MAX_PIECE, Piece};
use super::{CarFile, CarModel};
use crate::{Error, Result};

const MAGIC: &[u8; 4] = b"SWPL";
const TRI_LEN: usize = 15 * 4;
const MAX_TRIS: usize = 1_000_000;

/// A triangle's corners on the car, and where they lie on a sheet.
pub(super) type Placed = ([[f32; 3]; 3], [[f32; 2]; 3]);

/// Where the painted body lies on a sheet: triangles in the car's world space and their corners' coordinates.
#[derive(Debug, Clone, PartialEq)]
pub struct Layout {
    tris: Vec<Placed>,
}

impl Layout {
    /// Reads a layout file: `SWPL`, the version 1 and the triangle count as u32s, then per triangle its three
    /// positions and its three coordinates as little-endian f32s.
    pub fn parse(data: &[u8]) -> Result<Self> {
        let bad = |what: &str| Error::Format(format!("the paint layout {what}"));
        let word = |at: usize| {
            data.get(at..at + 4)
                .map(|b| u32::from_le_bytes(b.try_into().expect("4 bytes")))
        };
        if data.get(..4) != Some(MAGIC) || word(4) != Some(1) {
            return Err(bad("is not a version 1 layout"));
        }
        let count = word(8).unwrap_or(0) as usize;
        let body = data.get(12..).unwrap_or_default();
        if count == 0 || count > MAX_TRIS || body.len() != count * TRI_LEN {
            return Err(bad(&format!(
                "says {count} triangles and holds {} bytes",
                body.len()
            )));
        }
        let mut tris = Vec::with_capacity(count);
        for t in body.chunks_exact(TRI_LEN) {
            let f: [f32; 15] =
                std::array::from_fn(|i| f32::from_le_bytes(t[i * 4..i * 4 + 4].try_into().expect("4 bytes")));
            if f.iter().any(|v| !v.is_finite() || v.abs() > 100.0) {
                return Err(bad("holds a number that is not a place on a car"));
            }
            tris.push((
                std::array::from_fn(|k| [f[k * 3], f[k * 3 + 1], f[k * 3 + 2]]),
                std::array::from_fn(|k| [f[9 + k * 2], f[10 + k * 2]]),
            ));
        }
        Ok(Self { tris })
    }
}

/// Lays the painted body of `target` out as `layout` says, on every detail level. `clear` is a place on the car's
/// sponsor sheet with nothing on it, which the body then shows in place of the car's own sponsors. Returns the
/// number of triangles laid out. On an error nothing is written.
pub fn repaint(target: &mut dyn CarFile, layout: &Layout, clear: [f32; 2]) -> Result<usize> {
    let mut model = CarModel::read(&*target)?;
    let paint = carry::paint_name(&model)?
        .ok_or_else(|| Error::Format(format!("{}: the car has no painted body", model.stem)))?;
    let sheet = CarryRef::from_layout(&layout.tris)
        .ok_or_else(|| Error::Format("the paint layout is empty".into()))?;
    let mut done = 0;
    for level in 0..model.lods.len() {
        for record in 0..model.lod(level)?.records.len() {
            if model.lod(level)?.records[record].name == paint {
                done += repaint_record(&mut model, level, record, &sheet, clear)?;
            }
        }
    }
    model.write(target)?;
    Ok(done)
}

fn repaint_record(
    model: &mut CarModel,
    level: usize,
    record: usize,
    sheet: &CarryRef,
    clear: [f32; 2],
) -> Result<usize> {
    let verts = model.record_vertices(level, record)?;
    let tris: Vec<(usize, [u32; 3])> = model
        .triangles(level, record)?
        .into_iter()
        .enumerate()
        .filter(|(_, [a, b, c])| a != b && b != c && a != c)
        .collect();
    if tris.is_empty() {
        return Ok(0);
    }
    let mut frames = HashMap::new();
    for v in &verts {
        if let std::collections::hash_map::Entry::Vacant(e) = frames.entry(v.bone) {
            let node = *model.bones.get(v.bone as usize).ok_or_else(|| {
                Error::Format(format!("{}: a body vertex is on bone {}", model.stem, v.bone))
            })?;
            e.insert((
                geom::world(&model.nodes, node)?,
                geom::world_rotation(&model.nodes, node)?,
            ));
        }
    }
    let mut laid = Vec::with_capacity(tris.len());
    for &(_, corners) in &tris {
        let at = corners.map(|v| {
            let v = &verts[v as usize];
            let (place, turn) = &frames[&v.bone];
            (
                place.apply(geom::to_f64(v.pos)),
                geom::normalized(geom::mulv(*turn, geom::to_f64(v.normal))),
            )
        });
        let found = sheet
            .triangle(at.map(|a| a.0), at.map(|a| a.1))
            .ok_or_else(|| Error::Format("the paint layout is empty".into()))?;
        laid.push((corners, found.map(|s| [s.uv[0], s.uv[1], clear[0], clear[1]])));
    }
    let (name, name_at, streams) = {
        let r = &model.lod(level)?.records[record];
        (r.name.clone(), r.name_at, r.streams.clone())
    };
    swap::remove_tris(
        model,
        level,
        &Selection {
            found: Found::Bones,
            tris: tris
                .iter()
                .map(|&(index, corners)| Tri {
                    record,
                    index,
                    corners,
                })
                .collect(),
        },
    )?;
    let mut added = 0;
    let mut piece = Piece::default();
    // Corners that two triangles share on the sheet stay one vertex.
    let mut known: HashMap<(u32, [u32; 2]), u32> = HashMap::new();
    for (corners, uvs) in laid {
        if piece.verts.len() + 3 > MAX_PIECE {
            swap::flush(model, level, &name, name_at, &streams, &mut piece, &mut added)?;
            known.clear();
        }
        let tri = std::array::from_fn(|k| {
            let uv = uvs[k];
            *known
                .entry((corners[k], [uv[0].to_bits(), uv[1].to_bits()]))
                .or_insert_with(|| {
                    let mut v = verts[corners[k] as usize];
                    v.uv = uv;
                    piece.verts.push(v);
                    piece.verts.len() as u32 - 1
                })
        });
        piece.tris.push(tri);
    }
    swap::flush(model, level, &name, name_at, &streams, &mut piece, &mut added)?;
    Ok(added)
}
