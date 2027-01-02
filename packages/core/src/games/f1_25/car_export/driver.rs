//! The bodies the editor paints for the drivers and the pit crew, in bind pose, one folder each under `driver/`: the
//! team's race suit, its gloves and boots, the helmet shell and visor, and the pit crew's suit and helmet.

use std::collections::BTreeMap;
use std::path::Path;

use serde::Serialize;
use swofty_formats::car_model::{Buffer, CarModel, Lod, Record, f16_to_f32};

use super::archive::Loaded;
use super::kits::{DRIVERS, TEAM_ROOT};
use crate::{Error, Result, io_err};

/// The bodies the editor reads, by folder name under `driver/`.
pub const PARTS: [&str; 5] = ["suit", "gloves", "boots", "helmet", "crew"];

/// The reference team whose suit, gloves and boots the bodies are read from.
const REF_TEAM: &str = "2026-ferrari";
/// The reference driver whose helmet archive holds the helmet body.
const REF_DRIVER: &str = "2026-ferrari_charles_leclerc";

/// One mesh of a body: its material and its vertices and triangles, in the layout the editor reads.
#[derive(Debug, Clone, PartialEq)]
pub struct Mesh {
    pub material: String,
    pub pos: Vec<f32>,
    pub nrm: Vec<f32>,
    pub uv: Vec<f32>,
    pub idx: Vec<u32>,
}

impl Mesh {
    fn verts(&self) -> usize {
        self.pos.len() / 3
    }
}

#[derive(Serialize)]
struct PieceJson {
    material: String,
    verts: usize,
    tris: usize,
    pos: usize,
    nrm: usize,
    uv: usize,
    idx: usize,
}

#[derive(Serialize)]
struct BodyJson<'a> {
    pieces: &'a [PieceJson],
    sheets: [&'static str; 0],
}

/// Writes `car.bin` and `car.json` for the meshes into `dir`: each mesh's positions, normals, uvs and indices, one after
/// another, as the editor reads them.
pub fn write_meshes(dir: &Path, meshes: &[Mesh]) -> Result<()> {
    let mut blob: Vec<u8> = Vec::new();
    let mut pieces = Vec::with_capacity(meshes.len());
    for m in meshes {
        let pos = blob.len();
        push_f32(&mut blob, &m.pos);
        let nrm = blob.len();
        push_f32(&mut blob, &m.nrm);
        let uv = blob.len();
        push_f32(&mut blob, &m.uv);
        let idx = blob.len();
        for i in &m.idx {
            blob.extend_from_slice(&i.to_le_bytes());
        }
        pieces.push(PieceJson {
            material: m.material.clone(),
            verts: m.verts(),
            tris: m.idx.len() / 3,
            pos,
            nrm,
            uv,
            idx,
        });
    }
    let bin = dir.join("car.bin");
    std::fs::write(&bin, &blob).map_err(io_err(&bin))?;
    let json = dir.join("car.json");
    let text = serde_json::to_vec(&BodyJson {
        pieces: &pieces,
        sheets: [],
    })
    .map_err(|e| Error::Other(format!("car.json: {e}")))?;
    std::fs::write(&json, text).map_err(io_err(&json))
}

fn push_f32(blob: &mut Vec<u8>, values: &[f32]) {
    for v in values {
        blob.extend_from_slice(&v.to_le_bytes());
    }
}

/// The meshes of the records of level 0 of the mesh `stem` (its name with `.idf`) that `keep` accepts, each made of its
/// own vertices only, the way the editor reads a body: positions and normals from their streams, uvs at two per vertex
/// in four floats, and the triangles renumbered from the record's first vertex.
fn skinned(
    lod: &Lod,
    buffers: &BTreeMap<String, Buffer>,
    keep: impl Fn(&Record) -> bool,
) -> Result<Vec<Mesh>> {
    let mut out = Vec::new();
    for r in &lod.records {
        if r.count < 3 || !keep(r) {
            continue;
        }
        out.push(record_mesh(lod, buffers, r)?);
    }
    Ok(out)
}

