use std::collections::BTreeMap;

use super::codec;
use super::{Buffer, CarFile, CarModel, Lod, Node, RayPart, RayRange, Record, Vertex};
use crate::{Error, Result};

/// The header of a `GfxMeshRes`, in 32-bit words.
pub const MESH_HEADER: usize = 76;
/// The bytes of one record, one ray tracing part and one ray tracing range.
pub const RECORD_LEN: usize = 88;
pub const PART_LEN: usize = 92;
pub const RANGE_LEN: usize = 16;
/// Marker words that open a vertex buffer and an index buffer.
pub const VERTEX_MARKER: u32 = 4361;
pub const INDEX_MARKER: u32 = 4362;

pub fn words(d: &[u8], at: usize, n: usize) -> Result<Vec<u32>> {
    let end = at + 4 * n;
    let bytes = d.get(at..end).ok_or_else(|| {
        Error::Format(format!(
            "{} bytes at {at:#x} are past the end of the resource",
            end - at
        ))
    })?;
    Ok(bytes
        .chunks_exact(4)
        .map(|c| u32::from_le_bytes([c[0], c[1], c[2], c[3]]))
        .collect())
}

fn f32_word(d: &[u8], at: usize) -> Result<f32> {
    Ok(f32::from_bits(words(d, at, 1)?[0]))
}

fn cstr(d: &[u8], at: usize) -> Result<String> {
    let rest = d
        .get(at..)
        .ok_or_else(|| Error::Format(format!("name at {at:#x} is past the end of the resource")))?;
    let end = rest
        .iter()
        .position(|&b| b == 0)
        .ok_or_else(|| Error::Format(format!("name at {at:#x} has no end")))?;
    Ok(String::from_utf8_lossy(&rest[..end]).into_owned())
}

/// The resource of the main model's `?model` and its detail-level mesh. Meshes of a built car can carry another
/// stem than the proxy, so the level is found by its suffix in the same folder when its own name is absent.
fn lod_name(names: &[String], stem: &str, level: usize) -> Result<String> {
    let exact = format!("{stem}?lod={level}&mesh");
    if names.contains(&exact) {
        return Ok(exact);
    }
    let folder = stem
        .rsplit_once("/idf/")
        .map(|(f, _)| format!("{f}/idf/"))
        .unwrap_or_default();
    let suffix = format!("?lod={level}&mesh");
    let hits: Vec<&String> = names
        .iter()
        .filter(|n| n.starts_with(&folder) && n.ends_with(&suffix) && n.matches('&').count() == 1)
        .collect();
    match hits.as_slice() {
        [one] => Ok((*one).clone()),
        _ => Err(Error::Format(format!("{stem}: no mesh for detail level {level}"))),
    }
}

/// The nodes of a model, and the tail word of each, which marks the bones.
fn parse_nodes(model: &[u8]) -> Result<(Vec<Node>, Vec<u32>)> {
    let lods = words(model, 0, 1)?[0] as usize;
    let count_bytes = model
        .get(4..6)
        .ok_or_else(|| Error::Format("the model resource is too short for its node count".into()))?;
    let count = u16::from_le_bytes([count_bytes[0], count_bytes[1]]) as usize;
    let start = 0x40 + 4 * (2 * lods.saturating_sub(1) + 1);
    let names_at = model
        .windows(b"Scene Root\0".len())
        .position(|w| w == b"Scene Root\0")
        .ok_or_else(|| Error::Format("the model has no Scene Root node name".into()))?;
    let mut nodes = Vec::with_capacity(count);
    let mut tails = Vec::with_capacity(count);
    for k in 0..count {
        let at = start + 0x78 * k;
        let w = words(model, at, 3)?;
        let name = cstr(model, names_at + w[1] as usize)?;
        let parent = w[2] as i32;
        if parent >= count as i32 || parent < -1 {
            return Err(Error::Format(format!(
                "node {name} has parent {parent}, which is not a node"
            )));
        }
        let t = [
            f32_word(model, at + 0x0c)?,
            f32_word(model, at + 0x10)?,
            f32_word(model, at + 0x14)?,
        ];
        let q = [
            f32_word(model, at + 0x18)?,
            f32_word(model, at + 0x1c)?,
            f32_word(model, at + 0x20)?,
            f32_word(model, at + 0x24)?,
        ];
        let s = [
            f32_word(model, at + 0x28)?,
            f32_word(model, at + 0x2c)?,
            f32_word(model, at + 0x30)?,
        ];
        let tail = words(model, at + 0x74, 1)?[0];
        nodes.push(Node {
            name,
            parent,
            t,
            q,
            s,
            bone: None,
        });
        tails.push(tail);
    }
    Ok((nodes, tails))
}

