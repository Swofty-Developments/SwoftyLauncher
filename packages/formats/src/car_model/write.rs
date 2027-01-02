use std::collections::BTreeSet;

use super::codec::{self, POSITION};
use super::read::{MESH_HEADER, PART_LEN, RANGE_LEN, RECORD_LEN};
use super::{CarFile, CarModel, Lod, Vertex};
use crate::{Error, Result};

/// The bytes of a level's mesh resource, rebuilt from its records and tables. A level that was read and not
/// changed gives back the bytes it was read from.
pub fn encode_lod(lod: &Lod) -> Vec<u8> {
    let n = lod.records.len();
    let vbn = lod.refs.len() - 1;
    let pool: Vec<u8> = lod.refs.iter().flat_map(|s| s.bytes().chain([0])).collect();
    let vb_pool: usize = lod.refs[..vbn].iter().map(|s| s.len() + 1).sum();
    let trail: Vec<u8> = (0..n)
        .flat_map(|i| [lod.trail_node, i as u32])
        .flat_map(u32::to_le_bytes)
        .collect();
    let decl: Vec<u8> = lod.decl.iter().flatten().flat_map(|w| w.to_le_bytes()).collect();
    let tail: Vec<u8> = (0..vbn)
        .flat_map(|k| [1u32, k as u32])
        .flat_map(u32::to_le_bytes)
        .collect();
    let a = lod.parts.len() as u32;
    let b = lod.ranges.len() as u32;
    let lists = a as usize * PART_LEN + b as usize * RANGE_LEN;
    let o_pool = (n * RECORD_LEN + lists) as u32;
    let o_names = o_pool + pool.len() as u32;
    let o_trail = o_names + lod.names.len() as u32;
    let o_decl = o_trail + trail.len() as u32;
    let o_tail = o_decl + decl.len() as u32;
    let header: [u32; 19] = [
        n as u32,
        vbn as u32,
        1,
        n as u32,
        n as u32,
        o_pool,
        o_pool + vb_pool as u32,
        o_names,
        o_trail,
        lod.decl.len() as u32,
        o_decl,
        o_tail,
        a,
        (n * RECORD_LEN) as u32,
        b,
        (n * RECORD_LEN) as u32 + a * PART_LEN as u32,
        0,
        0,
        lod.level as u32,
    ];
    let mut out = Vec::with_capacity(o_tail as usize + tail.len() + MESH_HEADER);
    out.extend(header.iter().flat_map(|w| w.to_le_bytes()));
    for (i, r) in lod.records.iter().enumerate() {
        let mut w = [0u32; 22];
        w[0] = r.streams.len() as u32;
        w[1] = 4;
        w[2] = 2;
        w[3] = r.first;
        w[4] = r.count;
        w[5] = r.base;
        for (k, s) in r.sphere.iter().enumerate() {
            w[6 + k] = s.to_bits();
        }
        w[10] = 8 * i as u32;
        w[11] = 1;
        w[12] = r.name_at;
        for (k, &s) in r.streams.iter().enumerate() {
            w[14 + k] = s as u32;
        }
        out.extend(w.iter().flat_map(|x| x.to_le_bytes()));
    }
    for p in &lod.parts {
        out.extend_from_slice(&p.transform);
        out.extend(p.words.iter().flat_map(|w| w.to_le_bytes()));
        out.extend_from_slice(&p.tail);
    }
    for r in &lod.ranges {
        out.extend(
            [r.flag, r.record, r.first, r.count]
                .iter()
                .flat_map(|w| w.to_le_bytes()),
        );
    }
    out.extend_from_slice(&pool);
    out.extend_from_slice(&lod.names);
    out.extend_from_slice(&trail);
    out.extend_from_slice(&decl);
    out.extend_from_slice(&tail);
    out
}

impl CarModel {
    /// Appends `verts` to each stream in `streams` of `level` and returns the index of the first new vertex. The
    /// streams must all hold the same number of vertices, so that one base serves every stream of the record.
    pub(crate) fn append_vertices(
        &mut self,
        level: usize,
        streams: &[usize],
        verts: &[Vertex],
    ) -> Result<u32> {
        if verts.is_empty() {
            return Ok(0);
        }
        let lod = self.lod(level)?;
        let picked: Vec<(String, u32, u32)> = streams
            .iter()
            .map(|&k| {
                lod.refs
                    .get(k)
                    .zip(lod.decl.get(k))
                    .map(|(name, d)| (name.clone(), d[2], d[3]))
                    .ok_or_else(|| Error::Format(format!("{}: level {level} has no stream {k}", self.stem)))
            })
            .collect::<Result<_>>()?;
        if picked.is_empty() {
            return Err(Error::Format(format!(
                "{}: a record needs at least one stream",
                self.stem
            )));
        }
        let mut base = None;
        for (name, usage, index) in &picked {
            let buf = self
                .buffers
                .get_mut(name)
                .ok_or_else(|| Error::Format(format!("{name}: the vertex stream is not loaded")))?;
            let stride = buf.head[1] as usize;
            let count = buf.head[2];
            match base {
                None => base = Some(count),
                Some(b) if b != count => {
                    return Err(Error::Format(format!(
                        "{name}: its count {count} differs from the other streams of the record ({b})"
                    )));
                }
                Some(_) => {}
            }
            let mut bytes = Vec::with_capacity(verts.len() * stride);
            for v in verts {
                codec::encode(&mut bytes, *usage, *index, stride, v)?;
            }
            buf.data.extend_from_slice(&bytes);
            buf.head[2] = count + verts.len() as u32;
            buf.dirty = true;
        }
        Ok(base.unwrap_or(0))
    }

