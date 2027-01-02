//! Texture coordinates for painted vertices: each one takes the coordinates of the nearest point on the target car's
//! original body, so a livery lands where the target's own livery lands.

use std::collections::BTreeMap;

use super::CarModel;
use super::geom::{self, V3};
use crate::{Error, Result};

/// The record name of a game car's painted body, whose vertices take the target's coordinates.
const PAINTED: &str = "body";
const CELL: f64 = 0.1;
/// How far past the nearest triangle a facing triangle is still looked for, in metres.
const FACING_REACH: f64 = 0.3;
/// A corner whose own coordinate differs from the mapped one by more than this in either axis takes the mapped one.
const OWN_GAP: f64 = 0.02;
/// How far a mapped corner may sit from the centroid's coordinate, in units of 3D distance times local density.
const REACH: f64 = 3.0;

/// Whether a record called `name` is painted bodywork: `body` on a game car, `swofty_<car>_paint_<nn>` on a season car.
pub fn is_painted(name: &str) -> bool {
    name == PAINTED || (name.starts_with("swofty_") && name.contains("_paint_"))
}

/// The record name that wears the livery: the painted one with the most triangles on level 0. A season car's other
/// painted records are small pieces with coordinates of their own.
pub fn paint_name(model: &CarModel) -> Result<Option<String>> {
    let mut sizes: BTreeMap<&str, u64> = BTreeMap::new();
    for r in model.lod(0)?.records.iter().filter(|r| is_painted(&r.name)) {
        *sizes.entry(&r.name).or_default() += u64::from(r.count);
    }
    Ok(sizes
        .into_iter()
        .max_by_key(|&(_, count)| count)
        .map(|(name, _)| name.to_owned()))
}

/// One triangle of the target's body, in world space, with its texture coordinates at each corner.
#[derive(Debug, Clone, Copy)]
struct BodyTri {
    p: [V3; 3],
    uv: [[f32; 4]; 3],
    uv1: [[f32; 4]; 3],
    normal: V3,
    /// UV units per metre over this triangle's own edges, or `None` when it has none.
    dens: Option<f64>,
    sliver: bool,
}

impl BodyTri {
    fn new(p: [V3; 3], uv: [[f32; 4]; 3], uv1: [[f32; 4]; 3]) -> Self {
        Self {
            p,
            uv,
            uv1,
            normal: geom::normalized(geom::cross(geom::sub(p[1], p[0]), geom::sub(p[2], p[0]))),
            dens: tri_density(&p, &uv),
            sliver: is_sliver(&p),
        }
    }
}

/// The texture coordinates a point of the car's surface has.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Surface {
    pub uv: [f32; 4],
    pub uv1: [f32; 4],
}

/// The target's body as a uniform grid of triangles, and how many UV units one metre of its surface takes.
#[derive(Debug, Clone)]
pub struct CarryRef {
    tris: Vec<BodyTri>,
    lo: V3,
    dims: [usize; 3],
    cells: Vec<Vec<u32>>,
    density: f64,
}

impl CarryRef {
    /// The body of `model`'s level 0, taken from the records that wear its livery.
    pub fn new(model: &CarModel) -> Result<Self> {
        let lod = model.lod(0)?;
        let paint = paint_name(model)?;
        let mut tris = Vec::new();
        for (record, r) in lod.records.iter().enumerate() {
            if paint.as_ref() != Some(&r.name) {
                continue;
            }
            let corners = model.triangles(0, record)?;
            let verts = model.record_vertices(0, record)?;
            for c in corners {
                let mut p = [[0.0; 3]; 3];
                let mut uv = [[0.0; 4]; 3];
                let mut uv1 = [[0.0; 4]; 3];
                for (k, &v) in c.iter().enumerate() {
                    let vert = verts[v as usize];
                    let bone = model.bones.get(vert.bone as usize).copied().ok_or_else(|| {
                        Error::Format(format!("{}: a body vertex is on bone {}", model.stem, vert.bone))
                    })?;
                    p[k] = geom::world(&model.nodes, bone)?.apply(geom::to_f64(vert.pos));
                    uv[k] = vert.uv;
                    uv1[k] = vert.uv1;
                }
                tris.push(BodyTri::new(p, uv, uv1));
            }
        }
        if tris.is_empty() {
            return Err(Error::Format(format!(
                "{}: the car has no painted body to take texture coordinates from",
                model.stem
            )));
        }
        Ok(Self::of(tris))
    }

    /// A paint layout: world triangles and where each corner lies on the sheet. `None` without a triangle.
    pub fn from_layout(layout: &[super::repaint::Placed]) -> Option<Self> {
        let tris: Vec<BodyTri> = layout
            .iter()
            .map(|(p, uv)| {
                BodyTri::new(
                    p.map(geom::to_f64),
                    uv.map(|[u, v]| [u, v, 0.0, 0.0]),
                    [[0.0; 4]; 3],
                )
            })
            .collect();
        (!tris.is_empty()).then(|| Self::of(tris))
    }