fn read_buffer(car: &dyn CarFile, name: &str) -> Result<Buffer> {
    let head = words(&car.fragment(name, 0)?, 0, 4)?;
    let data = car.fragment(name, 1)?;
    let head: [u32; 4] = [head[0], head[1], head[2], head[3]];
    let stride = head[1] as usize;
    if stride == 0 || data.len() != head[2] as usize * stride {
        return Err(Error::Format(format!(
            "{name}: its data is {} bytes, but its header holds {} elements of {stride} bytes",
            data.len(),
            head[2]
        )));
    }
    Ok(Buffer {
        head,
        data,
        dirty: false,
    })
}

/// The buffers that the levels use, each read once, checked to be the kind of buffer its place in a mesh needs.
pub(super) fn read_buffers(car: &dyn CarFile, lods: &[Lod]) -> Result<BTreeMap<String, Buffer>> {
    let mut buffers = BTreeMap::new();
    for lod in lods {
        for r in &lod.refs {
            if !buffers.contains_key(r) {
                buffers.insert(r.clone(), read_buffer(car, r)?);
            }
        }
    }
    for lod in lods {
        for r in &lod.refs {
            let head = buffers.get(r).map(|b| b.head[0]).unwrap_or(0);
            let is_index = lod.refs.last().is_some_and(|last| last == r);
            let want = if is_index { INDEX_MARKER } else { VERTEX_MARKER };
            if head != want {
                return Err(Error::Format(format!(
                    "{r}: a buffer of the wrong kind for this mesh"
                )));
            }
        }
    }
    Ok(buffers)
}

pub(super) fn read_lod(car: &dyn CarFile, level: usize, name: &str) -> Result<Lod> {
    let d = car.fragment(name, 0)?;
    let h = words(&d, 0, 19)?;
    let n = h[0] as usize;
    let vbn = h[1] as usize;
    let h_at = |i: usize| h[i] as usize + MESH_HEADER;
    if h[2] != 1 {
        return Err(Error::Format(format!(
            "{name}: its index count is {}, not 1",
            h[2]
        )));
    }
    let mut refs = Vec::with_capacity(vbn + 1);
    let mut at = h_at(5);
    for _ in 0..=vbn {
        let rest = d
            .get(at..)
            .ok_or_else(|| Error::Format(format!("{name}: a stream name is past the end")))?;
        let end = rest
            .iter()
            .position(|&b| b == 0)
            .ok_or_else(|| Error::Format(format!("{name}: a stream name has no end")))?;
        refs.push(String::from_utf8_lossy(&d[at..at + end]).into_owned());
        at += end + 1;
    }
    if at != h_at(7) {
        return Err(Error::Format(format!(
            "{name}: the stream names do not fill their table"
        )));
    }
    let names = d
        .get(h_at(7)..h_at(8))
        .ok_or_else(|| Error::Format(format!("{name}: the name table is past the end")))?
        .to_vec();
    if h_at(10) != h_at(8) + 8 * n
        || h_at(11) != h_at(10) + 20 * h[9] as usize
        || d.len() != h_at(11) + 8 * vbn
    {
        return Err(Error::Format(format!(
            "{name}: its tables do not follow one another as the layout says"
        )));
    }
    let decl = (0..h[9] as usize)
        .map(|i| words(&d, h_at(10) + 20 * i, 5).map(|w| [w[0], w[1], w[2], w[3], w[4]]))
        .collect::<Result<Vec<_>>>()?;
    let mut records = Vec::with_capacity(n);
    for i in 0..n {
        let w = words(&d, MESH_HEADER + RECORD_LEN * i, 22)?;
        let streams_n = w[0] as usize;
        if w[1] != 4 || w[2] != 2 || w[10] != 8 * i as u32 || w[11] != 1 || w[13] != 0 || streams_n > 8 {
            return Err(Error::Format(format!(
                "{name}: record {i} has a layout this model does not read"
            )));
        }
        let streams = w[14..14 + streams_n]
            .iter()
            .map(|&s| s as usize)
            .collect::<Vec<_>>();
        if streams.iter().any(|&s| s >= vbn || s >= decl.len()) {
            return Err(Error::Format(format!(
                "{name}: record {i} uses a stream that is not in its table"
            )));
        }
        let record_name = cstr(&names, w[12] as usize)?;
        records.push(Record {
            name: record_name,
            name_at: w[12],
            first: w[3],
            count: w[4],
            base: w[5],
            sphere: [
                f32::from_bits(w[6]),
                f32::from_bits(w[7]),
                f32::from_bits(w[8]),
                f32::from_bits(w[9]),
            ],
            streams,
        });
    }
    let part_count = h[12] as usize;
    let range_count = h[14] as usize;
    if h[13] as usize != RECORD_LEN * n || h[15] as usize != RECORD_LEN * n + part_count * PART_LEN {
        return Err(Error::Format(format!(
            "{name}: the ray tracing tables are not where the layout puts them"
        )));
    }
    let mut parts = Vec::with_capacity(part_count);
    for i in 0..part_count {
        let at = h_at(13) + PART_LEN * i;
        let b = d
            .get(at..at + PART_LEN)
            .ok_or_else(|| Error::Format(format!("{name}: ray part {i} is past the end")))?;
        parts.push(RayPart {
            transform: b[..64].try_into().expect("64 bytes"),
            words: words(b, 64, 5)?.try_into().expect("5 words"),
            tail: b[84..].try_into().expect("8 bytes"),
        });
    }
    let mut ranges = Vec::with_capacity(range_count);
    for i in 0..range_count {
        let at = h_at(15) + RANGE_LEN * i;
        let w = words(&d, at, 4)?;
        ranges.push(RayRange {
            flag: w[0],
            record: w[1],
            first: w[2],
            count: w[3],
        });
    }
    if h_at(15) + RANGE_LEN * range_count != h_at(5) {
        return Err(Error::Format(format!(
            "{name}: the ray tracing ranges end at {:#x}, not at the pool",
            h_at(15) + RANGE_LEN * range_count
        )));
    }
    let trail_node = if n > 0 { words(&d, h_at(8), 1)?[0] } else { 0 };
    Ok(Lod {
        level,
        name: name.to_owned(),
        records,
        refs,
        decl,
        trail_node,
        names,
        parts,
        ranges,
        dirty: false,
    })
}

