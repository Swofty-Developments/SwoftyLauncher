//! Synthetic cars built in memory. The mesh and model layouts are written here from the stock files, not from the
//! writer under test, so a round trip through the writer is a real check.

use std::collections::BTreeMap;

use super::carry;
use super::codec::{self, BONE, NORMAL, POSITION, TANGENT, TEXCOORD, UNORM16X2};
use super::geom;
use super::*;
use crate::Result;

mod real;

const STEM: &str = "eaid://f1_test/teams/test/idf/test.idf";
const NODE_COUNT: usize = 8;

/// One synthetic car: its records and vertices per detail level.
#[derive(Clone)]
struct SynthLod {
    records: Vec<(String, Vec<[u32; 3]>)>,
    verts: Vec<Vertex>,
}

#[derive(Default, Clone)]
struct MemCar {
    res: Vec<(String, String, Vec<Vec<u8>>)>,
}

impl CarFile for MemCar {
    fn names(&self) -> Vec<String> {
        self.res.iter().map(|r| r.0.clone()).collect()
    }

    fn kind(&self, name: &str) -> Option<String> {
        self.res.iter().find(|r| r.0 == name).map(|r| r.1.clone())
    }

    fn fragment(&self, name: &str, index: usize) -> Result<Vec<u8>> {
        let r = self
            .res
            .iter()
            .find(|r| r.0 == name)
            .ok_or_else(|| crate::Error::Format(format!("{name}: not found")))?;
        r.2.get(index)
            .cloned()
            .ok_or_else(|| crate::Error::Format(format!("{name}: no fragment {index}")))
    }

    fn set_fragment(&mut self, name: &str, index: usize, data: Vec<u8>) -> Result<()> {
        let r = self
            .res
            .iter_mut()
            .find(|r| r.0 == name)
            .ok_or_else(|| crate::Error::Format(format!("{name}: not found")))?;
        *r.2.get_mut(index)
            .ok_or_else(|| crate::Error::Format(format!("{name}: no fragment {index}")))? = data;
        Ok(())
    }
}

fn vertex(pos: [f32; 3], bone: u16) -> Vertex {
    Vertex {
        pos,
        normal: [0.0, 1.0, 0.0],
        tangent: [1.0, 0.0, 0.0, 1.0],
        uv: [pos[0] * 0.1 + 0.5, pos[2] * 0.1 + 0.5, 0.5, 0.5],
        uv1: [0.25, 0.75, 0.0, 0.0],
        bone,
        extra: [0, 0, 0],
    }
}

/// Bone indices: node n of the model is bone n - 1. The nodes are listed in `nodes()`.
const SAFETY: u16 = 0;
const WHEEL_FL: u16 = 1;
const WING_FRONT: u16 = 3;
const WING_REAR: u16 = 4;

/// A car with a body, a front wing of `wing_dz` metres further forward, a wheel and a rear wing.
fn standard_lod(wing_dz: f32) -> SynthLod {
    let verts = vec![
        vertex([-0.5, 0.5, -1.0], SAFETY),
        vertex([0.5, 0.5, -1.0], SAFETY),
        vertex([0.5, 0.5, 1.0], SAFETY),
        vertex([-0.5, 0.5, 1.0], SAFETY),
        vertex([-0.3, 0.0, 0.0], WING_FRONT),
        vertex([0.3, 0.0, 0.0], WING_FRONT),
        vertex([0.0, 0.1, 0.2 + wing_dz], WING_FRONT),
        vertex([0.1, 0.0, 0.0], WHEEL_FL),
        vertex([0.0, 0.1, 0.0], WHEEL_FL),
        vertex([-0.1, 0.0, 0.0], WHEEL_FL),
        vertex([-0.3, 0.0, 0.0], WING_REAR),
        vertex([0.3, 0.0, 0.0], WING_REAR),
        vertex([0.0, 0.1, 0.0], WING_REAR),
    ];
    SynthLod {
        records: vec![
            ("body".into(), vec![[0, 1, 2], [0, 2, 3]]),
            ("wing".into(), vec![[4, 5, 6]]),
            ("wheel".into(), vec![[7, 8, 9]]),
            ("rear".into(), vec![[10, 11, 12]]),
        ],
        verts,
    }
}

fn nodes() -> Vec<(&'static str, i32, [f32; 3], u32)> {
    vec![
        ("Scene Root", -1, [0.0; 3], 0),
        ("safetycell", 0, [0.0; 3], 2),
        ("wheel_fl", 0, [0.6, 0.35, 1.7], 2),
        ("wheel_fr", 0, [-0.6, 0.35, 1.7], 2),
        ("frontwing_fl_01", 0, [0.0, 0.3, 2.0], 2),
        ("rearwing_top", 0, [0.0, 0.5, -2.0], 2),
        ("wheel_bl", 0, [0.6, 0.35, -1.6], 2),
        ("wheel_br", 0, [-0.6, 0.35, -1.6], 2),
    ]
}

const VB_DECL: [(u32, u32, u32); 6] = [
    (POSITION, 0, 12),
    (NORMAL, 0, 8),
    (TANGENT, 0, 8),
    (TEXCOORD, 0, 8),
    (TEXCOORD, 1, 4),
    (BONE, 0, 8),
];

fn vb_name(k: usize) -> String {
    format!("{STEM}?lod=all&vb={k}")
}

fn ib_name() -> String {
    format!("{STEM}?lod=all&ib=0")
}

fn mesh_name(level: usize) -> String {
    format!("{STEM}?lod={level}&mesh")
}

/// Builds the car: buffers shared by every level, one mesh per level, and the model.
/// The stream declarations of the synthetic car, with texcoord 1 of `uv1_stride` bytes.
fn decl_for(uv1_stride: u32) -> [(u32, u32, u32); 6] {
    let mut decl = VB_DECL;
    decl[4].2 = uv1_stride;
    decl
}

fn build(levels: &[SynthLod]) -> MemCar {
    build_with(levels, UNORM16X2 as u32)
}

/// A synthetic car whose texcoord 1 stream is `uv1_stride` bytes: 4 for unorm16 pairs, 8 for half floats.
fn build_with(levels: &[SynthLod], uv1_stride: u32) -> MemCar {
    let decl = decl_for(uv1_stride);
    let mut car = MemCar::default();
    let mut vb: Vec<Vec<u8>> = vec![Vec::new(); 6];
    let mut ib: Vec<u8> = Vec::new();
    let mut vert_count = 0u32;
    let mut index_count = 0u32;
    let mut meshes = Vec::new();
    for (level, lod) in levels.iter().enumerate() {
        let base = vert_count;
        for v in &lod.verts {
            for (k, (usage, idx, stride)) in decl.iter().enumerate() {
                codec::encode(&mut vb[k], *usage, *idx, *stride as usize, v).unwrap();
            }
        }
        vert_count += lod.verts.len() as u32;
        let mut recs = Vec::new();
        for (name, tris) in &lod.records {
            let first = index_count;
            for t in tris {
                for &i in t {
                    ib.extend_from_slice(&(i as u16).to_le_bytes());
                }
            }
            index_count += 3 * tris.len() as u32;
            recs.push((name.clone(), first, 3 * tris.len() as u32, base));
        }
        meshes.push((level, recs));
    }
    for (k, data) in vb.iter().enumerate() {
        let stride = decl[k].2;
        let head: Vec<u8> = [4361, stride, vert_count, 0]
            .iter()
            .flat_map(|w: &u32| w.to_le_bytes())
            .collect();
        car.res
            .push((vb_name(k), "GfxBufferRes".into(), vec![head, data.clone()]));
    }
    let head: Vec<u8> = [4362u32, 2, index_count, 19]
        .iter()
        .flat_map(|w| w.to_le_bytes())
        .collect();
    car.res.push((ib_name(), "GfxBufferRes".into(), vec![head, ib]));
    for (level, recs) in meshes {
        car.res.push((
            mesh_name(level),
            "GfxMeshRes".into(),
            vec![mesh_bytes(level, &recs, &decl)],
        ));
    }
    car.res.push((
        format!("{STEM}?render"),
        "ModelProxyRes".into(),
        vec![vec![0; 0x40]],
    ));
    car.res.push((
        format!("{STEM}?model"),
        "GfxModelRes".into(),
        vec![model_bytes(levels.len())],
    ));
    car
}

