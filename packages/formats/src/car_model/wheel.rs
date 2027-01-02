//! A steering wheel made in the editor, put on a car in place of its own. The car keeps the materials it has for its
//! wheel, its screen and its rev lights, so the game still lights the lamps and draws the screen.

use std::collections::HashMap;

use super::geom;
use super::slots::{Slot, select};
use super::swap::{self, MAX_PIECE, Piece};
use super::{CarFile, CarModel, Vertex};
use crate::{Error, Result};

const MAGIC: &[u8; 4] = b"SWWH";
const MAX_LEVELS: u32 = 4;
const MAX_CORNERS: usize = 600_000;
/// How many times the triangles of the car's own wheel a level of the new one can have.
const ROOM: f64 = 1.5;

/// What a piece of a wheel is, in the order of the numbers in the file.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum Role {
    Body,
    LeftPaddle,
    RightPaddle,
    MixDial,
    TyreDial,
    Screen,
    Lights,
}

const ROLES: [Role; 7] = [
    Role::Body,
    Role::LeftPaddle,
    Role::RightPaddle,
    Role::MixDial,
    Role::TyreDial,
    Role::Screen,
    Role::Lights,
];

impl Role {
    fn bone(self) -> &'static str {
        match self {
            Role::LeftPaddle => "left_paddle",
            Role::RightPaddle => "right_paddle",
            Role::MixDial => "mix_dial",
            Role::TyreDial => "tyre_dial",
            Role::Body | Role::Screen | Role::Lights => "steering_wheel",
        }
    }

    /// Whether the game's material `name` is the one for this piece. Teams spell the names their own way, such as
    /// `digi_revs` and `steering weel`.
    fn wears(self, name: &str) -> bool {
        let name = name.to_ascii_lowercase().replace('_', " ");
        match self {
            Role::Screen => name == "lcd",
            Role::Lights => name.starts_with("digi revs"),
            _ => name.starts_with("steering w"),
        }
    }
}

struct Part {
    role: Role,
    /// Position and normal in the car's space, then the place on the sheet.
    verts: Vec<[f32; 8]>,
    tris: Vec<[u32; 3]>,
}

/// A steering wheel: its pieces per detail level, finest first.
pub struct WheelModel {
    levels: Vec<Vec<Part>>,
}

impl WheelModel {
    /// Reads a wheel file: `SWWH`, the version 1 and the level count as u32s. Each level is its piece count and its
    /// pieces. A piece is its role, its vertex count and its index count, then per vertex eight little-endian f32s
    /// (position, normal, place on the sheet) and the indices as u32s.
    pub fn parse(data: &[u8]) -> Result<Self> {
        let bad = |what: &str| Error::Format(format!("the steering wheel file {what}"));
        let mut rest = data;
        let mut take = |n: usize| {
            let (head, tail) = rest.split_at_checked(n).ok_or_else(|| bad("ends too soon"))?;
            rest = tail;
            Ok::<&[u8], Error>(head)
        };
        let word = |b: &[u8]| u32::from_le_bytes([b[0], b[1], b[2], b[3]]);
        if take(4)? != MAGIC || word(take(4)?) != 1 {
            return Err(bad("is not a version 1 wheel"));
        }
        let count = word(take(4)?);
        if !(1..=MAX_LEVELS).contains(&count) {
            return Err(bad(&format!("has {count} detail levels")));
        }
        let mut levels = Vec::new();
        for _ in 0..count {
            let pieces = word(take(4)?) as usize;
            if !(1..=ROLES.len()).contains(&pieces) {
                return Err(bad(&format!("has a level of {pieces} pieces")));
            }
            let mut level: Vec<Part> = Vec::new();
            for _ in 0..pieces {
                let head = take(12)?;
                let (role, verts, corners) =
                    (word(head), word(&head[4..]) as usize, word(&head[8..]) as usize);
                let role = *ROLES
                    .get(role as usize)
                    .ok_or_else(|| bad(&format!("has a piece of an unknown kind, {role}")))?;
                if level.iter().any(|p| p.role == role) {
                    return Err(bad("has two pieces of one kind on a level"));
                }
                if verts > MAX_CORNERS || corners > MAX_CORNERS || !corners.is_multiple_of(3) {
                    return Err(bad(&format!(
                        "has a piece of {verts} vertices and {corners} indices"
                    )));
                }
                let verts: Vec<[f32; 8]> = take(verts * 32)?
                    .chunks_exact(32)
                    .map(|v| std::array::from_fn(|k| f32::from_bits(word(&v[4 * k..]))))
                    .collect();
                if verts.iter().flatten().any(|x| !x.is_finite() || x.abs() > 100.0) {
                    return Err(bad("holds a number that is not a place on a car"));
                }
                let tris: Vec<[u32; 3]> = take(corners * 4)?
                    .chunks_exact(12)
                    .map(|t| std::array::from_fn(|k| word(&t[4 * k..])))
                    .collect();
                if tris.iter().flatten().any(|&i| i as usize >= verts.len()) {
                    return Err(bad("has a triangle on a vertex it does not hold"));
                }
                level.push(Part { role, verts, tris });
            }
            if !level.iter().any(|p| p.role == Role::Body && !p.tris.is_empty()) {
                return Err(bad("has a level without a body"));
            }
            levels.push(level);
        }
        if !rest.is_empty() {
            return Err(bad(&format!("has {} bytes after its end", rest.len())));
        }
        Ok(Self { levels })
    }