/// The names of the team `.idf?render` proxies of `car`: one in a car that can be read, more when it is not known which.
fn proxies<'a>(car: &dyn CarFile, names: &'a [String]) -> Vec<&'a String> {
    names
        .iter()
        .filter(|n| {
            n.contains("/teams/")
                && n.ends_with(".idf?render")
                && !n.contains('&')
                && car.kind(n).as_deref() == Some("ModelProxyRes")
        })
        .collect()
}

impl CarModel {
    /// Whether `car` has a main model, by its resource names alone. A damaged model is still one: [`CarModel::read`]
    /// says what is wrong with it.
    pub fn is_in(car: &dyn CarFile) -> bool {
        !proxies(car, &car.names()).is_empty()
    }

    /// Reads the main model of `car`: its nodes, bones, every detail level and the buffers those levels use.
    pub fn read(car: &dyn CarFile) -> Result<Self> {
        let names = car.names();
        let proxy = proxies(car, &names);
        let proxy = match proxy.as_slice() {
            [one] => *one,
            [] => {
                return Err(Error::Format(
                    "this archive has no car model: no team .idf?render proxy".into(),
                ));
            }
            many => {
                return Err(Error::Format(format!(
                    "this archive has {} team .idf?render proxies, so its car model is not known: {}",
                    many.len(),
                    many.iter().map(|n| n.as_str()).collect::<Vec<_>>().join(", ")
                )));
            }
        };
        let stem = proxy.trim_end_matches("?render").to_owned();
        let model = car.fragment(&format!("{stem}?model"), 0)?;
        let (mut nodes, tails) = parse_nodes(&model)?;
        let mut bones = Vec::new();
        for (i, tail) in tails.into_iter().enumerate() {
            if tail == 2 {
                nodes[i].bone = Some(bones.len());
                bones.push(i);
            }
        }
        let lod_count = words(&model, 0, 1)?[0] as usize;
        let mut lods = Vec::with_capacity(lod_count);
        for level in 0..lod_count {
            let name = lod_name(&names, &stem, level)?;
            lods.push(read_lod(car, level, &name)?);
        }
        let buffers = read_buffers(car, &lods)?;
        Ok(Self {
            stem,
            nodes,
            bones,
            lods,
            buffers,
            model,
            model_dirty: false,
        })
    }

    /// The detail levels of a mesh that is not a car's own model, such as the shared tyres: the first `levels` levels of
    /// the mesh `stem` (its name without `?lod=`), with their buffers. The model has no nodes or bones.
    pub fn read_meshes(car: &dyn CarFile, stem: &str, levels: usize) -> Result<Self> {
        let names = car.names();
        let mut lods = Vec::with_capacity(levels);
        for level in 0..levels {
            let name = lod_name(&names, stem, level)?;
            lods.push(read_lod(car, level, &name)?);
        }
        let buffers = read_buffers(car, &lods)?;
        Ok(Self {
            stem: stem.to_owned(),
            nodes: Vec::new(),
            bones: Vec::new(),
            lods,
            buffers,
            model: Vec::new(),
            model_dirty: false,
        })
    }