/// The mesh of one level, written from the stock layout: header, records, strings, trail and declarations.
fn mesh_bytes(level: usize, recs: &[(String, u32, u32, u32)], decl_table: &[(u32, u32, u32); 6]) -> Vec<u8> {
    let n = recs.len();
    let mut refs: Vec<String> = (0..6).map(vb_name).collect();
    refs.push(ib_name());
    let pool: Vec<u8> = refs.iter().flat_map(|s| s.bytes().chain([0])).collect();
    let vb_pool: usize = refs[..6].iter().map(|s| s.len() + 1).sum();
    let mut names = Vec::new();
    let mut name_at: BTreeMap<String, u32> = BTreeMap::new();
    for (name, ..) in recs {
        if !name_at.contains_key(name) {
            name_at.insert(name.clone(), names.len() as u32);
            names.extend_from_slice(name.as_bytes());
            names.push(0);
        }
    }
    let trail: Vec<u8> = (0..n)
        .flat_map(|i| [100 + level as u32, i as u32])
        .flat_map(u32::to_le_bytes)
        .collect();
    let decl: Vec<u8> = decl_table
        .iter()
        .enumerate()
        .flat_map(|(k, (usage, idx, _))| [k as u32, 0, *usage, *idx, 35])
        .flat_map(u32::to_le_bytes)
        .collect();
    let tail: Vec<u8> = (0..6u32)
        .flat_map(|k| [1, k])
        .flat_map(u32::to_le_bytes)
        .collect();
    let o_pool = (n * 88) as u32;
    let o_names = o_pool + pool.len() as u32;
    let o_trail = o_names + names.len() as u32;
    let o_decl = o_trail + trail.len() as u32;
    let o_tail = o_decl + decl.len() as u32;
    let header: [u32; 19] = [
        n as u32,
        6,
        1,
        n as u32,
        n as u32,
        o_pool,
        o_pool + vb_pool as u32,
        o_names,
        o_trail,
        6,
        o_decl,
        o_tail,
        0,
        (n * 88) as u32,
        0,
        (n * 88) as u32,
        0,
        0,
        level as u32,
    ];
    let mut out: Vec<u8> = header.iter().flat_map(|w| w.to_le_bytes()).collect();
    for (i, (name, first, count, base)) in recs.iter().enumerate() {
        let mut w = [0u32; 22];
        w[0] = 6;
        w[1] = 4;
        w[2] = 2;
        w[3] = *first;
        w[4] = *count;
        w[5] = *base;
        w[10] = 8 * i as u32;
        w[11] = 1;
        w[12] = name_at[name];
        for k in 0..6 {
            w[14 + k] = k as u32;
        }
        out.extend(w.iter().flat_map(|x| x.to_le_bytes()));
    }
    out.extend_from_slice(&pool);
    out.extend_from_slice(&names);
    out.extend_from_slice(&trail);
    out.extend_from_slice(&decl);
    out.extend_from_slice(&tail);
    out
}

/// The model resource: the level count, the nodes and their names, with zero box and sphere.
fn model_bytes(levels: usize) -> Vec<u8> {
    let list = nodes();
    let start = 0x40 + 4 * (2 * (levels - 1) + 1);
    let mut out = vec![0u8; start + 0x78 * list.len()];
    out[0..4].copy_from_slice(&(levels as u32).to_le_bytes());
    out[4..6].copy_from_slice(&(list.len() as u16).to_le_bytes());
    let mut names = Vec::new();
    let mut offsets = Vec::new();
    for (name, ..) in &list {
        offsets.push(names.len() as u32);
        names.extend_from_slice(name.as_bytes());
        names.push(0);
    }
    for (k, (_, parent, t, tail)) in list.iter().enumerate() {
        let at = start + 0x78 * k;
        out[at + 4..at + 8].copy_from_slice(&offsets[k].to_le_bytes());
        out[at + 8..at + 12].copy_from_slice(&parent.to_le_bytes());
        for (j, v) in t.iter().enumerate() {
            out[at + 0x0c + 4 * j..at + 0x10 + 4 * j].copy_from_slice(&v.to_le_bytes());
        }
        for (j, v) in [0.0f32, 0.0, 0.0, 1.0].iter().enumerate() {
            out[at + 0x18 + 4 * j..at + 0x1c + 4 * j].copy_from_slice(&v.to_le_bytes());
        }
        for j in 0..3 {
            out[at + 0x28 + 4 * j..at + 0x2c + 4 * j].copy_from_slice(&1.0f32.to_le_bytes());
        }
        out[at + 0x74..at + 0x78].copy_from_slice(&tail.to_le_bytes());
    }
    out.extend_from_slice(&names);
    out
}

fn model_bones() -> usize {
    NODE_COUNT - 1
}

#[test]
fn reads_the_synthetic_car() {
    let car = build(&[standard_lod(0.0), standard_lod(0.0)]);
    let model = CarModel::read(&car).unwrap();
    assert_eq!(model.bones.len(), model_bones());
    assert_eq!(model.bone_name(SAFETY as usize).unwrap(), "safetycell");
    assert_eq!(model.lods.len(), 2);
    assert_eq!(model.lods[0].records.len(), 4);
    assert_eq!(model.triangles(0, 0).unwrap(), vec![[0, 1, 2], [0, 2, 3]]);
    let v = model.record_vertices(0, 1).unwrap();
    assert_eq!(v[4].bone, WING_FRONT);
    assert!((v[4].pos[0] + 0.3).abs() < 1e-6);
}

#[test]
fn level_mesh_round_trips_byte_for_byte() {
    let car = build(&[standard_lod(0.0), standard_lod(0.0)]);
    let model = CarModel::read(&car).unwrap();
    for (level, lod) in model.lods.iter().enumerate() {
        let original = car.fragment(&mesh_name(level), 0).unwrap();
        assert_eq!(write::encode_lod(lod), original, "level {level}");
    }
}

#[test]
fn front_wing_is_selected_by_its_bones() {
    let car = build(&[standard_lod(0.0)]);
    let model = CarModel::read(&car).unwrap();
    let sel = select(&model, 0, Slot::FrontWing).unwrap();
    assert_eq!(sel.found, Found::Bones);
    assert_eq!(
        sel.tris,
        vec![Tri {
            record: 1,
            index: 0,
            corners: [4, 5, 6]
        }]
    );
}

#[test]
fn part_without_bones_is_refused_except_the_wings() {
    let car = build(&[standard_lod(0.0)]);
    let model = CarModel::read(&car).unwrap();
    let err = select(&model, 0, Slot::Halo).unwrap_err().to_string();
    assert!(err.contains("joined to its body"), "{err}");
}

#[test]
fn front_wing_falls_back_to_the_pieces_ahead_of_the_axle() {
    let mut lod = standard_lod(0.0);
    lod.records[1].0 = "body".into();
    lod.verts[4].bone = SAFETY;
    lod.verts[5].bone = SAFETY;
    lod.verts[6].bone = SAFETY;
    lod.verts[4].pos = [-0.3, 0.3, 2.3];
    lod.verts[5].pos = [0.3, 0.3, 2.3];
    lod.verts[6].pos = [0.0, 0.4, 2.4];
    let car = build(&[lod]);
    let model = CarModel::read(&car).unwrap();
    let sel = select(&model, 0, Slot::FrontWing).unwrap();
    assert_eq!(sel.found, Found::Fallback);
    assert_eq!(sel.tris.len(), 1);
    assert_eq!(sel.tris[0].record, 1);
}

/// A front wing region piece on the chassis: the three vertices sit ahead of the front axle and on the safety cell.
fn chassis_piece_ahead_of_the_axle(lod: &mut SynthLod) {
    lod.verts.extend([
        vertex([-0.3, 0.3, 2.3], SAFETY),
        vertex([0.3, 0.3, 2.3], SAFETY),
        vertex([0.0, 0.4, 2.4], SAFETY),
    ]);
    lod.records.push(("chassis".into(), vec![[13, 14, 15]]));
}

#[test]
fn chassis_piece_ahead_of_the_axle_is_taken_with_the_wing_bones() {
    let mut lod = standard_lod(3.0);
    chassis_piece_ahead_of_the_axle(&mut lod);
    let car = build(&[lod]);
    let model = CarModel::read(&car).unwrap();
    let sel = select(&model, 0, Slot::FrontWing).unwrap();
    assert_eq!(sel.found, Found::Both);
    assert_eq!(sel.tris.len(), 2);
}