    fn of(tris: Vec<BodyTri>) -> Self {
        let density = density(&tris);
        let (lo, hi) = bounds(&tris);
        let dims: [usize; 3] = std::array::from_fn(|k| (((hi[k] - lo[k]) / CELL).floor() as usize) + 1);
        let mut cells = vec![Vec::new(); dims[0] * dims[1] * dims[2]];
        for (i, t) in tris.iter().enumerate() {
            let (a, b) = bbox(&t.p);
            let from = cell_of(a, lo, dims);
            let to = cell_of(b, lo, dims);
            for x in from[0]..=to[0] {
                for y in from[1]..=to[1] {
                    for z in from[2]..=to[2] {
                        cells[index(x, y, z, dims)].push(i as u32);
                    }
                }
            }
        }
        Self {
            tris,
            lo,
            dims,
            cells,
            density,
        }
    }

    /// The texture coordinates of the body point nearest to `p`, preferring a triangle that faces the normal `n`.
    pub fn surface(&self, p: V3, n: V3) -> Option<Surface> {
        let (i, w) = self.nearest(p, n, false)?;
        let t = &self.tris[i];
        let uv: [f32; 4] = std::array::from_fn(|c| (0..3).map(|k| w[k] as f32 * t.uv[k][c]).sum());
        let uv1: [f32; 4] = std::array::from_fn(|c| (0..3).map(|k| w[k] as f32 * t.uv1[k][c]).sum());
        Some(Surface { uv, uv1 })
    }

    /// The texture coordinates of a swapped triangle, corner by corner. Each corner first takes its own nearest
    /// body coordinate. The body triangle nearest the centroid, skipping slivers, then maps all three corners
    /// through its own plane. A corner that differs from that mapping by more than `OWN_GAP` takes the mapped
    /// coordinate, clamped to within `REACH` times its 3D distance from the centroid at the body's local density.
    pub fn triangle(&self, p: [V3; 3], n: [V3; 3]) -> Option<[Surface; 3]> {
        let own = [
            self.surface(p[0], n[0])?,
            self.surface(p[1], n[1])?,
            self.surface(p[2], n[2])?,
        ];
        let centre = std::array::from_fn(|k| (p[0][k] + p[1][k] + p[2][k]) / 3.0);
        let normal = geom::normalized(std::array::from_fn(|k| n[0][k] + n[1][k] + n[2][k]));
        let Some((i, _)) = self.nearest(centre, normal, true) else {
            return Some(own);
        };
        let body = &self.tris[i];
        let local = body.dens.unwrap_or(self.density);
        let (Some(m0), Some(m1), Some(m2), Some(centre_map)) = (
            map_through(body, p[0]),
            map_through(body, p[1]),
            map_through(body, p[2]),
            map_through(body, centre),
        ) else {
            return Some(own);
        };
        let mapped = [m0, m1, m2];
        let mut out = own;
        let mut flagged = false;
        for pair in [0usize, 2] {
            let gap = (0..3).any(|k| pair_gap(own[k].uv, mapped[k].uv, pair) > OWN_GAP);
            if !gap {
                continue;
            }
            flagged = true;
            for k in 0..3 {
                let limit = REACH * local * geom::len(geom::sub(p[k], centre)).max(1e-9);
                let off = [
                    (mapped[k].uv[pair] - centre_map.uv[pair]) as f64,
                    (mapped[k].uv[pair + 1] - centre_map.uv[pair + 1]) as f64,
                ];
                let len = (off[0] * off[0] + off[1] * off[1]).sqrt();
                let scale = if len > limit && len > 0.0 {
                    limit / len
                } else {
                    1.0
                };
                out[k].uv[pair] = centre_map.uv[pair] + (off[0] * scale) as f32;
                out[k].uv[pair + 1] = centre_map.uv[pair + 1] + (off[1] * scale) as f32;
            }
        }
        if flagged {
            for k in 0..3 {
                out[k].uv1 = mapped[k].uv1;
            }
        }
        Some(out)
    }