    /// The finest level a car level can take whose own wheel has `stock` triangles.
    fn level_for(&self, stock: usize) -> &[Part] {
        let tris = |l: &[Part]| l.iter().map(|p| p.tris.len()).sum::<usize>();
        self.levels
            .iter()
            .find(|l| tris(l) as f64 <= stock as f64 * ROOM)
            .or(self.levels.last())
            .map_or(&[], Vec::as_slice)
    }
}

/// How many of `tris` face the way their normals point, less the ones that face away.
fn facing<'a>(tris: impl Iterator<Item = [&'a [f32]; 3]>) -> i64 {
    let v = |p: &[f32], at: usize| geom::to_f64([p[at], p[at + 1], p[at + 2]]);
    tris.map(|[a, b, c]| {
        let n = geom::cross(geom::sub(v(b, 0), v(a, 0)), geom::sub(v(c, 0), v(a, 0)));
        geom::dot(n, v(a, 3)).partial_cmp(&0.0).map_or(0, |o| o as i64)
    })
    .sum()
}

/// Takes the steering wheel, its paddles and its dials off `target` on every level, and puts `wheel` on. Returns the
/// number of triangles put on level 0. On an error nothing is written.
pub fn fit_wheel(target: &mut dyn CarFile, wheel: &WheelModel) -> Result<usize> {
    let mut model = CarModel::read(&*target)?;
    let mut added = 0;
    for level in 0..model.lods.len() {
        let sel = select(&model, level, Slot::SteeringWheel)?;
        if sel.tris.is_empty() {
            if level == 0 {
                return Err(Error::Format(format!(
                    "{}: the car has no steering wheel",
                    model.stem
                )));
            }
            continue;
        }
        let record_of = |role: Role| {
            let on_wheel = sel.tris.iter().map(|t| t.record);
            let records = &model.lods[level].records;
            on_wheel
                .chain(0..records.len())
                .find(|&r| role.wears(&records[r].name))
        };
        let slots = ROLES.map(record_of);
        if level == 0
            && [Role::Body, Role::Screen, Role::Lights]
                .iter()
                .any(|&r| slots[r as usize].is_none())
        {
            return Err(Error::Format(format!(
                "{}: the car's wheel has no material for a body, a screen and rev lights",
                model.stem
            )));
        }
        let Some(body) = slots[Role::Body as usize] else {
            // A car seen from afar, whose wheel is drawn in a material shared with its bodywork, keeps its own.
            continue;
        };
        let stock = model.record_vertices(level, body)?;
        let flat: Vec<[f32; 6]> = stock
            .iter()
            .map(|v| {
                [
                    v.pos[0],
                    v.pos[1],
                    v.pos[2],
                    v.normal[0],
                    v.normal[1],
                    v.normal[2],
                ]
            })
            .collect();
        let on_body = sel.tris.iter().filter(|t| t.record == body);
        let own = facing(on_body.map(|t| t.corners.map(|v| &flat[v as usize][..])));
        let pieces = wheel.level_for(sel.tris.len());
        let new = facing(
            pieces
                .iter()
                .flat_map(|p| p.tris.iter().map(|t| t.map(|v| &p.verts[v as usize][..]))),
        );
        let turned = own * new < 0;
        swap::remove_tris(&mut model, level, &sel)?;
        for part in pieces {
            // From afar the game's own cars leave out the screen and the lights as well.
            let Some(record) = slots[part.role as usize] else {
                continue;
            };
            let n = put(&mut model, level, record, part, turned)?;
            if level == 0 {
                added += n;
            }
        }
    }
    model.refresh_bounds()?;
    model.write(target)?;
    Ok(added)
}