#[test]
fn chassis_piece_under_a_quarter_of_the_wing_bones_is_left() {
    let mut lod = standard_lod(3.0);
    lod.records[1].1 = vec![[4, 5, 6]; 5];
    chassis_piece_ahead_of_the_axle(&mut lod);
    let car = build(&[lod]);
    let model = CarModel::read(&car).unwrap();
    let sel = select(&model, 0, Slot::FrontWing).unwrap();
    assert_eq!(sel.found, Found::Bones);
    assert_eq!(sel.tris.len(), 5);
}

#[test]
fn degenerate_triangles_are_never_selected() {
    let mut lod = standard_lod(0.0);
    lod.records.push(("wing_pad".into(), vec![[4, 4, 4]]));
    let car = build(&[lod]);
    let model = CarModel::read(&car).unwrap();
    let sel = select(&model, 0, Slot::FrontWing).unwrap();
    assert_eq!(sel.tris.len(), 1);
    assert_eq!(sel.tris[0].record, 1);
}

#[test]
fn a_coarser_level_without_the_wing_is_reported_as_emptied() {
    let mut coarse = standard_lod(0.0);
    coarse.verts[4].bone = WHEEL_FL;
    coarse.verts[5].bone = WHEEL_FL;
    coarse.verts[6].bone = WHEEL_FL;
    let mut target = build(&[standard_lod(0.0), coarse]);
    let report = remove(&mut target, &[Slot::FrontWing]).unwrap();
    assert_eq!(report.emptied, vec!["level 1: front-wing".to_string()]);
    assert_eq!(report.lods[0].removed, 1);
    assert_eq!(report.lods[1].removed, 0);
}

#[test]
fn swap_takes_the_source_part_and_keeps_the_rest() {
    let target_lods = [standard_lod(0.0), standard_lod(0.0)];
    let donor_lods = [standard_lod(0.5), standard_lod(0.5)];
    let mut target = build(&target_lods);
    let before = target.clone();
    let donor = build(&donor_lods);
    let mut part = Part::new(Slot::FrontWing);
    part.finish = Finish::Own;
    let report = swap(&mut target, &donor, &[part]).unwrap();
    assert_eq!(report.lods.len(), 2);
    assert_eq!(report.lods[0].removed, 1);
    assert_eq!(report.lods[0].added, 1);
    assert_eq!(report.own_materials, vec!["wing".to_string()]);

    let model = CarModel::read(&target).unwrap();
    let total = real_tris(&model, 0);
    assert_eq!(total, 5);
    let new_wing = model.lods[0].records.len() - 1;
    let got = model.record_vertices(0, new_wing).unwrap();
    let corners = model.triangles(0, new_wing).unwrap()[0];
    let z = got[corners[2] as usize].pos[2] + model.bone_position_z(WING_FRONT);
    assert!((z - 2.7).abs() < 1e-4, "donor wing moved to z {z}");

    let before_model = CarModel::read(&before).unwrap();
    let body_before = before_model.lods[0].records[0].clone();
    assert_eq!(model.lods[0].records[0], body_before);
    let vb_before = before.fragment(&vb_name(0), 1).unwrap();
    let vb_after = target.fragment(&vb_name(0), 1).unwrap();
    assert!(vb_after.len() > vb_before.len());
    assert_eq!(
        &vb_after[..vb_before.len()],
        &vb_before[..],
        "buffers are append-only"
    );
}

/// Gives every level of `car` ray tracing tables: one part per record, numbered by the record's bone, and one range
/// over each record's whole draw range, as the game's own cars hold them.
fn with_rays(car: &mut MemCar) {
    let mut model = CarModel::read(car).unwrap();
    for level in 0..model.lods.len() {
        let mut parts = Vec::new();
        let mut ranges = Vec::new();
        let records = model.lods[level].records.clone();
        for (r, rec) in records.iter().enumerate() {
            let verts = model.record_vertices(level, r).unwrap();
            let first_tri = model.triangles(level, r).unwrap()[0];
            let bone = verts[first_tri[0] as usize].bone as u32;
            ranges.push(RayRange {
                flag: 1,
                record: r as u32,
                first: rec.first,
                count: rec.count,
            });
            let mut transform = [0u8; 64];
            for k in [0, 20, 40, 60] {
                transform[k..k + 4].copy_from_slice(&1.0f32.to_le_bytes());
            }
            parts.push(RayPart {
                transform,
                words: [1, 119, bone, r as u32, 1],
                tail: [0; 8],
            });
        }
        model.lods[level].parts = parts;
        model.lods[level].ranges = ranges;
        model.lods[level].dirty = true;
    }
    model.write(car).unwrap();
}

fn ray_car(levels: &[SynthLod]) -> MemCar {
    let mut car = build(levels);
    with_rays(&mut car);
    car
}

#[test]
fn ray_tables_are_read_and_written_back_unchanged() {
    let mut car = ray_car(&[standard_lod(0.0), standard_lod(0.0)]);
    let before = snapshot(&car);
    let mut model = CarModel::read(&car).unwrap();
    assert_eq!(model.lods[1].parts.len(), 4);
    assert_eq!(model.lods[1].ranges.len(), 4);
    model.lods[1].dirty = true;
    model.write(&mut car).unwrap();
    assert_eq!(snapshot(&car), before);
}

#[test]
fn remove_moves_a_range_with_its_surviving_triangles_and_points_an_emptied_one_at_a_degenerate() {
    let mut lod = standard_lod(0.0);
    lod.records[0].1 = vec![[0, 1, 2], [4, 5, 6]];
    let mut car = ray_car(&[lod]);
    let report = remove(&mut car, &[Slot::FrontWing]).unwrap();
    assert_eq!(report.lods[0].removed, 2);
    let model = CarModel::read(&car).unwrap();
    let lod = &model.lods[0];
    let body = &lod.records[0];
    let body_range = lod.ranges.iter().find(|r| r.record == 0).unwrap();
    assert_eq!(body_range.first, body.first);
    assert_eq!(body_range.count, 3);
    let wing = &lod.records[1];
    assert_eq!(model.triangles(0, 1).unwrap(), vec![[0, 0, 0]]);
    let wing_range = lod.ranges.iter().find(|r| r.record == 1).unwrap();
    assert_eq!(wing_range.count, 3);
    assert_eq!(wing_range.first, wing.first);
    model.check_rays().unwrap();
}

#[test]
fn swap_gives_an_added_record_one_range_under_its_bones_part() {
    let mut target = ray_car(&[standard_lod(0.0), standard_lod(0.0)]);
    let donor = build(&[standard_lod(0.5), standard_lod(0.5)]);
    let mut part = Part::new(Slot::FrontWing);
    part.finish = Finish::Own;
    let report = swap(&mut target, &donor, &[part]).unwrap();
    assert_eq!(report.lods[0].added, 1);
    let model = CarModel::read(&target).unwrap();
    let lod = &model.lods[0];
    let added = lod.records.len() - 1;
    assert_eq!(lod.records[added].name, "wing");
    let range = lod.ranges.iter().find(|r| r.record as usize == added).unwrap();
    assert_eq!(range.count, 3);
    assert_eq!(range.first, lod.records[added].first);
    let owner = lod
        .parts
        .iter()
        .find(|p| p.words[2] == WING_FRONT as u32)
        .unwrap();
    let mine = owner.words[3] as usize..(owner.words[3] + owner.words[4]) as usize;
    let at = lod
        .ranges
        .iter()
        .position(|r| r.record as usize == added)
        .unwrap();
    assert!(
        mine.contains(&at),
        "range {at} is not under part {:?}",
        owner.words
    );
    model.check_rays().unwrap();
}

#[test]
fn a_car_without_ray_tables_keeps_none_after_a_swap() {
    let mut target = build(&[standard_lod(0.0), standard_lod(0.0)]);
    let donor = build(&[standard_lod(0.5), standard_lod(0.5)]);
    let mut part = Part::new(Slot::FrontWing);
    part.finish = Finish::Own;
    swap(&mut target, &donor, &[part]).unwrap();
    let model = CarModel::read(&target).unwrap();
    for lod in &model.lods {
        assert!(lod.parts.is_empty() && lod.ranges.is_empty());
    }
}

