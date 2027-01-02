//! Each part of a car also has a mesh of its own on the finer levels, `?lod=<level>&<part>&mesh`, which the game draws
//! once the part moves or comes off. Its records are slices of the whole car's: the same buffers, and the triangles on
//! the part's bone. After a change to the whole car they are cut again, so a swapped wing stays itself when it breaks.

use std::collections::{BTreeMap, BTreeSet};

use super::compact::INDEX_LIMIT;
use super::geom;
use super::read::{self, words};
use super::swap::sphere_of;
use super::{CarFile, CarModel, Lod, Record};
use crate::{Error, Result};

/// The triangles of a mesh by material, as places in the vertex buffers.
type Shape = BTreeSet<(String, Vec<String>, [u32; 3])>;

/// A run of triangles on one bone inside a record of the whole car.
struct Run {
    record: usize,
    first: u32,
    count: u32,
    sphere: [f32; 4],
}

/// Cuts the parts' own meshes of `car` from its whole-car meshes again, where they no longer show the same triangles.
/// Returns the number of meshes written.
pub fn refresh_parts(car: &mut dyn CarFile) -> Result<usize> {
    let mut model = CarModel::read(&*car)?;
    let names = car.names();
    let mut out = Vec::new();
    let mut bounds: BTreeMap<String, Vec<[f32; 3]>> = BTreeMap::new();
    for level in 0..model.lods.len() {
        let prefix = model.lod(level)?.name.trim_end_matches("mesh").to_owned();
        let parts: Vec<(&String, &str)> = names
            .iter()
            .filter_map(|n| Some((n, n.strip_prefix(&prefix)?.strip_suffix("&mesh")?)))
            .collect();
        if parts.is_empty() {
            continue;
        }
        let mut runs = runs_of(&model, level)?;
        for (name, part) in parts {
            let Some(bone) = bone_of(&model, part) else {
                continue;
            };
            let (runs, points) = runs.remove(&bone).unwrap_or_default();
            let whole = model.lod(level)?;
            // The game keeps a mesh with no buffers for a part that is not drawn on a level.
            let mut lod = match words(&car.fragment(name, 0)?, 0, 3)?[2] {
                0 if runs.is_empty() => continue,
                0 => Lod {
                    name: name.clone(),
                    records: Vec::new(),
                    refs: whole.refs.last().cloned().into_iter().collect(),
                    decl: Vec::new(),
                    trail_node: 0,
                    names: Vec::new(),
                    parts: Vec::new(),
                    ranges: Vec::new(),
                    ..*whole
                },
                _ => read::read_lod(car, level, name)?,
            };
            let wanted = shape(
                &model,
                whole,
                runs.iter().map(|r| (&whole.records[r.record], r.first, r.count)),
            )?;
            // A mesh that was cut before can name indices that have moved since, which is no shape at all.
            let held = shape(&model, &lod, lod.records.iter().map(|r| (r, r.first, r.count)));
            if held.is_ok_and(|held| held == wanted) {
                continue;
            }
            cut(&mut model, level, &mut lod, &runs)?;
            bounds.entry(part.to_owned()).or_default().extend(points);
            out.push(lod);
        }
    }
    if out.is_empty() {
        return Ok(0);
    }
    model.write(car)?;
    for lod in &out {
        car.set_fragment(&lod.name, 0, super::write::encode_lod(lod))?;
    }
    for (part, points) in bounds {
        let name = format!("{}&{part}?model", model.stem);
        if !points.is_empty() && names.contains(&name) {
            let data = grown(car.fragment(&name, 0)?, &points)?;
            car.set_fragment(&name, 0, data)?;
        }
    }
    Ok(out.len())
}

/// The bone of the part called `part`. The game writes some of the names one letter short, such as `hal`.
fn bone_of(model: &CarModel, part: &str) -> Option<usize> {
    model.bone_named(part).or_else(|| {
        let mut near = (0..model.bones.len()).filter(|&b| {
            let name = &model.nodes[model.bones[b]].name;
            name.len() == part.len() + 1 && name.starts_with(part)
        });
        near.next().filter(|_| near.next().is_none())
    })
}

type Runs = BTreeMap<usize, (Vec<Run>, Vec<[f32; 3]>)>;

fn runs_of(model: &CarModel, level: usize) -> Result<Runs> {
    let mut out = Runs::new();
    for (record, r) in model.lod(level)?.records.iter().enumerate() {
        let tris = model.triangles(level, record)?;
        if tris.is_empty() {
            continue;
        }
        let verts = model.record_vertices(level, record)?;
        let bone = |t: &[u32; 3]| {
            let [a, b, c] = t.map(|v| verts[v as usize].bone);
            (t[0] != t[1] && t[1] != t[2] && t[0] != t[2] && a == b && b == c).then_some(a as usize)
        };
        let mut at = 0;
        while at < tris.len() {
            let on = bone(&tris[at]);
            let len = tris[at..].iter().take_while(|t| bone(t) == on).count();
            if let Some(on) = on {
                let points = || {
                    tris[at..at + len]
                        .iter()
                        .flatten()
                        .map(|&v| verts[v as usize].pos)
                };
                let (runs, all) = out.entry(on).or_default();
                runs.push(Run {
                    record,
                    first: r.first + 3 * at as u32,
                    count: 3 * len as u32,
                    sphere: sphere_of(points()),
                });
                all.extend(points());
            }
            at += len;
        }
    }
    Ok(out)
}