    /// The body triangle nearest to `p` and the barycentric weights of the nearest point, preferring a triangle
    /// that faces the normal `n`. Slivers are left out when `skip_slivers` is set.
    fn nearest(&self, p: V3, n: V3, skip_slivers: bool) -> Option<(usize, [f64; 3])> {
        let centre = cell_of(p, self.lo, self.dims);
        let mut best_any: Option<(f64, usize, [f64; 3])> = None;
        let mut best_face: Option<(f64, usize, [f64; 3])> = None;
        let max_ring = self.dims.iter().copied().max().unwrap_or(0);
        for ring in 0..=max_ring {
            let reach = (ring as f64 - 1.0).max(0.0) * CELL;
            if best_face.is_some_and(|b| reach * reach > b.0) {
                break;
            }
            if best_any.is_some_and(|b| reach > b.0.sqrt() + FACING_REACH) {
                break;
            }
            for cell in ring_cells(centre, ring, self.dims) {
                for &i in &self.cells[index(cell[0], cell[1], cell[2], self.dims)] {
                    let t = &self.tris[i as usize];
                    if skip_slivers && t.sliver {
                        continue;
                    }
                    let (d2, w) = closest_on_triangle(p, t.p);
                    if best_any.is_none_or(|b| d2 < b.0) {
                        best_any = Some((d2, i as usize, w));
                    }
                    if geom::dot(t.normal, n) >= 0.0 && best_face.is_none_or(|b| d2 < b.0) {
                        best_face = Some((d2, i as usize, w));
                    }
                }
            }
        }
        best_face.or(best_any).map(|(_, i, w)| (i, w))
    }
}

fn density(tris: &[BodyTri]) -> f64 {
    let mut ratios: Vec<f64> = tris
        .iter()
        .flat_map(|t| (0..3).map(move |e| (e, t)))
        .filter_map(|(e, t)| {
            let (a, b) = (e, (e + 1) % 3);
            let d3 = geom::len(geom::sub(t.p[b], t.p[a]));
            let uv = uv_len(t.uv[a], t.uv[b]);
            (d3 > 1e-6 && uv > 1e-9).then_some(uv / d3)
        })
        .collect();
    if ratios.is_empty() {
        return 1.0;
    }
    ratios.sort_by(f64::total_cmp);
    ratios[ratios.len() / 2]
}

fn uv_len(a: [f32; 4], b: [f32; 4]) -> f64 {
    let (du, dv) = ((a[0] - b[0]) as f64, (a[1] - b[1]) as f64);
    let (ds, dt) = ((a[2] - b[2]) as f64, (a[3] - b[3]) as f64);
    (du * du + dv * dv).sqrt().max((ds * ds + dt * dt).sqrt())
}

/// The UV units per metre of one triangle, as the mean over its edges, or `None` when no edge has both a length
/// in 3D and in UV.
fn tri_density(p: &[V3; 3], uv: &[[f32; 4]; 3]) -> Option<f64> {
    let ratios: Vec<f64> = (0..3)
        .filter_map(|e| {
            let (a, b) = (e, (e + 1) % 3);
            let d3 = geom::len(geom::sub(p[b], p[a]));
            let uvl = uv_len(uv[a], uv[b]);
            (d3 > 1e-6 && uvl > 1e-9).then_some(uvl / d3)
        })
        .collect();
    (!ratios.is_empty()).then(|| ratios.iter().sum::<f64>() / ratios.len() as f64)
}

/// A triangle too thin to map through: its altitude is under a fiftieth of its longest edge.
fn is_sliver(p: &[V3; 3]) -> bool {
    let e = [
        geom::sub(p[1], p[0]),
        geom::sub(p[2], p[1]),
        geom::sub(p[0], p[2]),
    ];
    let longest = e.iter().map(|v| geom::dot(*v, *v)).fold(0.0, f64::max);
    let area2 = geom::len(geom::cross(e[0], geom::sub(p[2], p[0])));
    longest > 0.0 && area2 < 0.02 * longest
}

/// The coordinates of `q` through the plane of `body`, extrapolated past its edges, or `None` for a degenerate one.
fn map_through(body: &BodyTri, q: V3) -> Option<Surface> {
    let v0 = geom::sub(body.p[1], body.p[0]);
    let v1 = geom::sub(body.p[2], body.p[0]);
    let v2 = geom::sub(q, body.p[0]);
    let (d00, d01, d11) = (geom::dot(v0, v0), geom::dot(v0, v1), geom::dot(v1, v1));
    let (d20, d21) = (geom::dot(v2, v0), geom::dot(v2, v1));
    let denom = d00 * d11 - d01 * d01;
    if denom.abs() < 1e-18 {
        return None;
    }
    let v = (d11 * d20 - d01 * d21) / denom;
    let w = (d00 * d21 - d01 * d20) / denom;
    let bary = [1.0 - v - w, v, w];
    let uv: [f32; 4] = std::array::from_fn(|c| (0..3).map(|k| bary[k] as f32 * body.uv[k][c]).sum());
    let uv1: [f32; 4] = std::array::from_fn(|c| (0..3).map(|k| bary[k] as f32 * body.uv1[k][c]).sum());
    Some(Surface { uv, uv1 })
}

/// The largest gap between two corners' coordinates over one pair of axes: `pair` 0 is xy, 2 is zw.
fn pair_gap(a: [f32; 4], b: [f32; 4], pair: usize) -> f64 {
    (a[pair] - b[pair]).abs().max((a[pair + 1] - b[pair + 1]).abs()) as f64
}