#[test]
fn broken_ray_tables_are_refused_and_nothing_is_written() {
    type Break = fn(&mut CarModel);
    let breaks: [(&str, Break); 5] = [
        ("a range of four indices", |m| m.lods[0].ranges[1].count = 4),
        ("a range naming no record", |m| m.lods[0].ranges[1].record = 99),
        ("a range outside its record", |m| m.lods[0].ranges[1].first += 3),
        ("a part that starts late", |m| m.lods[0].parts[1].words[3] += 1),
        ("a record whose base indexes past its positions", |m| {
            m.lods[0].records[1].base = 1000
        }),
    ];
    for (label, break_it) in breaks {
        let mut car = ray_car(&[standard_lod(0.0), standard_lod(0.0)]);
        let mut model = CarModel::read(&car).unwrap();
        break_it(&mut model);
        assert!(model.check_rays().is_err(), "{label} was accepted");
        let before = snapshot(&car);
        model.lods[0].dirty = true;
        assert!(model.write(&mut car).is_err(), "{label} was written");
        assert_eq!(snapshot(&car), before, "{label} changed the car");
    }
    let car = ray_car(&[standard_lod(0.0), standard_lod(0.0)]);
    CarModel::read(&car).unwrap().check_rays().unwrap();
}

#[test]
fn a_level_over_budget_is_noted_only_when_the_target_was_under() {
    let before = [10, 200_000, 0, 0, 0, 0, 0];
    let after = [253_000, 159_000, 0, 0, 0, 0, 0];
    let notes = super::swap::over_budget(&before, &after);
    assert_eq!(notes.len(), 1, "{notes:?}");
    assert!(notes[0].starts_with("level 0: 253000 triangles, over the 252000 budget"));
}

#[test]
fn a_hand_keeps_its_place_in_the_steering_wheel_frame() {
    use super::geom::Affine;
    let src_steer = Affine {
        m: [[1.0, 0.0, 0.0], [0.0, 1.0, 0.0], [0.0, 0.0, 1.0]],
        t: [1.0, 0.0, 0.0],
    };
    let dst_steer = Affine {
        m: [[0.0, -1.0, 0.0], [1.0, 0.0, 0.0], [0.0, 0.0, 1.0]],
        t: [0.0, 2.0, 0.0],
    };
    let parent = Affine {
        m: [[1.0, 0.0, 0.0], [0.0, 1.0, 0.0], [0.0, 0.0, 1.0]],
        t: [0.0, 1.0, 0.0],
    };
    let t = super::swap::hand_translation(&src_steer, [1.0, 0.5, 0.0], &dst_steer, Some(&parent)).unwrap();
    for (got, want) in t.iter().zip([-0.5, 1.0, 0.0]) {
        assert!((got - want).abs() < 1e-9, "{t:?}");
    }
}

#[test]
fn the_model_is_the_team_proxy_and_two_team_proxies_are_refused() {
    let mut car = build(&[standard_lod(0.0)]);
    car.res.push((
        "eaid://f1_test/shared/tyres/idf/tyres.idf?render".into(),
        "ModelProxyRes".into(),
        vec![vec![]],
    ));
    assert!(CarModel::read(&car).is_ok());
    car.res.push((
        "eaid://f1_test/teams/other/idf/other.idf?render".into(),
        "ModelProxyRes".into(),
        vec![vec![]],
    ));
    let err = CarModel::read(&car).unwrap_err().to_string();
    assert!(err.contains("2 team"), "{err}");
}

#[test]
fn a_damaged_model_is_still_in_the_car_and_a_shared_one_is_not() {
    let mut car = build(&[standard_lod(0.0)]);
    assert!(CarModel::is_in(&car));
    for r in &mut car.res {
        r.2 = vec![vec![]];
    }
    assert!(CarModel::read(&car).is_err());
    assert!(CarModel::is_in(&car));
    let shared = MemCar {
        res: vec![(
            "eaid://f1_test/shared/tyres/idf/tyres.idf?render".into(),
            "ModelProxyRes".into(),
            vec![vec![]],
        )],
    };
    assert!(!CarModel::is_in(&shared));
}

#[test]
fn a_level_missing_in_the_source_uses_the_nearest_finer_one() {
    let mut target = build(&[standard_lod(0.0), standard_lod(0.0)]);
    let donor = build(&[standard_lod(0.5)]);
    let mut part = Part::new(Slot::FrontWing);
    part.finish = Finish::Own;
    let report = swap(&mut target, &donor, &[part]).unwrap();
    assert_eq!(report.lods[1].source_level, 0);
    assert_eq!(report.lods[1].added, 1);
}

#[test]
fn a_big_part_splits_into_records_under_65536_vertices() {
    let big_tris: Vec<[u32; 3]> = (0..70_000u32 / 3)
        .map(|t| [3 * t, 3 * t + 1, 3 * t + 2])
        .collect();
    let big_verts: Vec<Vertex> = (0..big_tris.len() * 3)
        .map(|i| vertex([(i % 7) as f32 * 0.01, 0.5, (i % 11) as f32 * 0.01], SAFETY))
        .collect();
    let donor = build(&[SynthLod {
        records: vec![("body".into(), big_tris.clone())],
        verts: big_verts,
    }]);
    let mut target = build(&[standard_lod(0.0)]);
    let mut part = Part::new(Slot::Chassis);
    part.finish = Finish::Own;
    let report = swap(&mut target, &donor, &[part]).unwrap();
    assert_eq!(report.lods[0].records, 2);
    let model = CarModel::read(&target).unwrap();
    for r in 0..model.lods[0].records.len() {
        for tri in model.triangles(0, r).unwrap() {
            assert!(tri.iter().all(|&v| v < 65_536));
        }
    }
    assert_eq!(report.lods[0].added, big_tris.len());
}

#[test]
fn swap_of_a_livery_carries_the_target_paint_coordinates() {
    let mut target = build(&[standard_lod(0.0)]);
    let donor = build(&[standard_lod(0.0)]);
    let part = Part::new(Slot::Chassis);
    swap(&mut target, &donor, &[part]).unwrap();
    let after = CarModel::read(&target).unwrap();
    let body = after.lods[0].records.len() - 1;
    assert_eq!(after.lods[0].records[body].name, "body");
    let got = after.record_vertices(0, body).unwrap();
    assert!(!got.is_empty());
    for v in &got {
        assert!(
            (v.uv[0] - (v.pos[0] * 0.1 + 0.5)).abs() < 1e-3,
            "uv {:?} for {:?}",
            v.uv,
            v.pos
        );
        assert!(
            (v.uv[1] - (v.pos[2] * 0.1 + 0.5)).abs() < 1e-3,
            "uv {:?} for {:?}",
            v.uv,
            v.pos
        );
    }
}

/// `standard_lod` with the record names of a season car, whose first record has an atlas of its own.
fn season_lod() -> SynthLod {
    let mut lod = standard_lod(0.0);
    for (record, name) in lod.records.iter_mut().zip([
        "swofty_fv_paint_01",
        "swofty_fv_paint_02",
        "swofty_fv_part_01",
        "swofty_fv_sw_carbon_tile_4",
    ]) {
        record.0 = name.into();
    }
    lod.records.swap(0, 2);
    lod
}

#[test]
fn a_season_car_wears_its_livery_on_the_largest_painted_record() {
    let name = |lod| carry::paint_name(&CarModel::read(&build(&[lod])).unwrap()).unwrap();
    assert_eq!(name(season_lod()).as_deref(), Some("swofty_fv_paint_01"));
    assert_eq!(name(standard_lod(0.0)).as_deref(), Some("body"));
}

#[test]
fn a_season_car_takes_a_part_in_its_paint_and_carbon() {
    let mut target = build(&[season_lod()]);
    let mut lod = standard_lod(0.0);
    lod.records[1].0 = "body".into();
    let donor = build(&[lod]);
    swap(
        &mut target,
        &donor,
        &[Part::new(Slot::FrontWing), Part::new(Slot::RearWing)],
    )
    .unwrap();
    let after = CarModel::read(&target).unwrap();
    let names: Vec<&str> = after.lods[0].records[4..]
        .iter()
        .map(|r| r.name.as_str())
        .collect();
    assert_eq!(names, ["swofty_fv_paint_01", "swofty_fv_sw_carbon_tile_4"]);
}

#[test]
fn a_game_car_takes_a_season_cars_painted_part_in_its_paint() {
    let mut target = build(&[standard_lod(0.0)]);
    let donor = build(&[season_lod()]);
    swap(&mut target, &donor, &[Part::new(Slot::FrontWing)]).unwrap();
    let after = CarModel::read(&target).unwrap();
    assert_eq!(after.lods[0].records[4].name, "body");
}

