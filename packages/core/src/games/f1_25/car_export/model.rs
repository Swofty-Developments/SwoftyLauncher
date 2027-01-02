//! A car's main model as the editor reads it: one piece for each material and part, placed in the car's space and
//! written into car.bin with the offsets car.json lists.

use std::sync::OnceLock;

use regex::Regex;
use serde::Serialize;
use swofty_formats::car_model::{CarModel, Vertex};

use crate::Result;

/// The detail level the editor shows.
pub const LEVEL: usize = 0;

/// One piece of the car: a material on one part, with the byte offsets of its arrays in car.bin.
#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct Piece {
    pub material: String,
    pub part: String,
    pub pivot: [f64; 3],
    pub verts: usize,
    pub tris: usize,
    pub pos: usize,
    pub nrm: usize,
    pub uv: usize,
    pub idx: usize,
}

/// A node's placement: its origin in the car's space, and the world image of each unit axis less the origin.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Placing {
    pub origin: [f64; 3],
    pub axes: [[f64; 3]; 3],
}

impl Placing {
    /// The point `p` of the node, in the car's space.
    pub fn point(&self, p: [f32; 3]) -> [f32; 3] {
        let mut out = self.origin;
        for (k, axis) in self.axes.iter().enumerate() {
            for (o, a) in out.iter_mut().zip(axis) {
                *o += p[k] as f64 * a;
            }
        }
        out.map(|x| x as f32)
    }

    /// The direction `n` of the node, in the car's space, scaled to unit length as the editor expects.
    pub fn direction(&self, n: [f32; 3]) -> [f32; 3] {
        let mut out = [0.0f64; 3];
        for (k, axis) in self.axes.iter().enumerate() {
            for (o, a) in out.iter_mut().zip(axis) {
                *o += n[k] as f64 * a;
            }
        }
        let len = out.iter().map(|x| x * x).sum::<f64>().sqrt() + 1e-9;
        out.map(|x| (x / len) as f32)
    }
}

/// The part of a record's triangles that one bone owns: the vertices they use, in order, and the triangles renumbered
/// to those vertices.
#[derive(Debug, Clone, PartialEq)]
pub struct Share {
    pub bone: u16,
    pub verts: Vec<u32>,
    pub idx: Vec<u32>,
}

/// Splits a record's triangles by the bone of each triangle's first vertex, bones in ascending order. Each bone's
/// vertices are the ones its triangles use, sorted, and its indices point at them.
pub fn split(tris: &[[u32; 3]], bone_of: impl Fn(u32) -> u16) -> Vec<Share> {
    let mut bones: Vec<u16> = tris.iter().map(|t| bone_of(t[0])).collect();
    bones.sort_unstable();
    bones.dedup();
    bones
        .into_iter()
        .map(|bone| {
            let own: Vec<[u32; 3]> = tris.iter().copied().filter(|t| bone_of(t[0]) == bone).collect();
            let mut verts: Vec<u32> = own.iter().flatten().copied().collect();
            verts.sort_unstable();
            verts.dedup();
            let idx = own
                .iter()
                .flatten()
                .map(|v| verts.binary_search(v).expect("every vertex of a share is listed") as u32)
                .collect();
            Share { bone, verts, idx }
        })
        .collect()
}

/// The material name the editor matches: a season car names its records `swofty_<car>_<group>_<nn>`, and the rest of
/// the game's records keep their names, which map to the parts the editor paints.
pub fn material(name: &str) -> String {
    static RE: OnceLock<Regex> = OnceLock::new();
    let re = RE.get_or_init(|| {
        Regex::new(r"^swofty_[a-z0-9]{2}_(?:sw_)?([a-z]+)(?:_(\d+))?").expect("a valid pattern")
    });
    let Some(m) = re.captures(name) else {
        return name.to_owned();
    };
    let group = &m[1];
    let number = m.get(2).map(|n| n.as_str());
    if group == "paint" && !matches!(number, None | Some("01")) {
        return "generic".to_owned();
    }
    match group {
        "paint" => "body",
        "rim" => "wheel",
        "carbon" => "carbon_tile_1",
        "glass" => "generic",
        "light" => "rear light",
        _ => "generic",
    }
    .to_owned()
}

