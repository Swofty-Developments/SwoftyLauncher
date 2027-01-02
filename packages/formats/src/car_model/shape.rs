//! `car.shape`: a recipe of deformations applied to a car's body on every detail level. The triangles a step reaches
//! are rebuilt with new vertices, so the vertices that other slots use are never moved.

use std::collections::{BTreeMap, BTreeSet, HashMap};

use super::CarModel;
use super::deform::{self, Prepared, Reach, Step};
use super::geom::{self, Affine, M3};
use super::slots::{self, Found, Selection, Slot, Tri};
use super::swap::{self, MAX_PIECE, Piece};
use super::{CarFile, Vertex};
use crate::Result;

/// The steps that reach each triangle, by (record, triangle index), in recipe order.
type Members = BTreeMap<(usize, usize), Vec<usize>>;

fn degenerate(c: [u32; 3]) -> bool {
    c[0] == c[1] || c[1] == c[2] || c[0] == c[2]
}

/// The triangles of a level that the steering wheel's slot takes: kept out of `Reach::Everything`.
fn steering_wheel(model: &CarModel, level: usize) -> Result<BTreeSet<(usize, usize)>> {
    // A car without steering wheel triangles on level 0 has none to keep out.
    let sel = slots::select_with(model, level, Slot::SteeringWheel, false).unwrap_or(Selection {
        found: Found::Bones,
        tris: Vec::new(),
    });
    Ok(sel.tris.iter().map(|t| (t.record, t.index)).collect())
}

/// Which steps reach which triangles of `level`, all read from the car before any of it changes.
fn members(model: &CarModel, level: usize, steps: &[Step], chassis: &HashMap<Slot, bool>) -> Result<Members> {
    let mut out: Members = BTreeMap::new();
    let mut steering: Option<BTreeSet<(usize, usize)>> = None;
    for (i, st) in steps.iter().enumerate() {
        let reached: BTreeSet<(usize, usize)> = match &st.reach {
            Reach::Slots(list) => {
                let mut set = BTreeSet::new();
                for slot in list {
                    let sel = slots::select_with(model, level, *slot, chassis[slot])?;
                    set.extend(sel.tris.iter().map(|t| (t.record, t.index)));
                }
                set
            }
            Reach::Everything => {
                let keep_out = match &steering {
                    Some(set) => set.clone(),
                    None => steering_wheel(model, level)?,
                };
                let mut set = BTreeSet::new();
                for record in 0..model.lod(level)?.records.len() {
                    for (index, c) in model.triangles(level, record)?.into_iter().enumerate() {
                        if !degenerate(c) && !keep_out.contains(&(record, index)) {
                            set.insert((record, index));
                        }
                    }
                }
                steering = Some(keep_out);
                set
            }
        };
        for key in reached {
            out.entry(key).or_default().push(i);
        }
    }
    Ok(out)
}

/// The vertex `v` moved by the steps that reach its triangle. Its place, normal and tangent are carried to the world and
/// back through its bone's frame.
fn moved(v: &Vertex, frame: &(Affine, M3), steps: &[&Prepared]) -> Result<Vertex> {
    let (place, turn) = frame;
    let back = geom::transpose(*turn);
    let r = place.apply(geom::to_f64(v.pos));
    let n = geom::normalized(geom::mulv(*turn, geom::to_f64(v.normal)));
    let t = geom::mulv(
        *turn,
        [v.tangent[0] as f64, v.tangent[1] as f64, v.tangent[2] as f64],
    );
    let (p, n2, t2) = deform::frame(steps, r, n, geom::normalized(t));
    let local = place.invert(p)?;
    let n_local = geom::normalized(geom::mulv(back, n2));
    let t_local = geom::normalized(geom::mulv(back, t2));
    let mut out = *v;
    out.pos = local.map(|x| x as f32);
    out.normal = n_local.map(|x| x as f32);
    out.tangent = [
        t_local[0] as f32,
        t_local[1] as f32,
        t_local[2] as f32,
        v.tangent[3],
    ];
    Ok(out)
}