#[test]
fn carried_triangle_spanning_two_islands_stays_on_one() {
    let corner = |pos: [f32; 3], uv: [f32; 2]| Vertex {
        pos,
        normal: [0.0, 1.0, 0.0],
        tangent: [1.0, 0.0, 0.0, 1.0],
        uv: [uv[0], uv[1], 0.5, 0.5],
        uv1: [0.25, 0.75, 0.0, 0.0],
        bone: SAFETY,
        extra: [0, 0, 0],
    };
    let body = SynthLod {
        records: vec![("body".into(), vec![[0, 1, 2], [3, 4, 5]])],
        verts: vec![
            corner([0.0, 0.0, 0.0], [0.1, 0.1]),
            corner([0.2, 0.0, 0.0], [0.3, 0.1]),
            corner([0.0, 0.0, 0.2], [0.1, 0.3]),
            corner([0.2, 0.0, 0.0], [0.7, 0.1]),
            corner([0.0, 0.0, 0.2], [0.5, 0.3]),
            corner([0.2, 0.0, 0.2], [0.7, 0.3]),
        ],
    };
    let car = build(&[body]);
    let model = CarModel::read(&car).unwrap();
    let paint = carry::CarryRef::new(&model).unwrap();
    let p = [[0.05, 0.0, 0.05], [0.19, 0.0, 0.19], [0.0, 0.0, 0.15]];
    let n = [[0.0, 1.0, 0.0]; 3];
    let out = paint.triangle(p, n).unwrap();
    let uv = |k: usize| (out[k].uv[0] as f64, out[k].uv[1] as f64);
    let (a, b, c) = (uv(0), uv(1), uv(2));
    let uv_area = 0.5 * ((b.0 - a.0) * (c.1 - a.1) - (b.1 - a.1) * (c.0 - a.0)).abs();
    let e1 = [p[1][0] - p[0][0], p[1][2] - p[0][2]];
    let e2 = [p[2][0] - p[0][0], p[2][2] - p[0][2]];
    let area3 = 0.5 * (e1[0] * e2[1] - e1[1] * e2[0]).abs();
    let ratio = uv_area / area3;
    assert!(
        (0.5..=2.0).contains(&ratio),
        "uv area {uv_area} against 3D area {area3}"
    );
    let us = [a.0, b.0, c.0];
    let (lo, hi) = (
        us.iter().cloned().fold(f64::MAX, f64::min),
        us.iter().cloned().fold(f64::MIN, f64::max),
    );
    assert!(
        !(lo < 0.35 && hi > 0.45),
        "the triangle crosses the gap between islands: {us:?}"
    );
}

#[test]
fn box_and_sphere_hold_every_stored_position() {
    let mut target = build(&[standard_lod(0.0)]);
    let donor = build(&[standard_lod(3.0)]);
    let mut part = Part::new(Slot::FrontWing);
    part.finish = Finish::Own;
    swap(&mut target, &donor, &[part]).unwrap();
    let model = target.fragment(&format!("{STEM}?model"), 0).unwrap();
    let f = |at: usize| f32::from_le_bytes(model[at..at + 4].try_into().unwrap());
    let (lo, hi) = ([f(0x24), f(0x28), f(0x2c)], [f(0x30), f(0x34), f(0x38)]);
    let read = CarModel::read(&target).unwrap();
    let mut checked = 0;
    for r in 0..read.lods[0].records.len() {
        for v in read.record_vertices(0, r).unwrap() {
            checked += 1;
            for k in 0..3 {
                assert!(
                    v.pos[k] >= lo[k] - 1e-5 && v.pos[k] <= hi[k] + 1e-5,
                    "{:?} outside {lo:?}..{hi:?}",
                    v.pos
                );
            }
        }
    }
    assert!(checked > 0);
}

impl CarModel {
    fn bone_position_z(&self, bone: u16) -> f32 {
        let node = self.bones[bone as usize];
        geom::world(&self.nodes, node).unwrap().apply([0.0; 3])[2] as f32
    }
}

fn snapshot(car: &MemCar) -> Vec<(String, Vec<Vec<u8>>)> {
    car.res.iter().map(|r| (r.0.clone(), r.2.clone())).collect()
}

/// The triangles of a level that are not degenerate, over every record.
fn real_tris(model: &CarModel, level: usize) -> usize {
    (0..model.lods[level].records.len())
        .map(|r| {
            model
                .triangles(level, r)
                .unwrap()
                .iter()
                .filter(|c| c[0] != c[1] && c[1] != c[2] && c[0] != c[2])
                .count()
        })
        .sum()
}

#[test]
fn remove_drops_the_slot_and_keeps_everything_else() {
    let mut target = build(&[standard_lod(0.0), standard_lod(0.0)]);
    let before = snapshot(&target);
    let report = remove(&mut target, &[Slot::FrontWing]).unwrap();
    assert_eq!(report.lods.len(), 2);
    assert!(report.lods.iter().all(|l| l.removed == 1 && l.added == 0));
    let model = CarModel::read(&target).unwrap();
    let total = real_tris(&model, 0);
    assert_eq!(total, 4);
    let wing = model.lods[0]
        .records
        .iter()
        .position(|r| r.name == "wing")
        .unwrap();
    assert_eq!(model.lods[0].records[wing].count, 3);
    let left = model.triangles(0, wing).unwrap();
    assert!(left.iter().all(|c| c[0] == c[1] && c[1] == c[2]), "{left:?}");
    let original = CarModel::read(&build(&[standard_lod(0.0), standard_lod(0.0)])).unwrap();
    assert_eq!(model.lods[0].records[0], original.lods[0].records[0]);
    for (name, frags) in &before {
        if name.contains("?lod=all&ib=") {
            let now = target.fragment(name, 1).unwrap();
            assert!(now.starts_with(&frags[1]), "{name} lost indices it had");
        } else if name.contains("?lod=all") {
            assert_eq!(&target.fragment(name, 1).unwrap(), &frags[1], "{name} changed");
        }
    }
}

#[test]
fn remove_of_a_joined_part_changes_nothing() {
    let mut target = build(&[standard_lod(0.0), standard_lod(0.0)]);
    let before = snapshot(&target);
    assert!(remove(&mut target, &[Slot::FrontWing, Slot::Halo]).is_err());
    assert_eq!(snapshot(&target), before);
}

#[test]
fn swap_that_fails_midway_changes_nothing() {
    let mut target = build(&[standard_lod(0.0), standard_lod(0.0)]);
    let before = snapshot(&target);
    let donor = build(&[standard_lod(0.5), standard_lod(0.5)]);
    let mut wing = Part::new(Slot::FrontWing);
    wing.finish = Finish::Own;
    let halo = Part::new(Slot::Halo);
    assert!(swap(&mut target, &donor, &[wing, halo]).is_err());
    assert_eq!(snapshot(&target), before);
}

fn uv1_of_last_record(car: &MemCar) -> Vec<[f32; 4]> {
    let model = CarModel::read(car).unwrap();
    let last = model.lods[0].records.len() - 1;
    model
        .record_vertices(0, last)
        .unwrap()
        .iter()
        .map(|v| v.uv1)
        .collect()
}

fn assert_uv1_near(got: &[[f32; 4]], want: [f32; 4]) {
    assert!(!got.is_empty());
    for uv in got {
        for k in 0..4 {
            assert!((uv[k] - want[k]).abs() < 1e-4, "{uv:?} is not {want:?}");
        }
    }
}

#[test]
fn a_part_from_unorm_texcoord_one_is_written_in_a_half_float_target() {
    let mut target = build_with(&[standard_lod(0.0)], 8);
    let donor = build(&[standard_lod(0.5)]);
    let mut part = Part::new(Slot::FrontWing);
    part.finish = Finish::Own;
    swap(&mut target, &donor, &[part]).unwrap();
    let model = CarModel::read(&target).unwrap();
    assert_eq!(model.buffers[&vb_name(4)].head[1], 8);
    assert_uv1_near(&uv1_of_last_record(&target), [0.25, 0.75, 0.0, 0.0]);
}

#[test]
fn a_part_from_half_float_texcoord_one_is_written_in_a_unorm_target() {
    let mut target = build(&[standard_lod(0.0)]);
    let donor = build_with(&[standard_lod(0.5)], 8);
    let mut part = Part::new(Slot::FrontWing);
    part.finish = Finish::Own;
    swap(&mut target, &donor, &[part]).unwrap();
    let model = CarModel::read(&target).unwrap();
    assert_eq!(model.buffers[&vb_name(4)].head[1], 4);
    assert_uv1_near(&uv1_of_last_record(&target), [0.25, 0.75, 0.0, 0.0]);
}