fn record_mesh(lod: &Lod, buffers: &BTreeMap<String, Buffer>, r: &Record) -> Result<Mesh> {
    let index = index_buffer(lod, buffers)?;
    let base = r.base as i64;
    let raw: Vec<i64> = index
        .iter()
        .skip(r.first as usize)
        .take(r.count as usize)
        .map(|&i| i as i64 + base)
        .collect();
    let mut unique: Vec<i64> = raw.clone();
    unique.sort_unstable();
    unique.dedup();
    let slot: BTreeMap<i64, u32> = unique.iter().enumerate().map(|(k, &v)| (v, k as u32)).collect();
    let idx: Vec<u32> = raw.iter().map(|v| slot[v]).collect();

    let pos_buf = stream(lod, buffers, r, 1, 0)?;
    expect_stride(pos_buf, 12, &r.name, "position")?;
    let mut pos = Vec::with_capacity(unique.len() * 3);
    for &u in &unique {
        for k in 0..3 {
            pos.push(f32_at(pos_buf, u as usize * 12 + k * 4)?);
        }
    }

    let nrm_buf = stream(lod, buffers, r, 2, 0)?;
    expect_stride(nrm_buf, 8, &r.name, "normal")?;
    let mut nrm = Vec::with_capacity(unique.len() * 3);
    for &u in &unique {
        let x = half_at(nrm_buf, u as usize * 8)?;
        let y = half_at(nrm_buf, u as usize * 8 + 2)?;
        let z = half_at(nrm_buf, u as usize * 8 + 4)?;
        let len = (x * x + y * y + z * z).sqrt() + 1e-9;
        nrm.extend_from_slice(&[x / len, y / len, z / len]);
    }

    let uv_buf = stream(lod, buffers, r, 5, 0)?;
    if uv_buf.head[1] != 4 && uv_buf.head[1] != 8 {
        return Err(Error::Other(format!(
            "{}: a uv stream of {} bytes a vertex",
            r.name, uv_buf.head[1]
        )));
    }
    let stride = uv_buf.head[1] as usize;
    let mut uv = Vec::with_capacity(unique.len() * 4);
    for &u in &unique {
        let mut four = [0f32; 4];
        for (k, slot) in four.iter_mut().enumerate().take(stride / 2) {
            *slot = half_at(uv_buf, u as usize * stride + k * 2)?;
        }
        uv.extend_from_slice(&four);
    }
    Ok(Mesh {
        material: r.name.clone(),
        pos,
        nrm,
        uv,
        idx,
    })
}

/// The index buffer of a level: its last reference, as the level's triangles are read.
fn index_buffer(lod: &Lod, buffers: &BTreeMap<String, Buffer>) -> Result<Vec<u32>> {
    let name = lod
        .refs
        .last()
        .ok_or_else(|| Error::Other("the mesh has no index buffer".into()))?;
    let buf = buffers
        .get(name)
        .ok_or_else(|| Error::Other(format!("{name}: the index buffer is not loaded")))?;
    if buf.head[1] == 4 {
        Ok(buf
            .data
            .chunks_exact(4)
            .map(|c| u32::from_le_bytes([c[0], c[1], c[2], c[3]]))
            .collect())
    } else {
        Ok(buf
            .data
            .chunks_exact(2)
            .map(|c| u16::from_le_bytes([c[0], c[1]]) as u32)
            .collect())
    }
}

/// The vertex buffer that the record's stream with the given usage and index is read from.
fn stream<'a>(
    lod: &Lod,
    buffers: &'a BTreeMap<String, Buffer>,
    r: &Record,
    usage: u32,
    index: u32,
) -> Result<&'a Buffer> {
    for &k in &r.streams {
        let decl = lod
            .decl
            .get(k)
            .ok_or_else(|| Error::Other(format!("{}: stream {k} has no declaration", r.name)))?;
        if decl[2] == usage && decl[3] == index {
            let name = &lod.refs[k];
            return buffers
                .get(name)
                .ok_or_else(|| Error::Other(format!("{name}: the vertex stream is not loaded")));
        }
    }
    Err(Error::Other(format!("{}: no stream of usage {usage}", r.name)))
}

fn expect_stride(buf: &Buffer, want: u32, record: &str, what: &str) -> Result<()> {
    if buf.head[1] == want {
        Ok(())
    } else {
        Err(Error::Other(format!(
            "{record}: the {what} stream has stride {}, not {want}",
            buf.head[1]
        )))
    }
}

fn f32_at(buf: &Buffer, at: usize) -> Result<f32> {
    let b = buf
        .data
        .get(at..at + 4)
        .ok_or_else(|| Error::Other("a vertex is past its buffer".into()))?;
    Ok(f32::from_le_bytes([b[0], b[1], b[2], b[3]]))
}

fn half_at(buf: &Buffer, at: usize) -> Result<f32> {
    let b = buf
        .data
        .get(at..at + 2)
        .ok_or_else(|| Error::Other("a vertex is past its buffer".into()))?;
    Ok(f16_to_f32(u16::from_le_bytes([b[0], b[1]])))
}