/// The shown material of a piece: a season car's own wheel parts take the wheel's material.
pub fn shown(record: &str, material: String, part: &str) -> String {
    if record.starts_with("swofty_") && part.starts_with("wheel_") {
        "wheel".to_owned()
    } else {
        material
    }
}

/// Appends the bytes of `values` as little-endian floats or ints to `blob`, returning the offset they start at.
pub(super) fn put<T: Copy, const N: usize>(
    blob: &mut Vec<u8>,
    values: &[T],
    bytes: impl Fn(T) -> [u8; N],
) -> usize {
    let at = blob.len();
    for &v in values {
        blob.extend_from_slice(&bytes(v));
    }
    at
}

/// The placing of node `node` of the model.
pub fn placing(model: &CarModel, node: usize) -> Result<Placing> {
    let origin = model.node_world(node, [0.0; 3])?;
    let mut axes = [[0.0; 3]; 3];
    for (k, axis) in axes.iter_mut().enumerate() {
        let mut e = [0.0; 3];
        e[k] = 1.0;
        let p = model.node_world(node, e)?;
        for (a, (p, o)) in axis.iter_mut().zip(p.iter().zip(origin.iter())) {
            *a = p - o;
        }
    }
    Ok(Placing { origin, axes })
}

/// The pieces of the model's detail level, and their arrays appended to `blob`.
pub fn pieces(model: &CarModel, blob: &mut Vec<u8>) -> Result<Vec<Piece>> {
    let lod = model.lod(LEVEL)?;
    let mut out = Vec::new();
    for (ri, rec) in lod.records.iter().enumerate() {
        if rec.name == "rainbeads" || rec.count < 3 {
            continue;
        }
        let verts: Vec<Vertex> = model.record_vertices(LEVEL, ri)?;
        let tris = model.triangles(LEVEL, ri)?;
        let material = material(&rec.name);
        for share in split(&tris, |v| verts[v as usize].bone) {
            let Some(&node) = model.bones.get(share.bone as usize) else {
                continue;
            };
            let place = placing(model, node)?;
            let part = model.nodes[node].name.clone();
            let picked: Vec<Vertex> = share.verts.iter().map(|&v| verts[v as usize]).collect();
            let pos: Vec<[f32; 3]> = picked.iter().map(|v| place.point(v.pos)).collect();
            let nrm: Vec<[f32; 3]> = picked.iter().map(|v| place.direction(v.normal)).collect();
            let uv: Vec<[f32; 4]> = picked.iter().map(|v| v.uv).collect();
            let piece = Piece {
                material: shown(&rec.name, material.clone(), &part),
                part,
                pivot: model.node_world(node, [0.0; 3])?.map(|x| (x * 1e5).round() / 1e5),
                verts: share.verts.len(),
                tris: share.idx.len() / 3,
                pos: put(blob, &pos, |p: [f32; 3]| flat3(p)),
                nrm: put(blob, &nrm, |n: [f32; 3]| flat3(n)),
                uv: put(blob, &uv, |u: [f32; 4]| flat4(u)),
                idx: put(blob, &share.idx, u32::to_le_bytes),
            };
            out.push(piece);
        }
    }
    Ok(out)
}

pub(super) fn flat3(v: [f32; 3]) -> [u8; 12] {
    let mut b = [0u8; 12];
    for (i, x) in v.iter().enumerate() {
        b[i * 4..i * 4 + 4].copy_from_slice(&x.to_le_bytes());
    }
    b
}

pub(super) fn flat4(v: [f32; 4]) -> [u8; 16] {
    let mut b = [0u8; 16];
    for (i, x) in v.iter().enumerate() {
        b[i * 4..i * 4 + 4].copy_from_slice(&x.to_le_bytes());
    }
    b
}