#[test]
fn a_model_shorter_than_its_node_count_is_an_error_not_a_panic() {
    let mut car = build(&[standard_lod(0.0)]);
    car.res
        .iter_mut()
        .find(|r| r.0 == format!("{STEM}?model"))
        .unwrap()
        .2[0]
        .truncate(5);
    assert!(CarModel::read(&car).is_err());
}

#[test]
fn a_mesh_whose_name_table_is_past_the_end_is_an_error_not_a_panic() {
    let mut car = build(&[standard_lod(0.0)]);
    let mesh = car.res.iter_mut().find(|r| r.0 == mesh_name(0)).unwrap();
    mesh.2[0][20..24].copy_from_slice(&0xFFFF_FF00u32.to_le_bytes());
    assert!(CarModel::read(&car).is_err());
}

#[test]
fn an_index_buffer_shorter_than_its_count_is_an_error_not_a_panic() {
    let car = ray_car(&[standard_lod(0.0)]);
    let mut model = CarModel::read(&car).unwrap();
    let name = model.lods[0].refs.last().unwrap().clone();
    model.buffers.get_mut(&name).unwrap().data.truncate(4);
    assert!(model.check_rays().is_err());
    assert!(model.triangles(0, 0).is_err());
}

#[test]
fn a_position_stream_shorter_than_its_count_is_an_error_not_a_panic() {
    let car = ray_car(&[standard_lod(0.0)]);
    let mut model = CarModel::read(&car).unwrap();
    let name = model.lods[0].refs[0].clone();
    model.buffers.get_mut(&name).unwrap().data.truncate(6);
    assert!(model.check_rays().is_err());
    assert!(model.record_vertices(0, 0).is_err());
}

#[test]
fn a_record_past_its_vertex_buffer_is_an_error_not_a_huge_allocation() {
    let car = build(&[standard_lod(0.0)]);
    let mut model = CarModel::read(&car).unwrap();
    model.lods[0].records[1].base = 1_000_000;
    assert!(model.record_vertices(0, 1).is_err());
}

#[test]
fn a_record_count_past_the_index_buffer_is_an_error_not_a_huge_allocation() {
    let car = build(&[standard_lod(0.0)]);
    let mut model = CarModel::read(&car).unwrap();
    model.lods[0].records[0].count = 3_000_000_000;
    assert!(model.triangles(0, 0).is_err());
}

#[test]
fn an_index_stride_other_than_two_or_four_is_an_error_not_a_panic() {
    let car = ray_car(&[standard_lod(0.0)]);
    let mut model = CarModel::read(&car).unwrap();
    let name = model.lods[0].refs.last().unwrap().clone();
    model.buffers.get_mut(&name).unwrap().head[1] = 3;
    assert!(model.triangles(0, 0).is_err());
    assert!(model.check_rays().is_err());
}

/// `standard_lod`'s body, its two triangles on separate halves of a sheet.
fn layout_file() -> Vec<u8> {
    let tris = [
        (
            [[-0.5, 0.5, -1.0], [0.5, 0.5, -1.0], [0.5, 0.5, 1.0]],
            [[0.0, 0.0], [0.4, 0.0], [0.4, 0.8]],
        ),
        (
            [[-0.5, 0.5, -1.0], [0.5, 0.5, 1.0], [-0.5, 0.5, 1.0]],
            [[0.5, 0.0], [0.9, 0.8], [0.5, 0.8]],
        ),
    ];
    let mut out = b"SWPL".to_vec();
    out.extend(1u32.to_le_bytes());
    out.extend(2u32.to_le_bytes());
    for (p, uv) in tris {
        out.extend(
            p.iter()
                .flatten()
                .chain(uv.iter().flatten())
                .flat_map(|v: &f32| v.to_le_bytes()),
        );
    }
    out
}

#[test]
fn repaint_lays_the_painted_body_out_anew_and_keeps_its_shape() {
    let mut car = build(&[standard_lod(0.0)]);
    let before = CarModel::read(&car).unwrap();
    let laid = repaint(&mut car, &Layout::parse(&layout_file()).unwrap(), [0.125, 0.25]).unwrap();
    assert_eq!(laid, 2);
    let after = CarModel::read(&car).unwrap();
    assert_eq!(real_tris(&after, 0), real_tris(&before, 0));
    let record = after.lods[0].records.len() - 1;
    assert_eq!(after.lods[0].records[record].name, "body");
    let verts = after.record_vertices(0, record).unwrap();
    assert_eq!(verts.len(), 6, "the shared edge is split between the two halves");
    for (tri, half) in after.triangles(0, record).unwrap().iter().zip([0.0f32, 0.5]) {
        for &v in tri {
            let v = verts[v as usize];
            let want = [half + (v.pos[0] + 0.5) * 0.4, (v.pos[2] + 1.0) * 0.4, 0.125, 0.25];
            for (got, want) in v.uv.iter().zip(want) {
                assert!((got - want).abs() < 1e-3, "{:?} for {:?}", v.uv, v.pos);
            }
        }
    }
}

#[test]
fn a_damaged_paint_layout_is_refused() {
    let good = layout_file();
    assert!(Layout::parse(&good).is_ok());
    assert!(Layout::parse(&good[..good.len() - 1]).is_err());
    assert!(Layout::parse(b"SWPL").is_err());
    let mut endless = good.clone();
    endless[12..16].copy_from_slice(&f32::NAN.to_le_bytes());
    assert!(Layout::parse(&endless).is_err());
}

#[test]
fn compacting_takes_out_what_swaps_left_and_draws_the_same_car() {
    let lods = [standard_lod(0.0), standard_lod(0.0)];
    let mut car = ray_car(&lods);
    let donor = ray_car(&[standard_lod(0.5), standard_lod(0.5)]);
    let stock = index_counts(&car).unwrap();
    let old = car.fragment(&ib_name(), 1).unwrap();
    for _ in 0..4 {
        swap(&mut car, &donor, &[Part::new(Slot::FrontWing)]).unwrap();
    }
    let drawn = |car: &MemCar| {
        let m = CarModel::read(car).unwrap();
        m.check_rays().unwrap();
        (0..m.lods.len())
            .flat_map(|l| (0..m.lods[l].records.len()).map(move |r| (l, r)))
            .map(|(l, r)| m.triangles(l, r).unwrap())
            .collect::<Vec<_>>()
    };
    let (before, count) = (drawn(&car), index_counts(&car).unwrap()[&ib_name()]);
    let freed = compact(&mut car, &stock).unwrap();
    assert!(freed > 0);
    assert_eq!(drawn(&car), before);
    assert_eq!(
        index_counts(&car).unwrap()[&ib_name()] as usize,
        count as usize - freed
    );
    assert_eq!(car.fragment(&ib_name(), 1).unwrap()[..old.len()], old[..]);
    assert_eq!(compact(&mut car, &stock).unwrap(), 0);
}

#[test]
fn a_draw_past_what_the_game_can_read_is_refused() {
    let mut car = build(&[standard_lod(0.0)]);
    let stock = index_counts(&car).unwrap();
    let mut model = CarModel::read(&car).unwrap();
    let tri = [[0, 1, 2]];
    let pad = vec![[0, 0, 0]; (INDEX_LIMIT / 3) as usize + 1];
    let held = model.append_indices(0, &pad).unwrap();
    model.lods[0].records[0].first = model.append_indices(0, &tri).unwrap();
    model.lods[0].records[0].count = 3;
    model.lods[0].records[1].first = held;
    model.lods[0].records[1].count = 3 * pad.len() as u32;
    model.lods[0].dirty = true;
    model.write(&mut car).unwrap();
    let before = car.fragment(&mesh_name(0), 0).unwrap();
    assert!(compact(&mut car, &stock).is_err());
    assert_eq!(car.fragment(&mesh_name(0), 0).unwrap(), before);
}

fn part_mesh(level: usize, part: &str) -> String {
    format!("{STEM}?lod={level}&{part}&mesh")
}

/// A mesh of its own for the car's front wing, as the game's cars have it: a slice of the whole car's "wing" record.
fn with_wing_part(car: &mut MemCar) {
    let whole = CarModel::read(car).unwrap();
    let wing = whole.lods[0].records.iter().find(|r| r.name == "wing").unwrap();
    let bytes = mesh_bytes(
        0,
        &[("wing".into(), wing.first, wing.count, wing.base)],
        &decl_for(UNORM16X2 as u32),
    );
    car.res
        .push((part_mesh(0, "frontwing_fl_0"), "GfxMeshRes".into(), vec![bytes]));
}