    /// Appends `tris` to the index buffer and returns the index of the first new index.
    pub(crate) fn append_indices(&mut self, level: usize, tris: &[[u32; 3]]) -> Result<u32> {
        let lod = self.lod(level)?;
        let name = lod
            .refs
            .last()
            .cloned()
            .ok_or_else(|| Error::Format(format!("{}: level {level} has no index buffer", self.stem)))?;
        let buf = self
            .buffers
            .get_mut(&name)
            .ok_or_else(|| Error::Format(format!("{name}: the index buffer is not loaded")))?;
        let first = buf.head[2];
        let wide = buf.head[1] == 4;
        for t in tris {
            for &v in t {
                if wide {
                    buf.data.extend_from_slice(&v.to_le_bytes());
                } else {
                    let small = u16::try_from(v)
                        .map_err(|_| Error::Format(format!("{name}: index {v} does not fit 16 bits")))?;
                    buf.data.extend_from_slice(&small.to_le_bytes());
                }
            }
        }
        buf.head[2] += 3 * tris.len() as u32;
        buf.dirty = true;
        Ok(first)
    }

    /// Sets the box and sphere of the model to the stored positions of every vertex stream, at the places
    /// `?model` keeps them: the sphere at 0x10 and the box at 0x24.
    pub(crate) fn refresh_bounds(&mut self) -> Result<()> {
        let mut streams = BTreeSet::new();
        for lod in &self.lods {
            for (k, name) in lod.refs.iter().enumerate().take(lod.refs.len() - 1) {
                if lod.decl.get(k).is_some_and(|d| d[2] == POSITION) {
                    streams.insert(name.clone());
                }
            }
        }
        let mut points: Vec<[f32; 3]> = Vec::new();
        for name in &streams {
            let buf = self
                .buffers
                .get(name)
                .ok_or_else(|| Error::Format(format!("{name}: the position stream is not loaded")))?;
            let stride = buf.head[1] as usize;
            for chunk in buf.data.chunks_exact(stride) {
                let mut v = Vertex::default();
                codec::decode(&mut v, POSITION, 0, stride, chunk)?;
                points.push(v.pos);
            }
        }
        let Some(first) = points.first().copied() else {
            return Ok(());
        };
        let mut lo = first;
        let mut hi = first;
        for p in &points {
            for (k, &v) in p.iter().enumerate() {
                lo[k] = lo[k].min(v);
                hi[k] = hi[k].max(v);
            }
        }
        let centre: [f32; 3] = std::array::from_fn(|k| (lo[k] + hi[k]) / 2.0);
        let radius = points
            .iter()
            .map(|p| {
                let d = [p[0] - centre[0], p[1] - centre[1], p[2] - centre[2]];
                (d[0] * d[0] + d[1] * d[1] + d[2] * d[2]).sqrt()
            })
            .fold(0.0f32, f32::max);
        put_f32s(&mut self.model, 0x10, &[centre[0], centre[1], centre[2], radius])?;
        put_f32s(&mut self.model, 0x24, &[lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]])?;
        self.model_dirty = true;
        Ok(())
    }

    /// Writes every changed resource of the car back into `car`. Resources that did not change are not touched. A
    /// ray tracing table that fails `check_rays` is an error, and then nothing is written.
    pub fn write(&self, car: &mut dyn CarFile) -> Result<()> {
        self.check_rays()?;
        for (name, buf) in &self.buffers {
            if !buf.dirty {
                continue;
            }
            let head: Vec<u8> = buf.head.iter().flat_map(|w| w.to_le_bytes()).collect();
            car.set_fragment(name, 0, head)?;
            car.set_fragment(name, 1, buf.data.clone())?;
        }
        for lod in &self.lods {
            if lod.dirty {
                car.set_fragment(&lod.name, 0, encode_lod(lod))?;
            }
        }
        if self.model_dirty {
            car.set_fragment(&self.model_name(), 0, self.model.clone())?;
        }
        Ok(())
    }
}

impl CarModel {
    /// Sets the translation of node `node` in the model resource and in the node list.
    pub(crate) fn set_node_t(&mut self, node: usize, t: [f32; 3]) -> Result<()> {
        let at = node_t_at(&self.model, node)?;
        put_f32s(&mut self.model, at, &t)?;
        self.nodes[node].t = t;
        self.model_dirty = true;
        Ok(())
    }

