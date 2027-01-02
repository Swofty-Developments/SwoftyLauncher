//! `car.model`: a slot of the car made of a model from the editor. Its first triangles wear the car's paint and the rest
//! are bare carbon. The model is in the car's space, in metres, the same space as the paint layout.

use std::collections::BTreeMap;
use std::collections::btree_map::Entry;

use super::carry::{self, CarryRef};
use super::geom;
use super::slots::{self, Selection, Slot, select_with};
use super::swap::{self, MAX_PIECE, Piece};
use super::{CarFile, CarModel, Vertex};
use crate::{Error, Result};

const MAGIC: &[u8; 4] = b"SWMD";
const MAX_TRIANGLES: usize = 60_000;
/// The farthest a place may be from the car's origin, in metres.
const REACH: f32 = 10.0;
const TRIANGLE_BYTES: usize = 72;
const HEADER_BYTES: usize = 16;

/// A corner of a model triangle: a place in the car's space and the unit normal there.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Corner {
    pub pos: [f32; 3],
    pub normal: [f32; 3],
}

/// A triangle of the model. It wears the car's paint when `painted`, and bare carbon otherwise.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct ModelTri {
    pub corners: [Corner; 3],
    pub painted: bool,
}

/// A model made in the editor, in the car's space.
#[derive(Debug, Clone, PartialEq)]
pub struct ModelPart {
    pub tris: Vec<ModelTri>,
}

impl ModelPart {
    /// Reads a model file: `SWMD`, the version 1, the triangle count and how many of them wear paint, all as
    /// little-endian u32s. Then per triangle three corners of six f32s, the place and the unit normal.
    pub fn parse(data: &[u8]) -> Result<Self> {
        let bad = |what: &str| Error::Format(format!("the model file {what}"));
        let word = |at: usize| {
            data.get(at..at + 4)
                .map(|b| u32::from_le_bytes([b[0], b[1], b[2], b[3]]))
                .ok_or_else(|| bad("ends too soon"))
        };
        if data.get(..4) != Some(MAGIC.as_slice()) {
            return Err(bad("is not a model file"));
        }
        let version = word(4)?;
        if version != 1 {
            return Err(bad(&format!("is version {version}, not 1")));
        }
        let count = word(8)? as usize;
        if !(1..=MAX_TRIANGLES).contains(&count) {
            return Err(bad(&format!("has {count} triangles, from 1 to {MAX_TRIANGLES}")));
        }
        let painted = word(12)? as usize;
        if painted > count {
            return Err(bad(&format!(
                "has {painted} painted triangles of {count}, at most all of them"
            )));
        }
        let want = HEADER_BYTES + count * TRIANGLE_BYTES;
        if data.len() != want {
            return Err(bad(&format!(
                "is {} bytes, where {count} triangles take {want}",
                data.len()
            )));
        }
        let mut tris = Vec::with_capacity(count);
        for (i, t) in data[HEADER_BYTES..].chunks_exact(TRIANGLE_BYTES).enumerate() {
            let mut corners = [Corner {
                pos: [0.0; 3],
                normal: [0.0; 3],
            }; 3];
            for (k, c) in t.chunks_exact(24).enumerate() {
                let v: [f32; 6] = std::array::from_fn(|j| {
                    f32::from_le_bytes([c[4 * j], c[4 * j + 1], c[4 * j + 2], c[4 * j + 3]])
                });
                if v.iter().any(|x| !x.is_finite()) {
                    return Err(bad(&format!(
                        "holds a number that is not finite, in triangle {i}"
                    )));
                }
                if v[..3].iter().any(|x| x.abs() > REACH) {
                    return Err(bad(&format!(
                        "has a place beyond {REACH} m from the car, in triangle {i}"
                    )));
                }
                let len = (v[3] * v[3] + v[4] * v[4] + v[5] * v[5]).sqrt();
                if (len - 1.0).abs() > 1e-3 {
                    return Err(bad(&format!(
                        "has a normal that is not of unit length, in triangle {i}"
                    )));
                }
                corners[k] = Corner {
                    pos: [v[0], v[1], v[2]],
                    normal: [v[3], v[4], v[5]],
                };
            }
            tris.push(ModelTri {
                corners,
                painted: i < painted,
            });
        }
        Ok(Self { tris })
    }
}