/// The world corners a part's own mesh draws, by material.
fn part_shape(car: &MemCar, name: &str) -> Vec<(String, Vec<[f32; 3]>)> {
    let mut model = CarModel::read(car).unwrap();
    model.lods[0] = read::read_lod(car, 0, name).unwrap();
    (0..model.lods[0].records.len())
        .map(|r| {
            let verts = model.record_vertices(0, r).unwrap();
            let tris = model.triangles(0, r).unwrap();
            let real = tris.iter().filter(|t| t[0] != t[1]);
            (
                model.lods[0].records[r].name.clone(),
                real.flatten().map(|&v| verts[v as usize].pos).collect(),
            )
        })
        .collect()
}

#[test]
fn a_parts_own_mesh_follows_a_swap_and_a_remove_and_is_left_alone_otherwise() {
    let name = part_mesh(0, "frontwing_fl_0");
    let mut car = ray_car(&[standard_lod(0.0)]);
    with_wing_part(&mut car);
    let stock = index_counts(&car).unwrap();
    let before = car.fragment(&name, 0).unwrap();
    assert_eq!(refresh_parts(&mut car).unwrap(), 0);
    assert_eq!(car.fragment(&name, 0).unwrap(), before);

    swap(
        &mut car,
        &build(&[standard_lod(0.5)]),
        &[Part::new(Slot::FrontWing)],
    )
    .unwrap();
    compact(&mut car, &stock).unwrap();
    assert!(
        part_shape(&car, &name)[0].1.iter().all(|p| p[2] < 0.3),
        "the swap alone leaves the old wing"
    );
    assert_eq!(refresh_parts(&mut car).unwrap(), 1);
    let shape = part_shape(&car, &name);
    assert_eq!(shape.len(), 1);
    assert_eq!(shape[0].1.len(), 3);
    assert!(shape[0].1.iter().any(|p| (p[2] - 0.7).abs() < 1e-3), "{shape:?}");
    assert_eq!(refresh_parts(&mut car).unwrap(), 0);

    remove(&mut car, &[Slot::FrontWing]).unwrap();
    compact(&mut car, &stock).unwrap();
    refresh_parts(&mut car).unwrap();
    assert!(
        part_shape(&car, &name)
            .iter()
            .all(|(_, corners)| corners.is_empty())
    );
}

#[test]
fn a_part_with_an_empty_mesh_is_left_alone_until_the_car_draws_it() {
    let name = part_mesh(0, "frontwing_fl_0");
    let mut car = build(&[standard_lod(0.0)]);
    let shell: Vec<u8> = [0u32; 19].iter().flat_map(|w| w.to_le_bytes()).collect();
    car.res.push((name.clone(), "GfxMeshRes".into(), vec![shell]));
    assert_eq!(refresh_parts(&mut car).unwrap(), 1);
    assert_eq!(part_shape(&car, &name)[0].1.len(), 3);

    remove(&mut car, &[Slot::FrontWing]).unwrap();
    let shell: Vec<u8> = [0u32; 19].iter().flat_map(|w| w.to_le_bytes()).collect();
    car.set_fragment(&name, 0, shell.clone()).unwrap();
    assert_eq!(refresh_parts(&mut car).unwrap(), 0);
    assert_eq!(car.fragment(&name, 0).unwrap(), shell);
}

/// The world triangles of every record called `name` on `level`, corner by corner, without degenerate ones.
fn world_tris(model: &CarModel, level: usize, name: &str) -> Vec<[[f64; 3]; 3]> {
    let mut out = Vec::new();
    for (record, r) in model.lods[level].records.iter().enumerate() {
        if r.name != name {
            continue;
        }
        let verts = model.record_vertices(level, record).unwrap();
        for t in model.triangles(level, record).unwrap() {
            if t[0] == t[1] || t[1] == t[2] || t[0] == t[2] {
                continue;
            }
            out.push(t.map(|c| {
                let v = &verts[c as usize];
                model.world_point(v.bone as usize, v.pos).unwrap()
            }));
        }
    }
    out
}

#[test]
fn shape_moves_its_slot_on_every_level_and_nothing_else() {
    let mut car = build(&[standard_lod(0.0), standard_lod(0.0)]);
    let before = CarModel::read(&car).unwrap();
    let mut place = Step::new(Tool::Place, Reach::Slots(vec![Slot::FrontWing]));
    place.move_ = [0.0, 0.25, 0.0];
    let changed = reshape(&mut car, &[place]).unwrap();
    assert!(changed > 0);
    let after = CarModel::read(&car).unwrap();
    for level in 0..2 {
        assert_eq!(
            world_tris(&after, level, "body"),
            world_tris(&before, level, "body"),
            "body on level {level}"
        );
        assert_eq!(
            world_tris(&after, level, "rear"),
            world_tris(&before, level, "rear"),
            "rear wing on level {level}"
        );
        let wing_before = world_tris(&before, level, "wing");
        let wing_after = world_tris(&after, level, "wing");
        assert_eq!(wing_before.len(), wing_after.len());
        for (a, b) in wing_before.iter().zip(&wing_after) {
            for k in 0..3 {
                assert!(
                    (b[k][1] - a[k][1] - 0.25).abs() < 1e-5,
                    "level {level}: {a:?} -> {b:?}"
                );
                assert!((b[k][0] - a[k][0]).abs() < 1e-5 && (b[k][2] - a[k][2]).abs() < 1e-5);
            }
        }
    }
}

#[test]
fn shape_grows_the_model_box_to_hold_what_it_moved() {
    let mut car = build(&[standard_lod(0.0)]);
    let mut place = Step::new(Tool::Place, Reach::Slots(vec![Slot::FrontWing]));
    place.move_ = [0.0, 0.0, 3.0];
    reshape(&mut car, &[place]).unwrap();
    let model = CarModel::read(&car).unwrap();
    let (_, lo, hi) = model.model_bounds().unwrap();
    for record in 0..model.lods[0].records.len() {
        for v in model.record_vertices(0, record).unwrap() {
            for k in 0..3 {
                assert!(
                    v.pos[k] >= lo[k] - 1e-5 && v.pos[k] <= hi[k] + 1e-5,
                    "{:?}",
                    v.pos
                );
            }
        }
    }
}

#[test]
fn shape_with_no_steps_changes_nothing() {
    let mut car = build(&[standard_lod(0.0)]);
    let before = snapshot(&car);
    assert_eq!(reshape(&mut car, &[]).unwrap(), 0);
    assert_eq!(snapshot(&car), before);
}

#[test]
fn shape_everything_moves_all_pieces_but_the_steering_wheel() {
    let mut car = build(&[standard_lod(0.0), standard_lod(0.0)]);
    let before = CarModel::read(&car).unwrap();
    let mut grab = Step::new(Tool::Grab, Reach::Everything);
    grab.move_ = [0.0, 0.0, 0.5];
    grab.dabs = vec![Dab {
        p: [0.0, 0.0, 0.0],
        n: [0.0, 1.0, 0.0],
    }];
    grab.radius = 10.0;
    reshape(&mut car, &[grab]).unwrap();
    let after = CarModel::read(&car).unwrap();
    for level in 0..2 {
        for name in ["body", "wing", "wheel", "rear"] {
            let (a, b) = (world_tris(&before, level, name), world_tris(&after, level, name));
            assert_eq!(a.len(), b.len(), "{name} on level {level}");
            for (x, y) in a.iter().zip(&b) {
                for k in 0..3 {
                    assert!(y[k][2] - x[k][2] > 0.0, "{name}: {x:?} {y:?}");
                }
            }
        }
    }
}

fn swmd(tris: &[([[f32; 6]; 3], bool)]) -> Vec<u8> {
    let painted = tris.iter().filter(|t| t.1).count();
    let mut out = b"SWMD".to_vec();
    out.extend(1u32.to_le_bytes());
    out.extend((tris.len() as u32).to_le_bytes());
    out.extend((painted as u32).to_le_bytes());
    for (corners, _) in tris {
        for corner in corners {
            for v in corner {
                out.extend(v.to_le_bytes());
            }
        }
    }
    out
}