fn put(model: &mut CarModel, level: usize, record: usize, part: &Part, turned: bool) -> Result<usize> {
    let bone = model
        .bone_named(part.role.bone())
        .or_else(|| model.bone_named(Role::Body.bone()))
        .ok_or_else(|| Error::Format(format!("{}: the car has no steering wheel bone", model.stem)))?;
    let node = model.bones[bone];
    let place = geom::world(&model.nodes, node)?;
    let back = geom::transpose(geom::world_rotation(&model.nodes, node)?);
    let (name, name_at, streams) = {
        let r = &model.lod(level)?.records[record];
        (r.name.clone(), r.name_at, r.streams.clone())
    };
    let extra = model
        .record_vertices(level, record)?
        .first()
        .map_or([0; 3], |v| v.extra);
    let mut verts = Vec::with_capacity(part.verts.len());
    for v in &part.verts {
        let normal = geom::normalized(geom::mulv(back, geom::to_f64([v[3], v[4], v[5]])));
        // The wheel's normal map is flat, so any direction along the surface does.
        let side = if normal[0].abs() < 0.9 {
            [1.0, 0.0, 0.0]
        } else {
            [0.0, 1.0, 0.0]
        };
        let along = geom::normalized(geom::cross(normal, side));
        let uv = [v[6], v[7], v[6], v[7]];
        verts.push(Vertex {
            pos: place.invert(geom::to_f64([v[0], v[1], v[2]]))?.map(|x| x as f32),
            normal: normal.map(|x| x as f32),
            tangent: [along[0] as f32, along[1] as f32, along[2] as f32, 1.0],
            uv,
            uv1: uv,
            bone: bone as u16,
            extra,
        });
    }
    let mut added = 0;
    let mut piece = Piece::default();
    let mut known: HashMap<[u32; 8], u32> = HashMap::new();
    for t in &part.tris {
        if piece.verts.len() + 3 > MAX_PIECE {
            swap::flush(model, level, &name, name_at, &streams, &mut piece, &mut added)?;
            known.clear();
        }
        let mut tri = t.map(|v| {
            *known
                .entry(part.verts[v as usize].map(f32::to_bits))
                .or_insert_with(|| {
                    piece.verts.push(verts[v as usize]);
                    piece.verts.len() as u32 - 1
                })
        });
        if turned {
            tri.swap(1, 2);
        }
        piece.tris.push(tri);
    }
    swap::flush(model, level, &name, name_at, &streams, &mut piece, &mut added)?;
    Ok(added)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn file(role: u32, corners: [u32; 3]) -> Vec<u8> {
        let mut out = b"SWWH".to_vec();
        for w in [1, 1, 1, role, 3, 3] {
            out.extend(u32::to_le_bytes(w));
        }
        for v in [[0.0f32, 0.0], [1.0, 0.0], [0.0, 1.0]] {
            for x in [v[0], v[1], 0.0, 0.0, 0.0, 1.0, v[0], v[1]] {
                out.extend(x.to_le_bytes());
            }
        }
        out.extend(corners.iter().flat_map(|c| c.to_le_bytes()));
        out
    }

    #[test]
    fn a_wheel_file_is_read_and_a_damaged_one_refused() {
        let good = file(0, [0, 1, 2]);
        let wheel = WheelModel::parse(&good).unwrap();
        assert_eq!(wheel.levels[0][0].verts[1][..2], [1.0, 0.0]);
        for end in 0..good.len() {
            assert!(WheelModel::parse(&good[..end]).is_err(), "cut at {end}");
        }
        let mut long = good.clone();
        long.push(0);
        let mut huge = good.clone();
        huge[20..24].copy_from_slice(&u32::MAX.to_le_bytes());
        let mut nan = good;
        nan[28..32].copy_from_slice(&f32::NAN.to_le_bytes());
        for bad in [
            long,
            huge,
            nan,
            file(0, [0, 1, 3]),
            file(7, [0, 1, 2]),
            file(5, [0, 1, 2]),
        ] {
            assert!(WheelModel::parse(&bad).is_err());
        }
    }

    #[test]
    fn every_team_s_spelling_of_the_wheel_s_materials_is_known() {
        for name in ["steering wheel", "steering_wheel", "steering weel"] {
            assert!(Role::Body.wears(name) && Role::TyreDial.wears(name) && !Role::Screen.wears(name));
        }
        assert!(
            Role::Lights.wears("digi_revs") && Role::Lights.wears("digi revs") && Role::Screen.wears("lcd")
        );
        assert!(!Role::Body.wears("carbon_tile_4"));
    }
}