    pub fn model_name(&self) -> String {
        format!("{}?model", self.stem)
    }

    /// The triangles of record `record` of `level`, as local vertex indices, read from the index buffer.
    pub fn triangles(&self, level: usize, record: usize) -> Result<Vec<[u32; 3]>> {
        let lod = self.lod(level)?;
        let r = lod
            .records
            .get(record)
            .ok_or_else(|| Error::Format(format!("{}: no record {record} in level {level}", self.stem)))?;
        let ib = self.index_buffer(lod)?;
        let stride = ib.head[1] as usize;
        let count = r.count as usize;
        if !count.is_multiple_of(3) {
            return Err(Error::Format(format!(
                "{}: record {} does not hold whole triangles",
                self.stem, r.name
            )));
        }
        if stride != 2 && stride != 4 {
            return Err(Error::Format(format!(
                "{}: its indices are {stride} bytes, not 2 or 4",
                self.stem
            )));
        }
        let first = r.first as usize;
        let elements = ib.data.len() / stride;
        if first.saturating_add(count) > elements {
            return Err(Error::Format(format!(
                "{}: record {} indexes past the index buffer",
                self.stem, r.name
            )));
        }
        let mut out = Vec::with_capacity(count / 3);
        let mut tri = [0u32; 3];
        for k in 0..count {
            let at = (first + k) * stride;
            let bytes = ib.data.get(at..at + stride).ok_or_else(|| {
                Error::Format(format!(
                    "{}: record {} indexes past the index buffer",
                    self.stem, r.name
                ))
            })?;
            tri[k % 3] = if stride == 2 {
                u16::from_le_bytes([bytes[0], bytes[1]]) as u32
            } else {
                u32::from_le_bytes([bytes[0], bytes[1], bytes[2], bytes[3]])
            };
            if k % 3 == 2 {
                out.push(tri);
            }
        }
        Ok(out)
    }

    pub fn index_buffer(&self, lod: &Lod) -> Result<&Buffer> {
        let name = lod.refs.last().ok_or_else(|| {
            Error::Format(format!("{}: level {} has no index buffer", self.stem, lod.level))
        })?;
        self.buffers
            .get(name)
            .ok_or_else(|| Error::Format(format!("{name}: the index buffer is not loaded")))
    }

    /// The vertices that record `record` of `level` uses, indexed by their local index.
    pub fn record_vertices(&self, level: usize, record: usize) -> Result<Vec<Vertex>> {
        let lod = self.lod(level)?;
        let r = lod
            .records
            .get(record)
            .ok_or_else(|| Error::Format(format!("{}: no record {record} in level {level}", self.stem)))?;
        let tris = self.triangles(level, record)?;
        let n = tris.iter().flatten().max().map(|&m| m as usize + 1).unwrap_or(0);
        let mut streams = Vec::with_capacity(r.streams.len());
        for &k in &r.streams {
            let name = lod
                .refs
                .get(k)
                .ok_or_else(|| Error::Format(format!("{}: no stream {k}", self.stem)))?;
            let buf = self
                .buffers
                .get(name)
                .ok_or_else(|| Error::Format(format!("{name}: the vertex stream is not loaded")))?;
            let decl = lod
                .decl
                .get(k)
                .ok_or_else(|| Error::Format(format!("{}: stream {k} has no declaration", self.stem)))?;
            if r.base as usize + n > buf.head[2] as usize {
                return Err(Error::Format(format!(
                    "{}: record {} uses vertex {} of {name}, which holds {}",
                    self.stem,
                    r.name,
                    r.base as usize + n - 1,
                    buf.head[2]
                )));
            }
            streams.push((name, buf, decl[2], decl[3]));
        }
        if n > 0 && streams.is_empty() {
            return Err(Error::Format(format!(
                "{}: record {} has no vertex stream",
                self.stem, r.name
            )));
        }
        let mut out = vec![Vertex::default(); n];
        for (name, buf, usage, index) in streams {
            let stride = buf.head[1] as usize;
            for (i, v) in out.iter_mut().enumerate() {
                let at = (r.base as usize + i) * stride;
                let bytes = buf.data.get(at..at + stride).ok_or_else(|| {
                    Error::Format(format!(
                        "{name}: vertex {} is past the buffer",
                        r.base as usize + i
                    ))
                })?;
                codec::decode(v, usage, index, stride, bytes)?;
            }
        }
        Ok(out)
    }
}
