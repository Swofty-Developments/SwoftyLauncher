//! Every swap appends the triangles it keeps to the car's index buffer, so after a few parts most of the buffer is
//! triangles nothing draws any more. The game reads a draw's first index from a field of 22 bits: a draw past it takes
//! its triangles from the wrong place, and the car flies apart.

use std::collections::{BTreeMap, BTreeSet};

use super::{CarFile, CarModel};
use crate::{Error, Result};

/// The first index a draw can not start at.
pub const INDEX_LIMIT: u32 = 1 << 22;

/// The number of indices each index buffer of the car's model holds, by resource name.
pub fn index_counts(car: &dyn CarFile) -> Result<BTreeMap<String, u32>> {
    let model = CarModel::read(car)?;
    Ok(index_buffers(&model)
        .into_iter()
        .filter_map(|name| Some((name.clone(), model.buffers.get(&name)?.head[2])))
        .collect())
}

fn index_buffers(model: &CarModel) -> BTreeSet<String> {
    model.lods.iter().filter_map(|l| l.refs.last().cloned()).collect()
}

/// Takes the triangles nothing draws out of the part of each index buffer past its `stock` count. Meshes outside the
/// model can use the stock part, so that stays as it is. A car with a draw past [`INDEX_LIMIT`] even so is an error,
/// and then nothing is written. Returns the number of indices taken out.
pub fn compact(car: &mut dyn CarFile, stock: &BTreeMap<String, u32>) -> Result<usize> {
    let mut model = CarModel::read(&*car)?;
    let mut freed = 0;
    for name in index_buffers(&model) {
        freed += compact_buffer(&mut model, &name, stock.get(&name).copied().unwrap_or(0))?;
    }
    let past = |first: u32| first >= INDEX_LIMIT;
    if model
        .lods
        .iter()
        .any(|l| l.records.iter().any(|r| past(r.first)) || l.ranges.iter().any(|r| past(r.first)))
    {
        return Err(Error::Format(
            "with this part the car has more triangles than the game can draw".into(),
        ));
    }
    if freed > 0 {
        model.write(car)?;
    }
    Ok(freed)
}

fn compact_buffer(model: &mut CarModel, name: &str, stock: u32) -> Result<usize> {
    let missing = || Error::Format(format!("{name}: the index buffer is not loaded"));
    let buf = model.buffers.get_mut(name).ok_or_else(missing)?;
    let (stride, count) = (buf.head[1] as usize, buf.head[2]);
    let uses = |l: &super::Lod| l.refs.last().is_some_and(|r| r == name);
    let mut live: Vec<(u32, u32)> = model
        .lods
        .iter()
        .filter(|l| uses(l))
        .flat_map(|l| {
            let records = l.records.iter().map(|r| (r.first, r.count));
            records.chain(l.ranges.iter().map(|r| (r.first, r.count)))
        })
        .filter(|&(first, count)| count > 0 && first >= stock)
        .map(|(first, count)| (first, first.saturating_add(count)))
        .collect();
    live.sort_unstable();
    // Each run as it is now, and where it goes.
    let mut runs: Vec<(u32, u32, u32)> = Vec::new();
    let mut at = stock;
    for (first, end) in live {
        match runs.last_mut() {
            Some((_, last, _)) if first <= *last => {
                at += end.saturating_sub(*last);
                *last = end.max(*last);
            }
            _ => {
                runs.push((first, end, at));
                at += end - first;
            }
        }
    }
    if at >= count {
        return Ok(0);
    }
    let bytes = |from: u32, to: u32| from as usize * stride..to as usize * stride;
    let mut data = Vec::with_capacity(at as usize * stride);
    for (from, to) in std::iter::once((0, stock)).chain(runs.iter().map(|&(from, to, _)| (from, to))) {
        let run = buf
            .data
            .get(bytes(from, to))
            .ok_or_else(|| Error::Format(format!("{name}: a draw reads past the index buffer")))?;
        data.extend_from_slice(run);
    }
    buf.data = data;
    buf.head[2] = at;
    buf.dirty = true;
    let moved = |first: u32| match runs.partition_point(|r| r.0 <= first).checked_sub(1) {
        Some(i) if first >= stock && first < runs[i].1 => runs[i].2 + (first - runs[i].0),
        _ => first.min(at),
    };
    for l in model.lods.iter_mut().filter(|l| uses(l)) {
        for r in &mut l.records {
            r.first = moved(r.first);
        }
        for r in &mut l.ranges {
            r.first = moved(r.first);
        }
        l.dirty = true;
    }
    Ok((count - at) as usize)
}