fn shape<'a>(
    model: &CarModel,
    lod: &Lod,
    draws: impl Iterator<Item = (&'a Record, u32, u32)>,
) -> Result<Shape> {
    let ib = model.index_buffer(lod)?;
    let stride = ib.head[1] as usize;
    let past = || Error::Format(format!("{}: a draw reads past the index buffer", lod.name));
    let mut out = Shape::new();
    for (r, first, count) in draws {
        let streams: Vec<String> = r.streams.iter().map(|&s| lod.refs[s].clone()).collect();
        let data = ib
            .data
            .get(first as usize * stride..(first as usize + count as usize) * stride)
            .ok_or_else(past)?;
        for t in data.chunks_exact(3 * stride) {
            let v: [u32; 3] = std::array::from_fn(|k| {
                let b = &t[k * stride..(k + 1) * stride];
                r.base
                    + match *b {
                        [a, b] => u16::from_le_bytes([a, b]) as u32,
                        [a, b, c, d] => u32::from_le_bytes([a, b, c, d]),
                        _ => 0,
                    }
            });
            if v[0] != v[1] && v[1] != v[2] && v[0] != v[2] {
                out.insert((r.name.clone(), streams.clone(), v));
            }
        }
    }
    Ok(out)
}

/// Gives `lod`, a part's own mesh, the `runs` of the whole car's `level` as its records.
fn cut(model: &mut CarModel, level: usize, lod: &mut Lod, runs: &[Run]) -> Result<()> {
    let empty = |lod: &Lod| Error::Format(format!("{}: the part's mesh has no records", lod.name));
    if runs.is_empty() {
        // A part that is gone draws one triangle with no area, as an emptied record of the whole car does.
        let mut r = lod.records.first().cloned().ok_or_else(|| empty(lod))?;
        r.first = model.append_indices(level, &[[0, 0, 0]])?;
        if r.first >= INDEX_LIMIT {
            return Err(Error::Format(format!("{}: the index buffer is full", lod.name)));
        }
        r.count = 3;
        r.sphere = [0.0; 4];
        lod.records = vec![r];
        return Ok(());
    }
    let whole = model.lod(level)?;
    let mut records = Vec::with_capacity(runs.len());
    for run in runs {
        let from = &whole.records[run.record];
        let name_at = name_at(&mut lod.names, &from.name);
        let mut streams = Vec::with_capacity(from.streams.len());
        // The streams of a record stand side by side, so a set the part does not have yet goes in as a whole.
        let set: Vec<&String> = from.streams.iter().map(|&s| &whole.refs[s]).collect();
        let held: Option<Vec<usize>> = set
            .iter()
            .map(|n| lod.refs.iter().position(|r| r == *n))
            .collect();
        match held {
            Some(held) => streams.extend(held),
            None => {
                for &s in &from.streams {
                    let at = lod.refs.len() - 1;
                    lod.refs.insert(at, whole.refs[s].clone());
                    lod.decl.push(whole.decl[s]);
                    streams.push(at);
                }
            }
        }
        records.push(Record {
            name: from.name.clone(),
            name_at,
            first: run.first,
            count: run.count,
            base: from.base,
            sphere: run.sphere,
            streams,
        });
    }
    lod.records = records;
    Ok(())
}

/// Where `name` is in a mesh's name table, which gets it at its end when it is new.
fn name_at(names: &mut Vec<u8>, name: &str) -> u32 {
    let mut at = 0;
    for held in names.split(|&b| b == 0) {
        if held == name.as_bytes() && at < names.len() {
            return at as u32;
        }
        at += held.len() + 1;
    }
    if names.last().is_some_and(|&b| b != 0) {
        names.push(0);
    }
    let at = names.len() as u32;
    names.extend(name.bytes().chain([0]));
    at
}

/// A part's `?model` with its sphere and box made large enough for `points`.
fn grown(mut model: Vec<u8>, points: &[[f32; 3]]) -> Result<Vec<u8>> {
    let held: Vec<f32> = words(&model, 0x10, 11)?.into_iter().map(f32::from_bits).collect();
    let centre = geom::to_f64([held[0], held[1], held[2]]);
    let mut radius = held[3];
    let mut ends: [f32; 6] = std::array::from_fn(|k| held[5 + k]);
    for p in points {
        radius = radius.max(geom::len(geom::sub(geom::to_f64(*p), centre)) as f32);
        for k in 0..3 {
            ends[k] = ends[k].min(p[k]);
            ends[3 + k] = ends[3 + k].max(p[k]);
        }
    }
    model[0x1c..0x20].copy_from_slice(&radius.to_le_bytes());
    for (k, v) in ends.iter().enumerate() {
        model[0x24 + 4 * k..0x28 + 4 * k].copy_from_slice(&v.to_le_bytes());
    }
    Ok(model)
}