/// A small triangle at `at` with its corners' normals up, so its winding faces up too.
fn flat_tri(at: [f32; 3]) -> [[f32; 6]; 3] {
    let up = [0.0, 1.0, 0.0];
    [
        [at[0], at[1], at[2], up[0], up[1], up[2]],
        [at[0] + 0.1, at[1], at[2], up[0], up[1], up[2]],
        [at[0], at[1], at[2] + 0.1, up[0], up[1], up[2]],
    ]
}

/// The standard car with a carbon record of one triangle, on the safety cell's bone.
fn carbon_lod() -> SynthLod {
    let mut lod = standard_lod(0.0);
    let base = lod.verts.len() as u32;
    lod.verts.extend([
        vertex([0.2, 0.4, 0.2], SAFETY),
        vertex([0.3, 0.4, 0.2], SAFETY),
        vertex([0.2, 0.4, 0.3], SAFETY),
    ]);
    lod.records
        .push(("carbon_tile_1".into(), vec![[base, base + 1, base + 2]]));
    lod
}

fn near_tri(tris: &[[[f64; 3]; 3]], want: &[[f64; 3]; 3]) -> bool {
    tris.iter().any(|t| {
        t.iter()
            .all(|c| want.iter().any(|w| (0..3).all(|k| (c[k] - w[k]).abs() < 1e-5)))
    })
}

#[test]
fn model_file_is_read_and_its_refusals_are_in_words() {
    let good = swmd(&[
        (flat_tri([0.0, 0.5, 0.0]), true),
        (flat_tri([0.2, 0.5, 0.0]), false),
    ]);
    let part = ModelPart::parse(&good).unwrap();
    assert_eq!(part.tris.len(), 2);
    assert!(part.tris[0].painted && !part.tris[1].painted);
    let refuse = |bytes: &[u8]| ModelPart::parse(bytes).unwrap_err().to_string();
    let mut magic = good.clone();
    magic[0] = b'X';
    assert!(refuse(&magic).contains("is not a model file"));
    let mut version = good.clone();
    version[4] = 2;
    assert!(refuse(&version).contains("is version 2, not 1"));
    assert!(refuse(&swmd(&[])).contains("has 0 triangles"));
    let mut over = good.clone();
    over[12..16].copy_from_slice(&3u32.to_le_bytes());
    assert!(refuse(&over).contains("at most all of them"));
    assert!(refuse(&good[..good.len() - 4]).contains("is 156 bytes, where 2 triangles take 160"));
    let mut nan = good.clone();
    nan[16..20].copy_from_slice(&f32::NAN.to_le_bytes());
    assert!(refuse(&nan).contains("not finite"));
    let mut far = flat_tri([0.0, 0.5, 0.0]);
    far[1][0] = 11.0;
    assert!(refuse(&swmd(&[(far, false)])).contains("beyond 10 m"));
    let mut skew = flat_tri([0.0, 0.5, 0.0]);
    skew[2][4] = 2.0;
    assert!(refuse(&swmd(&[(skew, false)])).contains("not of unit length"));
}

#[test]
fn model_takes_its_slot_on_every_level_with_paint_and_carbon_where_they_belong() {
    let mut car = build(&[carbon_lod(), carbon_lod()]);
    let before = CarModel::read(&car).unwrap();
    let painted = flat_tri([0.0, 0.5, 0.0]);
    let bare = flat_tri([0.2, 0.5, 0.0]);
    let part = ModelPart::parse(&swmd(&[(painted, true), (bare, false)])).unwrap();
    assert_eq!(fit_model(&mut car, Slot::FrontWing, &part).unwrap(), 2);
    let after = CarModel::read(&car).unwrap();
    let place = |t: [[f32; 6]; 3]| t.map(|c| [c[0] as f64, c[1] as f64, c[2] as f64]);
    for level in 0..2 {
        assert!(world_tris(&after, level, "wing").is_empty(), "level {level}");
        assert_eq!(
            select(&after, level, Slot::FrontWing).unwrap().tris.len(),
            2,
            "level {level}"
        );
        assert_eq!(
            world_tris(&after, level, "wheel"),
            world_tris(&before, level, "wheel")
        );
        assert_eq!(
            world_tris(&after, level, "rear"),
            world_tris(&before, level, "rear")
        );
        let body = world_tris(&after, level, "body");
        assert_eq!(body.len(), world_tris(&before, level, "body").len() + 1);
        assert!(
            near_tri(&body, &place(painted)),
            "level {level}: painted triangle not placed"
        );
        let carbon = world_tris(&after, level, "carbon_tile_1");
        assert_eq!(
            carbon.len(),
            world_tris(&before, level, "carbon_tile_1").len() + 1
        );
        assert!(
            near_tri(&carbon, &place(bare)),
            "level {level}: bare triangle not placed"
        );
        for want in [place(painted), place(bare)] {
            let t = body
                .iter()
                .chain(&carbon)
                .find(|t| near_tri(std::slice::from_ref(t), &want))
                .unwrap();
            let n = geom::cross(geom::sub(t[1], t[0]), geom::sub(t[2], t[0]));
            assert!(
                n[1] > 0.0,
                "level {level}: the model's triangle faces down, {t:?}"
            );
        }
    }
}

#[test]
fn model_needing_carbon_the_car_lacks_is_refused_and_nothing_is_written() {
    let mut car = build(&[standard_lod(0.0)]);
    let before = snapshot(&car);
    let part = ModelPart::parse(&swmd(&[(flat_tri([0.2, 0.5, 0.0]), false)])).unwrap();
    let err = fit_model(&mut car, Slot::FrontWing, &part)
        .unwrap_err()
        .to_string();
    assert!(err.contains("has no carbon record"), "{err}");
    assert_eq!(snapshot(&car), before);
}

#[test]
fn a_model_outside_the_box_grows_the_stored_box_to_hold_it() {
    let mut car = build(&[carbon_lod()]);
    let tri = flat_tri([2.0, 0.5, 0.0]);
    let part = ModelPart::parse(&swmd(&[(tri, false)])).unwrap();
    fit_model(&mut car, Slot::FrontWing, &part).unwrap();
    let model = car.fragment(&format!("{STEM}?model"), 0).unwrap();
    let f = |at: usize| f32::from_le_bytes(model[at..at + 4].try_into().unwrap());
    let (lo, hi) = ([f(0x24), f(0x28), f(0x2c)], [f(0x30), f(0x34), f(0x38)]);
    assert!(hi[0] >= 2.0 && lo[0] <= 2.0, "box x {lo:?} {hi:?}");
    let read = CarModel::read(&car).unwrap();
    let mut checked = 0;
    for r in 0..read.lods[0].records.len() {
        for v in read.record_vertices(0, r).unwrap() {
            checked += 1;
            for k in 0..3 {
                assert!(
                    v.pos[k] >= lo[k] - 1e-5 && v.pos[k] <= hi[k] + 1e-5,
                    "{:?} outside {lo:?}..{hi:?}",
                    v.pos
                );
            }
        }
    }
    assert!(checked > 0);
}

#[test]
fn a_painted_model_triangle_shows_its_own_place_on_the_paint_layout() {
    let mut car = build(&[carbon_lod()]);
    let tri = flat_tri([0.0, 2.0, 0.0]);
    let part = ModelPart::parse(&swmd(&[(tri, true)])).unwrap();
    fit_model(&mut car, Slot::FrontWing, &part).unwrap();
    let places = [[0.6f32, 0.1], [0.7, 0.1], [0.6, 0.2]];
    let mut layout = layout_file();
    layout[8..12].copy_from_slice(&3u32.to_le_bytes());
    let corners = tri.iter().flat_map(|c| c[..3].to_vec());
    layout.extend(
        corners
            .chain(places.into_iter().flatten())
            .flat_map(f32::to_le_bytes),
    );
    repaint(&mut car, &Layout::parse(&layout).unwrap(), [0.125, 0.25]).unwrap();
    let after = CarModel::read(&car).unwrap();
    let shown = (0..after.lods[0].records.len()).any(|r| {
        let verts = after.record_vertices(0, r).unwrap();
        after.lods[0].records[r].name == "body"
            && after.triangles(0, r).unwrap().into_iter().any(|t| {
                places.iter().all(|p| {
                    t.iter().any(|v| {
                        let want = [p[0], p[1], 0.125, 0.25];
                        let uv = verts[*v as usize].uv;
                        uv.iter().zip(want).all(|(got, want)| (got - want).abs() < 1e-3)
                    })
                })
            })
    });
    assert!(shown, "no body triangle lies where the layout puts the model's");
}
