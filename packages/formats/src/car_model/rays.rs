//! The level 1 ray tracing tables. A part owns a run of ranges, and a range names a record and the triangles of its
//! index buffer that the ray tracer reads. Both tables are kept in step with the records when a level changes.

use super::{Lod, RayPart, RayRange};
use crate::{Error, Result};

/// A range's index in its level and its surviving span: the kept position of its first triangle and how many survive.
pub(crate) type Span = (usize, Option<(usize, usize)>);

/// For each range of `record`, the kept triangles it still holds. Each entry is the range's index in the level and,
/// when any triangle survives, the kept position of its first triangle and how many survive. `old_first` is the
/// record's first index before the change, and `kept_pos` gives, for each old triangle, its position among the kept
/// triangles or `None` when it is gone.
pub(crate) fn spans(
    lod: &Lod,
    record: usize,
    old_first: u32,
    kept_pos: &[Option<usize>],
) -> Result<Vec<Span>> {
    let mut out = Vec::new();
    for (ri, r) in lod.ranges.iter().enumerate() {
        if r.record as usize != record {
            continue;
        }
        let rel = r
            .first
            .checked_sub(old_first)
            .filter(|x| x % 3 == 0)
            .ok_or_else(|| Error::Format(format!("range {ri} does not start on a triangle of its record")))?;
        let t0 = (rel / 3) as usize;
        let t1 = t0 + (r.count / 3) as usize;
        let window = kept_pos
            .get(t0..t1)
            .ok_or_else(|| Error::Format(format!("range {ri} runs past its record")))?;
        let pos: Vec<usize> = window.iter().flatten().copied().collect();
        let span = match (pos.first(), pos.last()) {
            (Some(&a), Some(&b)) => {
                if b + 1 - a != pos.len() {
                    return Err(Error::Format(format!("range {ri} lost triangles in the middle")));
                }
                Some((a, pos.len()))
            }
            _ => None,
        };
        out.push((ri, span));
    }
    Ok(out)
}

/// Gives record `record`, whose triangles start at index `first` and take `count` indices, one ray range under the
/// part of bone `bone`. The range goes after the part's last range. When the bone has no part, a new part copies
/// the transform and tail of the closest one and owns only this range. A level without ray tables gets none.
pub(crate) fn add_range(lod: &mut Lod, record: usize, first: u32, count: u32, bone: u32) {
    if lod.parts.is_empty() {
        return;
    }
    let range = RayRange {
        flag: 1,
        record: record as u32,
        first,
        count,
    };
    match lod.parts.iter().position(|p| p.words[2] == bone) {
        Some(p) => {
            let at = (lod.parts[p].words[3] + lod.parts[p].words[4]) as usize;
            lod.ranges.insert(at, range);
            lod.parts[p].words[4] += 1;
        }
        None => {
            let closest = lod
                .parts
                .iter()
                .min_by_key(|p| (p.words[2] as i64 - bone as i64).abs())
                .cloned()
                .expect("a level with parts has one closest");
            let at = lod.ranges.len() as u32;
            lod.ranges.push(range);
            lod.parts.push(RayPart {
                transform: closest.transform,
                words: [closest.words[0], closest.words[1], bone, at, 1],
                tail: closest.tail,
            });
        }
    }
    renumber(&mut lod.parts);
}

/// Sets each part's first range from the counts before it, so that the parts own the ranges in order.
fn renumber(parts: &mut [RayPart]) {
    let mut next = 0;
    for p in parts {
        p.words[3] = next;
        next += p.words[4];
    }
}