/// The bone the body's paint sits on: the one most of the paint record's vertices are on, the lowest on a tie. The
/// model's places are taken into its space.
fn body_bone(model: &CarModel) -> Result<usize> {
    let paint = carry::paint_name(model)?;
    let mut count: BTreeMap<usize, usize> = BTreeMap::new();
    for (rec, r) in model.lod(0)?.records.iter().enumerate() {
        if paint.as_deref() != Some(r.name.as_str()) {
            continue;
        }
        for v in model.record_vertices(0, rec)? {
            *count.entry(v.bone as usize).or_default() += 1;
        }
    }
    let mut best: Option<(usize, usize)> = None;
    for (bone, n) in count {
        if best.is_none_or(|(_, m)| n > m) {
            best = Some((bone, n));
        }
    }
    best.map(|(bone, _)| bone).ok_or_else(|| {
        Error::Format(format!(
            "{}: the car has no painted body to take a model's place from",
            model.stem
        ))
    })
}

/// The record of `level` that wears the body paint: the paint's own record, else any painted record.
fn painted_record(model: &CarModel, level: usize, paint: Option<&str>) -> Result<Option<usize>> {
    let records = &model.lod(level)?.records;
    Ok(paint
        .and_then(|p| records.iter().position(|r| r.name == p))
        .or_else(|| records.iter().position(|r| carry::is_painted(&r.name))))
}

/// The bone most of the slot's own corners are on, so that the model is put on the slot's bone and the slot selects it
/// on every level. The body's bone when the slot has no triangles on the finest level.
fn slot_bone(model: &CarModel, level: usize, sel: &Selection, body: usize) -> Result<usize> {
    let mut count: BTreeMap<usize, usize> = BTreeMap::new();
    let mut verts: BTreeMap<usize, Vec<Vertex>> = BTreeMap::new();
    for t in &sel.tris {
        let own = match verts.entry(t.record) {
            Entry::Occupied(e) => e.into_mut(),
            Entry::Vacant(e) => e.insert(model.record_vertices(level, t.record)?),
        };
        for &c in &t.corners {
            *count.entry(own[c as usize].bone as usize).or_default() += 1;
        }
    }
    let mut best: Option<(usize, usize)> = None;
    for (bone, n) in count {
        if best.is_none_or(|(_, m)| n > m) {
            best = Some((bone, n));
        }
    }
    Ok(best.map_or(body, |(bone, _)| bone))
}