/// Reads the mesh `stem` of an archive: its level 0 model, without nodes.
fn body(archive: &Loaded, stem: &str) -> Result<CarModel> {
    CarModel::read_meshes(archive, stem, 1).map_err(|e| Error::Other(format!("{stem}: {e}")))
}

fn team_archive(game: &Path) -> Result<Loaded> {
    let rel = format!("{TEAM_ROOT}/{REF_TEAM}/{REF_TEAM}.erp");
    Loaded::open(&game.join("2025_asset_groups").join(rel), |_, _| true)
}

fn helmet_archive(game: &Path) -> Result<Loaded> {
    let rel = format!("{DRIVERS}/male/{REF_DRIVER}/charles_leclerc_helmet.erp");
    Loaded::open(&game.join("2025_asset_groups").join(rel), |_, _| true)
}

fn pit_archive(game: &Path) -> Result<Loaded> {
    let rel = "animation_package/scenes/pitstops/f1/pitstop_26.erp";
    Loaded::open(&game.join("2025_asset_groups").join(rel), |_, _| true)
}

/// Writes the body `part` of the editor's driver folders into `dir`.
pub fn write_part(game: &Path, part: &str, dir: &Path) -> Result<()> {
    let meshes = match part {
        "suit" => {
            let a = team_archive(game)?;
            let m = body(
                &a,
                "eaid://character_package/condition_scene/idf/driver_body_v2_male.idf",
            )?;
            skinned(&m.lods[0], &m.buffers, |_| true)?
        }
        "gloves" => {
            let a = team_archive(game)?;
            let m = body(
                &a,
                "eaid://character_package/condition_scene/idf/driver_gloves.idf",
            )?;
            skinned(&m.lods[0], &m.buffers, |_| true)?
        }
        "boots" => {
            let a = team_archive(game)?;
            let m = body(
                &a,
                "eaid://character_package/team_livery/2026-ferrari/idf/2026-ferrari_male.idf",
            )?;
            skinned(&m.lods[0], &m.buffers, |r| r.name == "boots")?
        }
        "helmet" => {
            let a = helmet_archive(game)?;
            let m = body(
                &a,
                "eaid://character_package/kitpart_assets/generic/helmets/helmet_bell_hp7/idf/helmet_bell_hp7.idf",
            )?;
            skinned(&m.lods[0], &m.buffers, |_| true)?
        }
        "crew" => crew(game)?,
        other => return Err(Error::Other(format!("{other}: no such driver body"))),
    };
    if meshes.is_empty() {
        return Err(Error::Other(format!("{part}: the game has no records for it")));
    }
    std::fs::create_dir_all(dir).map_err(io_err(dir))?;
    write_meshes(dir, &meshes)
}

/// The pit crew: the full suit with its boots, the helmet with the gloves, and the visor, each one piece. The records
/// are picked by their name and their triangle count, as the game has one record of each such count.
fn crew(game: &Path) -> Result<Vec<Mesh>> {
    let archive = pit_archive(game)?;
    let m = body(&archive, "eaid://character_package/pitcrew/idf/pitcrew.idf")?;
    let lod = &m.lods[0];
    let pick = |part: &str, tris: u32| -> Result<Mesh> {
        let hits: Vec<&Record> = lod
            .records
            .iter()
            .filter(|r| r.name == part && r.count / 3 == tris)
            .collect();
        match hits.as_slice() {
            [one] => record_mesh(lod, &m.buffers, one),
            _ => Err(Error::Other(format!(
                "pit crew: {} records {part} with {tris} triangles",
                hits.len()
            ))),
        }
    };
    let groups = [
        ("pitcrew", vec![("body", 7186), ("body", 868)]),
        ("pitcrew_helmet", vec![("helmet", 4948), ("helmet", 2064)]),
        ("pitcrew_visor", vec![("visor", 460)]),
    ];
    let mut out = Vec::new();
    for (name, parts) in groups {
        let mut merged = Mesh {
            material: name.to_owned(),
            pos: Vec::new(),
            nrm: Vec::new(),
            uv: Vec::new(),
            idx: Vec::new(),
        };
        for (part, tris) in parts {
            let mesh = pick(part, tris)?;
            let base = merged.verts() as u32;
            merged.pos.extend(mesh.pos);
            merged.nrm.extend(mesh.nrm);
            merged.uv.extend(mesh.uv);
            merged.idx.extend(mesh.idx.iter().map(|i| i + base));
        }
        out.push(merged);
    }
    Ok(out)
}