    /// Checks every level's ray tracing tables against the records and buffers they name. Parts must own the ranges
    /// in order with no gap. Each range must name a record, hold whole triangles inside that record's draw range and
    /// the index buffer, and index only vertices the record's position stream holds.
    pub fn check_rays(&self) -> Result<()> {
        for lod in &self.lods {
            self.check_level(lod)?;
        }
        Ok(())
    }

    fn check_level(&self, lod: &Lod) -> Result<()> {
        let fail = |what: String| Error::Format(format!("{}: level {}: {what}", self.stem, lod.level));
        let mut next = 0u32;
        for (k, p) in lod.parts.iter().enumerate() {
            if p.words[3] != next {
                return Err(fail(format!(
                    "part {k} starts at range {}, where range {next} is",
                    p.words[3]
                )));
            }
            next = next.saturating_add(p.words[4]);
        }
        if next as usize != lod.ranges.len() {
            return Err(fail(format!(
                "the parts own {next} ranges, the table holds {}",
                lod.ranges.len()
            )));
        }
        if lod.ranges.is_empty() {
            return Ok(());
        }
        let ib = self.index_buffer(lod)?;
        let stride = ib.head[1] as usize;
        if stride != 2 && stride != 4 {
            return Err(fail(format!("its indices are {stride} bytes, not 2 or 4")));
        }
        let index_count = ib.head[2] as u64;
        if index_count as u128 * stride as u128 > ib.data.len() as u128 {
            return Err(fail(format!(
                "its index buffer states {index_count} indices of {stride} bytes, but holds {} bytes",
                ib.data.len()
            )));
        }
        for (i, r) in lod.ranges.iter().enumerate() {
            let rec = lod.records.get(r.record as usize).ok_or_else(|| {
                fail(format!(
                    "range {i} names record {}, which does not exist",
                    r.record
                ))
            })?;
            if r.count == 0 || r.count % 3 != 0 {
                return Err(fail(format!(
                    "range {i} has {} indices, not whole triangles",
                    r.count
                )));
            }
            let end = r.first as u64 + r.count as u64;
            if (r.first as u64) < rec.first as u64 || end > rec.first as u64 + rec.count as u64 {
                return Err(fail(format!(
                    "range {i} lies outside the draw range of record {}",
                    rec.name
                )));
            }
            if end > index_count {
                return Err(fail(format!("range {i} ends past the index buffer")));
            }
            let vertices = position_count(self, lod, rec)
                .map_err(&fail)?
                .ok_or_else(|| fail(format!("record {} has no position stream", rec.name)))?;
            let mut highest = 0u64;
            for k in r.first as usize..end as usize {
                let at = k * stride;
                let bytes = ib
                    .data
                    .get(at..at + stride)
                    .ok_or_else(|| fail(format!("range {i} reads past the index buffer")))?;
                let v = match stride {
                    2 => u16::from_le_bytes([bytes[0], bytes[1]]) as u64,
                    _ => u32::from_le_bytes([bytes[0], bytes[1], bytes[2], bytes[3]]) as u64,
                };
                highest = highest.max(v);
            }
            if highest + rec.base as u64 >= vertices {
                return Err(fail(format!(
                    "range {i} indexes vertex {} of record {}, which has {vertices}",
                    highest + rec.base as u64,
                    rec.name
                )));
            }
        }
        Ok(())
    }
}

/// The vertex count of the position stream a record draws from.
fn position_count(
    model: &CarModel,
    lod: &Lod,
    rec: &super::Record,
) -> std::result::Result<Option<u64>, String> {
    let Some(buf) = rec
        .streams
        .iter()
        .find(|&&k| lod.decl.get(k).is_some_and(|d| d[2] == POSITION))
        .and_then(|&k| lod.refs.get(k))
        .and_then(|name| model.buffers.get(name))
    else {
        return Ok(None);
    };
    let stride = buf.head[1] as u128;
    if buf.head[2] as u128 * stride > buf.data.len() as u128 {
        return Err(format!(
            "the position stream of record {} states {} vertices of {stride} bytes, but holds {} bytes",
            rec.name,
            buf.head[2],
            buf.data.len()
        ));
    }
    Ok(Some(buf.head[2] as u64))
}

/// The byte offset of node `node`'s translation in a model resource.
fn node_t_at(model: &[u8], node: usize) -> Result<usize> {
    let lods = u32::from_le_bytes(
        model
            .get(0..4)
            .ok_or_else(|| Error::Format("the model is too short".into()))?
            .try_into()
            .expect("4 bytes"),
    ) as usize;
    Ok(0x40 + 4 * (2 * lods.saturating_sub(1) + 1) + 0x78 * node + 0x0c)
}

fn put_f32s(model: &mut [u8], at: usize, values: &[f32]) -> Result<()> {
    let bytes = model.get_mut(at..at + 4 * values.len()).ok_or_else(|| {
        Error::Format(format!(
            "the model header has no room for {} values at {at:#x}",
            values.len()
        ))
    })?;
    for (chunk, v) in bytes.chunks_exact_mut(4).zip(values) {
        chunk.copy_from_slice(&v.to_le_bytes());
    }
    Ok(())
}