fn bounds(tris: &[BodyTri]) -> (V3, V3) {
    let mut lo = tris[0].p[0];
    let mut hi = lo;
    for t in tris {
        for p in t.p {
            include(&mut lo, &mut hi, p);
        }
    }
    (lo, hi)
}

fn bbox(p: &[V3; 3]) -> (V3, V3) {
    let mut lo = p[0];
    let mut hi = p[0];
    for q in p.iter().skip(1) {
        include(&mut lo, &mut hi, *q);
    }
    (lo, hi)
}

fn include(lo: &mut V3, hi: &mut V3, p: V3) {
    for (k, &v) in p.iter().enumerate() {
        lo[k] = lo[k].min(v);
        hi[k] = hi[k].max(v);
    }
}

fn cell_of(p: V3, lo: V3, dims: [usize; 3]) -> [usize; 3] {
    std::array::from_fn(|k| {
        let c = ((p[k] - lo[k]) / CELL).floor();
        (c.max(0.0) as usize).min(dims[k] - 1)
    })
}

fn index(x: usize, y: usize, z: usize, dims: [usize; 3]) -> usize {
    (x * dims[1] + y) * dims[2] + z
}

/// The cells at Chebyshev distance `ring` from `centre` that lie in the grid.
fn ring_cells(centre: [usize; 3], ring: usize, dims: [usize; 3]) -> Vec<[usize; 3]> {
    let r = ring as isize;
    let mut out = Vec::new();
    for dx in -r..=r {
        for dy in -r..=r {
            for dz in -r..=r {
                if dx.abs().max(dy.abs()).max(dz.abs()) != r {
                    continue;
                }
                let c = [
                    centre[0] as isize + dx,
                    centre[1] as isize + dy,
                    centre[2] as isize + dz,
                ];
                if (0..3).all(|k| c[k] >= 0 && (c[k] as usize) < dims[k]) {
                    out.push([c[0] as usize, c[1] as usize, c[2] as usize]);
                }
            }
        }
    }
    out
}

/// The squared distance from `p` to the triangle and the barycentric weights of the nearest point.
fn closest_on_triangle(p: V3, t: [V3; 3]) -> (f64, [f64; 3]) {
    let [a, b, c] = t;
    let ab = geom::sub(b, a);
    let ac = geom::sub(c, a);
    let ap = geom::sub(p, a);
    let d1 = geom::dot(ab, ap);
    let d2 = geom::dot(ac, ap);
    let (w, weights) = if d1 <= 0.0 && d2 <= 0.0 {
        (geom::len(ap).powi(2), [1.0, 0.0, 0.0])
    } else {
        let bp = geom::sub(p, b);
        let d3 = geom::dot(ab, bp);
        let d4 = geom::dot(ac, bp);
        let cp = geom::sub(p, c);
        let d5 = geom::dot(ab, cp);
        let d6 = geom::dot(ac, cp);
        let vc = d1 * d4 - d3 * d2;
        let vb = d5 * d2 - d1 * d6;
        let va = d3 * d6 - d5 * d4;
        if d3 >= 0.0 && d4 <= d3 {
            (geom::len(bp).powi(2), [0.0, 1.0, 0.0])
        } else if vc <= 0.0 && d1 >= 0.0 && d3 <= 0.0 {
            let v = d1 / (d1 - d3);
            let q = geom::add(a, geom::scale(ab, v));
            (geom::len(geom::sub(p, q)).powi(2), [1.0 - v, v, 0.0])
        } else if d6 >= 0.0 && d5 <= d6 {
            (geom::len(cp).powi(2), [0.0, 0.0, 1.0])
        } else if vb <= 0.0 && d2 >= 0.0 && d6 <= 0.0 {
            let w2 = d2 / (d2 - d6);
            let q = geom::add(a, geom::scale(ac, w2));
            (geom::len(geom::sub(p, q)).powi(2), [1.0 - w2, 0.0, w2])
        } else if va <= 0.0 && (d4 - d3) >= 0.0 && (d5 - d6) >= 0.0 {
            let w2 = (d4 - d3) / ((d4 - d3) + (d5 - d6));
            let q = geom::add(b, geom::scale(geom::sub(c, b), w2));
            (geom::len(geom::sub(p, q)).powi(2), [0.0, 1.0 - w2, w2])
        } else {
            let denom = 1.0 / (va + vb + vc);
            let v = vb * denom;
            let w2 = vc * denom;
            let q = geom::add(a, geom::add(geom::scale(ab, v), geom::scale(ac, w2)));
            (geom::len(geom::sub(p, q)).powi(2), [1.0 - v - w2, v, w2])
        }
    };
    (w, weights)
}