fn reshape_level(
    model: &mut CarModel,
    level: usize,
    found: &Members,
    prepared: &[Prepared],
) -> Result<usize> {
    let records = model.lod(level)?.records.len();
    let mut pieces: Vec<(usize, Piece)> = Vec::new();
    let mut sel: Vec<Tri> = Vec::new();
    for record in 0..records {
        let mine: Vec<(usize, &Vec<usize>)> = found
            .range((record, 0)..=(record, usize::MAX))
            .map(|(&(_, index), steps)| (index, steps))
            .collect();
        if mine.is_empty() {
            continue;
        }
        let verts = model.record_vertices(level, record)?;
        let tris = model.triangles(level, record)?;
        let mut frames: HashMap<u16, (Affine, M3)> = HashMap::new();
        for v in &verts {
            if let std::collections::hash_map::Entry::Vacant(e) = frames.entry(v.bone) {
                let node = *model.bones.get(v.bone as usize).ok_or_else(|| {
                    crate::Error::Format(format!("{}: a body vertex is on bone {}", model.stem, v.bone))
                })?;
                e.insert((
                    geom::world(&model.nodes, node)?,
                    geom::world_rotation(&model.nodes, node)?,
                ));
            }
        }
        let mut piece = Piece::default();
        let mut known: HashMap<(u32, Vec<usize>), u32> = HashMap::new();
        for (index, steps) in mine {
            let corners = tris[index];
            let live: Vec<&Prepared> = steps.iter().map(|&i| &prepared[i]).collect();
            if piece.verts.len() + 3 > MAX_PIECE {
                pieces.push((record, std::mem::take(&mut piece)));
                known.clear();
            }
            let mut tri = [0u32; 3];
            for (k, &c) in corners.iter().enumerate() {
                let key = (c, steps.clone());
                tri[k] = match known.get(&key) {
                    Some(&at) => at,
                    None => {
                        let v = moved(&verts[c as usize], &frames[&verts[c as usize].bone], &live)?;
                        piece.verts.push(v);
                        let at = piece.verts.len() as u32 - 1;
                        known.insert(key, at);
                        at
                    }
                };
            }
            piece.tris.push(tri);
            sel.push(Tri {
                record,
                index,
                corners,
            });
        }
        if !piece.tris.is_empty() {
            pieces.push((record, piece));
        }
    }
    if sel.is_empty() {
        return Ok(0);
    }
    let done = sel.len();
    swap::remove_tris(
        model,
        level,
        &Selection {
            found: Found::Bones,
            tris: sel,
        },
    )?;
    let mut added = 0;
    for (record, mut piece) in pieces {
        let (name, name_at, streams) = {
            let r = &model.lod(level)?.records[record];
            (r.name.clone(), r.name_at, r.streams.clone())
        };
        swap::flush(model, level, &name, name_at, &streams, &mut piece, &mut added)?;
    }
    Ok(done)
}

/// Applies `steps` to the body of the car `target` on every detail level and writes it back. Returns the number of
/// triangles reshaped. Nothing is written when a step fails.
pub fn reshape(target: &mut dyn CarFile, steps: &[Step]) -> Result<usize> {
    if steps.is_empty() {
        return Ok(0);
    }
    let mut model = CarModel::read(&*target)?;
    let mut chassis = HashMap::new();
    for st in steps {
        if let Reach::Slots(list) = &st.reach {
            for slot in list {
                if !chassis.contains_key(slot) {
                    chassis.insert(*slot, slots::chassis_rule(&model, *slot)?);
                }
            }
        }
    }
    let prepared: Vec<Prepared> = steps.iter().map(deform::prepare).collect();
    let mut all = Vec::with_capacity(model.lods.len());
    for level in 0..model.lods.len() {
        all.push(members(&model, level, steps, &chassis)?);
    }
    let mut changed = 0;
    for (level, found) in all.iter().enumerate() {
        changed += reshape_level(&mut model, level, found, &prepared)?;
    }
    if changed > 0 {
        model.refresh_bounds()?;
    }
    model.write(target)?;
    Ok(changed)
}