/// Puts `part` on `target` in place of the slot's own pieces, the same mesh on every detail level. Returns the number
/// of triangles put on level 0. On an error nothing is written.
pub fn fit_model(target: &mut dyn CarFile, slot: Slot, part: &ModelPart) -> Result<usize> {
    let mut model = CarModel::read(&*target)?;
    let chassis = slots::chassis_rule(&model, slot)?;
    let paint = carry::paint_name(&model)?;
    let body = body_bone(&model)?;
    let carry = if part.tris.iter().any(|t| t.painted) {
        Some(CarryRef::new(&model)?)
    } else {
        None
    };
    let finest = select_with(&model, 0, slot, chassis)?;
    let bone = slot_bone(&model, 0, &finest, body)?;
    let node = model.bones[bone];
    let place = geom::world(&model.nodes, node)?;
    let back = geom::transpose(geom::world_rotation(&model.nodes, node)?);
    let mut added = 0;
    for level in 0..model.lods.len() {
        let sel = select_with(&model, level, slot, chassis)?;
        let painted = painted_record(&model, level, paint.as_deref())?;
        let carbon = model
            .lod(level)?
            .records
            .iter()
            .position(|r| swap::is_carbon(&r.name));
        if part.tris.iter().any(|t| t.painted) && painted.is_none() {
            return Err(Error::Format(format!(
                "{}: level {level} has no painted record for the model to wear",
                model.stem
            )));
        }
        if part.tris.iter().any(|t| !t.painted) && carbon.is_none() {
            return Err(Error::Format(format!(
                "{}: level {level} has no carbon record for the model's bare triangles",
                model.stem
            )));
        }
        swap::remove_tris(&mut model, level, &sel)?;
        let mut extra_of: BTreeMap<usize, [u16; 3]> = BTreeMap::new();
        for rec in painted.into_iter().chain(carbon) {
            let extra = model
                .record_vertices(level, rec)?
                .first()
                .map_or([0; 3], |v| v.extra);
            extra_of.insert(rec, extra);
        }
        let mut per_record: BTreeMap<usize, Vec<[Vertex; 3]>> = BTreeMap::new();
        for tri in &part.tris {
            let rec = if tri.painted { painted } else { carbon }.unwrap_or_default();
            let world = tri.corners.map(|c| geom::to_f64(c.pos));
            let world_n = tri.corners.map(|c| geom::to_f64(c.normal));
            let surfaces = match (&carry, tri.painted) {
                (Some(carry), true) => Some(carry.triangle(world, world_n).ok_or_else(|| {
                    Error::Format(format!(
                        "{}: no body surface to take a model coordinate from",
                        model.stem
                    ))
                })?),
                _ => None,
            };
            let mut local = [[0.0; 3]; 3];
            let mut local_n = [[0.0; 3]; 3];
            for k in 0..3 {
                local[k] = place.invert(world[k])?;
                local_n[k] = geom::normalized(geom::mulv(back, world_n[k]));
            }
            let facing = geom::dot(
                geom::cross(geom::sub(local[1], local[0]), geom::sub(local[2], local[0])),
                geom::add(geom::add(local_n[0], local_n[1]), local_n[2]),
            );
            let order = if facing < 0.0 { [0, 2, 1] } else { [0, 1, 2] };
            let extra = extra_of.get(&rec).copied().unwrap_or([0; 3]);
            let verts = order.map(|k| {
                let n = local_n[k];
                let side = if n[0].abs() < 0.9 {
                    [1.0, 0.0, 0.0]
                } else {
                    [0.0, 1.0, 0.0]
                };
                let along = geom::normalized(geom::cross(n, side));
                let uv = surfaces.map(|s| s[k].uv).unwrap_or([0.0; 4]);
                let uv1 = surfaces.map(|s| s[k].uv1).unwrap_or([0.0; 4]);
                Vertex {
                    pos: local[k].map(|x| x as f32),
                    normal: n.map(|x| x as f32),
                    tangent: [along[0] as f32, along[1] as f32, along[2] as f32, 1.0],
                    uv,
                    uv1,
                    bone: bone as u16,
                    extra,
                }
            });
            per_record.entry(rec).or_default().push(verts);
        }
        for (rec, tris) in per_record {
            let (name, name_at, streams) = {
                let r = &model.lod(level)?.records[rec];
                (r.name.clone(), r.name_at, r.streams.clone())
            };
            for chunk in tris.chunks(MAX_PIECE / 3) {
                let mut piece = Piece::default();
                for corners in chunk {
                    let base = piece.verts.len() as u32;
                    piece.verts.extend_from_slice(corners);
                    piece.tris.push([base, base + 1, base + 2]);
                }
                let mut n = 0;
                swap::flush(&mut model, level, &name, name_at, &streams, &mut piece, &mut n)?;
                if level == 0 {
                    added += chunk.len();
                }
            }
        }
    }
    model.refresh_bounds()?;
    model.write(target)?;
    Ok(added)
}
