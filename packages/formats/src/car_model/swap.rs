use std::collections::{BTreeMap, BTreeSet, HashMap};

use super::carry::{self, CarryRef};
use super::geom::{self, Affine, M3, V3};
use super::rays;
use super::slots::{Found, Selection, Slot, chassis_rule, node_point, select, select_with};
use super::{CarFile, CarModel, Record, Vertex};
use crate::{Error, Result};

/// How the painted or bare surface of a swapped part is finished.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub enum Finish {
    /// The part takes the target's paint: its body vertices get the target's texture coordinates.
    #[default]
    Livery,
    /// The part is bare carbon: its records bind to the target's carbon slot and keep the source's coordinates.
    Carbon,
    /// The part keeps the source's coordinates and materials; the caller binds the materials in `Report::own_materials`.
    Own,
}

/// One part to take from the source car. Defaults: no offset, scale 1, no rotation, `Finish::Livery`.
#[derive(Debug, Clone, PartialEq)]
pub struct Part {
    pub slot: Slot,
    /// Metres, along the car's axes, after the part is anchored.
    pub offset: [f32; 3],
    pub scale: [f32; 3],
    /// Degrees about x, then y, then z.
    pub rotate: [f32; 3],
    pub finish: Finish,
}

impl Part {
    pub fn new(slot: Slot) -> Self {
        Self {
            slot,
            offset: [0.0; 3],
            scale: [1.0; 3],
            rotate: [0.0; 3],
            finish: Finish::Livery,
        }
    }
}

/// What one part did on one detail level.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct LodReport {
    pub slot: Slot,
    pub level: usize,
    /// The source level the part came from: the same level, or the nearest finer one the source has.
    pub source_level: usize,
    pub target_found: Found,
    pub source_found: Found,
    pub removed: usize,
    pub added: usize,
    /// New records written for the part, more than one when a record was split at 65,536 vertices.
    pub records: usize,
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct Report {
    pub lods: Vec<LodReport>,
    /// Part models (`.idf&<part>?model`) of the car whose parts were swapped. They are not changed, so they now
    /// hold the target's own shapes while the main model holds the new ones.
    pub part_models_differ: Vec<String>,
    /// Source material slot names a `Finish::Own` part uses, which the caller must bind on the target.
    pub own_materials: Vec<String>,
    /// Source records, as `level N: name`, that the part dropped because the target level has no record of that name
    /// or stream layout to take them. Their triangles were removed from the target and not added back.
    pub skipped: Vec<String>,
    /// Levels, as `level N: slot`, where the slot has triangles on level 0 but none on this level, so nothing was
    /// taken from the target there.
    pub emptied: Vec<String>,
    /// Lines for things the caller should know: a level over its triangle budget that the target was not over, and
    /// hands that could not be moved with the steering wheel.
    pub notes: Vec<String>,
}

/// The most triangles a game car has on each detail level, 0 to 6.
pub const BUDGET: [usize; 7] = [252_000, 158_000, 118_000, 52_000, 25_500, 12_000, 13_500];

pub(super) const MAX_PIECE: usize = 65_535;

/// Puts `parts` of `source` onto `target`, changing only the records and buffers of those parts. The target's
/// slot triangles are dropped on every detail level, the source's are added at the anchor of the slot, and
/// the written archive keeps every other resource as it was.
pub fn swap(target: &mut dyn CarFile, source: &dyn CarFile, parts: &[Part]) -> Result<Report> {
    let mut model = CarModel::read(&*target)?;
    let donor = CarModel::read(source)?;
    let before = level_triangles(&model)?;
    let carry = if parts.iter().any(|p| p.finish == Finish::Livery) {
        Some(CarryRef::new(&model)?)
    } else {
        None
    };
    let mut report = Report::default();
    let rules = parts
        .iter()
        .map(|p| chassis_rule(&model, p.slot))
        .collect::<Result<Vec<_>>>()?;
    for (part, rule) in parts.iter().zip(rules) {
        apply_part(&mut model, &donor, part, rule, carry.as_ref(), &mut report)?;
    }
    if !parts.is_empty() {
        model.refresh_bounds()?;
    }
    let renders = if parts.iter().any(|p| p.slot == Slot::SteeringWheel) {
        move_hands(target, &mut model, &donor, &mut report)?
    } else {
        Vec::new()
    };
    report
        .notes
        .extend(over_budget(&before, &level_triangles(&model)?));
    report.part_models_differ = part_models(&target.names(), &model.stem, parts);
    model.write(target)?;
    for (name, bytes) in renders {
        target.set_fragment(&name, 0, bytes)?;
    }
    Ok(report)
}

/// The triangles of each detail level that are not degenerate.
fn level_triangles(model: &CarModel) -> Result<Vec<usize>> {
    (0..model.lods.len())
        .map(|level| {
            let mut total = 0;
            for r in 0..model.lods[level].records.len() {
                total += model
                    .triangles(level, r)?
                    .iter()
                    .filter(|c| c[0] != c[1] && c[1] != c[2] && c[0] != c[2])
                    .count();
            }
            Ok(total)
        })
        .collect()
}

/// A note for each level the car now has over its budget, where the target was not over it before.
pub(crate) fn over_budget(before: &[usize], after: &[usize]) -> Vec<String> {
    after
        .iter()
        .enumerate()
        .filter_map(|(level, &now)| {
            let limit = *BUDGET.get(level)?;
            let was = before.get(level).copied().unwrap_or(0);
            (now > limit && was <= limit).then(|| {
                format!("level {level}: {now} triangles, over the {limit} budget; the target had {was}")
            })
        })
        .collect()
}

/// The translation a hand needs in its parent's space so that it sits in the steering wheel's space as the source's
/// hand does in the source's. `src_hand` is the hand's origin in the source's world, and `dst_parent` is the world
/// transform of the hand's parent in the target, or `None` when it has none.
pub(crate) fn hand_translation(
    src_steer: &Affine,
    src_hand: V3,
    dst_steer: &Affine,
    dst_parent: Option<&Affine>,
) -> Result<V3> {
    let local = src_steer.invert(src_hand)?;
    let desired = dst_steer.apply(local);
    match dst_parent {
        Some(parent) => parent.invert(desired),
        None => Ok(desired),
    }
}

/// Moves the target's two hands with its steering wheel as the source's hands sit with theirs. The node
/// translations are written into the model here, and the returned `?render` resources take the same values.
fn move_hands(
    target: &mut dyn CarFile,
    model: &mut CarModel,
    donor: &CarModel,
    report: &mut Report,
) -> Result<Vec<(String, Vec<u8>)>> {
    let mut renders = Vec::new();
    let steer_src = donor.nodes.iter().position(|n| n.name == "steering_wheel");
    let steer_dst = model.nodes.iter().position(|n| n.name == "steering_wheel");
    for hand in ["d_lhand_dummy", "d_rhand_dummy"] {
        let src_hand = donor.nodes.iter().position(|n| n.name == hand);
        let dst_hand = model.nodes.iter().position(|n| n.name == hand);
        let (Some(ss), Some(sd), Some(hs), Some(hd)) = (steer_src, steer_dst, src_hand, dst_hand) else {
            report.notes.push(format!(
                "{hand}: the hand or the steering wheel is missing on one car, so the hands stay where they were"
            ));
            continue;
        };
        let src_steer = geom::world(&donor.nodes, ss)?;
        let src_hand = geom::world(&donor.nodes, hs)?.apply([0.0; 3]);
        let dst_steer = geom::world(&model.nodes, sd)?;
        let parent = model.nodes[hd].parent;
        let dst_parent = if parent >= 0 {
            Some(geom::world(&model.nodes, parent as usize)?)
        } else {
            None
        };
        let t = hand_translation(&src_steer, src_hand, &dst_steer, dst_parent.as_ref())?;
        let new = t.map(|x| x as f32);
        let old = model.nodes[hd].t;
        let render = format!("{}?render", model.stem);
        let mut bytes = match renders.iter().position(|(name, _)| *name == render) {
            Some(k) => std::mem::take(&mut renders[k].1),
            None => target.fragment(&render, 0)?,
        };
        let pattern: Vec<u8> = old.iter().flat_map(|x| x.to_le_bytes()).collect();
        let hits: Vec<usize> = bytes
            .windows(pattern.len())
            .enumerate()
            .filter(|(_, w)| *w == pattern.as_slice())
            .map(|(i, _)| i)
            .collect();
        let [at] = hits.as_slice() else {
            return Err(Error::Format(format!(
                "{}: the translation of {hand} is found {} times in its render copy, not once",
                model.stem,
                hits.len()
            )));
        };
        let new_bytes: Vec<u8> = new.iter().flat_map(|x| x.to_le_bytes()).collect();
        bytes[*at..*at + new_bytes.len()].copy_from_slice(&new_bytes);
        model.set_node_t(hd, new)?;
        match renders.iter().position(|(name, _)| *name == render) {
            Some(k) => renders[k].1 = bytes,
            None => renders.push((render, bytes)),
        }
    }
    Ok(renders)
}

/// Drops the triangles of `slots` from every detail level of `target` and adds nothing. A record left with no
/// triangles keeps its place with an empty index range at the end of the index buffer, as `swap` leaves it. The
/// nodes, bones and buffers are unchanged. A slot the car has joined to its body is an error, and then nothing is
/// written.
pub fn remove(target: &mut dyn CarFile, slots: &[Slot]) -> Result<Report> {
    let mut model = CarModel::read(&*target)?;
    let mut report = Report::default();
    let before = level_triangles(&model)?;
    let rules = slots
        .iter()
        .map(|&s| chassis_rule(&model, s))
        .collect::<Result<Vec<_>>>()?;
    for (&slot, rule) in slots.iter().zip(rules) {
        let mut level0_has = false;
        for level in 0..model.lods.len() {
            let sel = select_with(&model, level, slot, rule)?;
            if level == 0 {
                level0_has = !sel.tris.is_empty();
            }
            note_emptied(&mut report, level0_has, &sel, slot, level);
            let removed = remove_tris(&mut model, level, &sel)?;
            if removed > 0 {
                model
                    .lods
                    .get_mut(level)
                    .ok_or_else(|| Error::Format("a detail level is missing".into()))?
                    .dirty = true;
            }
            report.lods.push(LodReport {
                slot,
                level,
                source_level: level,
                target_found: sel.found,
                source_found: sel.found,
                removed,
                added: 0,
                records: 0,
            });
        }
    }
    report
        .notes
        .extend(over_budget(&before, &level_triangles(&model)?));
    model.write(target)?;
    Ok(report)
}

fn part_models(names: &[String], stem: &str, parts: &[Part]) -> Vec<String> {
    let prefix = format!("{stem}&");
    names
        .iter()
        .filter(|n| n.starts_with(&prefix) && n.ends_with("?model"))
        .filter(|n| {
            let part = &n[prefix.len()..n.len() - "?model".len()];
            parts.iter().any(|p| p.slot.takes(part))
        })
        .cloned()
        .collect()
}

fn apply_part(
    model: &mut CarModel,
    donor: &CarModel,
    part: &Part,
    chassis: bool,
    carry: Option<&CarryRef>,
    report: &mut Report,
) -> Result<()> {
    let placer = Placer::new(model, donor, part)?;
    let mut level0_has = false;
    for level in 0..model.lods.len() {
        let source_level = level.min(donor.lods.len().saturating_sub(1));
        let target_sel = select_with(model, level, part.slot, chassis)?;
        if level == 0 {
            level0_has = !target_sel.tris.is_empty();
        }
        note_emptied(report, level0_has, &target_sel, part.slot, level);
        let source_sel = select(donor, source_level, part.slot)?;
        let removed = remove_tris(model, level, &target_sel)?;
        let (added, records) = add_part(
            model,
            donor,
            level,
            source_level,
            part,
            &source_sel,
            carry,
            &placer,
            report,
        )?;
        if removed > 0 || added > 0 {
            model
                .lods
                .get_mut(level)
                .ok_or_else(|| Error::Format("a detail level is missing".into()))?
                .dirty = true;
        }
        report.lods.push(LodReport {
            slot: part.slot,
            level,
            source_level,
            target_found: target_sel.found,
            source_found: source_sel.found,
            removed,
            added,
            records,
        });
    }
    Ok(())
}

fn note_emptied(report: &mut Report, level0_has: bool, sel: &Selection, slot: Slot, level: usize) {
    if level > 0 && level0_has && sel.tris.is_empty() {
        report.emptied.push(format!("level {level}: {}", slot.name()));
    }
}

/// Drops the selected triangles of `level` from their records. Each record keeps its place and gets its kept
/// triangles appended to the index buffer. Its ray tracing ranges follow the triangles they held. A range left with
/// none points at a degenerate triangle, which is appended when needed.
pub(super) fn remove_tris(model: &mut CarModel, level: usize, sel: &Selection) -> Result<usize> {
    let mut by_record: BTreeMap<usize, BTreeSet<usize>> = BTreeMap::new();
    for t in &sel.tris {
        by_record.entry(t.record).or_default().insert(t.index);
    }
    let mut removed = 0;
    for (record, gone) in by_record {
        let all = model.triangles(level, record)?;
        let verts = model.record_vertices(level, record)?;
        let old_first = model.lod(level)?.records[record].first;
        let mut kept: Vec<[u32; 3]> = Vec::new();
        let mut kept_pos: Vec<Option<usize>> = Vec::with_capacity(all.len());
        for (i, t) in all.iter().enumerate() {
            if gone.contains(&i) {
                kept_pos.push(None);
            } else {
                kept_pos.push(Some(kept.len()));
                kept.push(*t);
            }
        }
        removed += all.len() - kept.len();
        let spans = rays::spans(model.lod(level)?, record, old_first, &kept_pos)?;
        let degenerate_at = kept.len();
        let mut written = kept.clone();
        if kept.is_empty() || spans.iter().any(|(_, span)| span.is_none()) {
            written.push([0, 0, 0]);
        }
        let sphere = sphere_of(kept.iter().flatten().map(|&v| verts[v as usize].pos));
        let first = model.append_indices(level, &written)?;
        let lod = model
            .lods
            .get_mut(level)
            .ok_or_else(|| Error::Format("a detail level is missing".into()))?;
        let r = lod
            .records
            .get_mut(record)
            .ok_or_else(|| Error::Format(format!("{}: no record {record}", model.stem)))?;
        r.first = first;
        r.count = 3 * written.len() as u32;
        r.sphere = sphere;
        for (ri, span) in spans {
            let range = &mut lod.ranges[ri];
            match span {
                Some((at, count)) => {
                    range.first = first + 3 * at as u32;
                    range.count = 3 * count as u32;
                }
                None => {
                    range.first = first + 3 * degenerate_at as u32;
                    range.count = 3;
                }
            }
        }
        lod.dirty = true;
    }
    Ok(removed)
}

/// Bounding sphere of points: the middle of their box, and the farthest point from it.
pub(super) fn sphere_of(points: impl Iterator<Item = [f32; 3]>) -> [f32; 4] {
    let pts: Vec<[f32; 3]> = points.collect();
    let Some(&first) = pts.first() else {
        return [0.0; 4];
    };
    let mut lo = first;
    let mut hi = first;
    for p in &pts {
        for (k, &v) in p.iter().enumerate() {
            lo[k] = lo[k].min(v);
            hi[k] = hi[k].max(v);
        }
    }
    let c: [f32; 3] = std::array::from_fn(|k| (lo[k] + hi[k]) / 2.0);
    let r = pts
        .iter()
        .map(|p| ((p[0] - c[0]).powi(2) + (p[1] - c[1]).powi(2) + (p[2] - c[2]).powi(2)).sqrt())
        .fold(0.0f32, f32::max);
    [c[0], c[1], c[2], r]
}

#[derive(Clone, Copy)]
enum Anchor {
    Front,
    Rear,
    Corner,
    Mid,
}

fn anchor_of(slot: Slot) -> Anchor {
    match slot {
        Slot::Nose | Slot::FrontWing => Anchor::Front,
        Slot::RearWing | Slot::Diffuser | Slot::EngineCover => Anchor::Rear,
        Slot::Wheels | Slot::Brakes => Anchor::Corner,
        _ => Anchor::Mid,
    }
}

/// The axle points and the wheel centres of one car, which a part is anchored to.
struct Frame {
    front: V3,
    rear: V3,
    corners: Vec<(String, V3)>,
}

impl Frame {
    fn of(model: &CarModel) -> Result<Self> {
        let front = avg(node_point(model, "wheel_fl")?, node_point(model, "wheel_fr")?);
        let rear = avg(node_point(model, "wheel_bl")?, node_point(model, "wheel_br")?);
        let mut corners = Vec::new();
        for c in ["fl", "fr", "bl", "br"] {
            corners.push((c.to_owned(), node_point(model, &format!("wheel_{c}"))?));
        }
        Ok(Self { front, rear, corners })
    }

    fn anchor(&self, kind: Anchor, bone: &str) -> Result<V3> {
        Ok(match kind {
            Anchor::Front => self.front,
            Anchor::Rear => self.rear,
            Anchor::Mid => avg(self.front, self.rear),
            Anchor::Corner => {
                let corner = bone.rsplit('_').next().unwrap_or_default();
                self.corners
                    .iter()
                    .find(|(c, _)| c == corner)
                    .map(|(_, p)| *p)
                    .ok_or_else(|| Error::Format(format!("bone {bone} is not on a wheel corner")))?
            }
        })
    }
}

fn avg(a: V3, b: V3) -> V3 {
    geom::scale(geom::add(a, b), 0.5)
}

/// Everything needed to move a donor vertex into the target's bone space, with the transforms of both cars.
struct Placer {
    slot: Slot,
    anchor: Anchor,
    donor_names: Vec<String>,
    donor_aff: Vec<Affine>,
    donor_rot: Vec<M3>,
    donor_frame: Frame,
    target_names: Vec<String>,
    target_aff: Vec<Affine>,
    target_rot: Vec<M3>,
    target_frame: Frame,
    offset: V3,
    part: M3,
}

/// A donor vertex after it has been moved onto the target: its local vertex, world position and normal.
#[derive(Clone)]
struct Placed {
    vertex: Vertex,
    world: V3,
    normal: V3,
}

impl Placer {
    fn new(target: &CarModel, donor: &CarModel, part: &Part) -> Result<Self> {
        let affines = |m: &CarModel| -> Result<(Vec<String>, Vec<Affine>, Vec<M3>)> {
            let mut names = Vec::new();
            let mut aff = Vec::new();
            let mut rot = Vec::new();
            for &n in &m.bones {
                names.push(m.nodes[n].name.clone());
                aff.push(geom::world(&m.nodes, n)?);
                rot.push(geom::world_rotation(&m.nodes, n)?);
            }
            Ok((names, aff, rot))
        };
        let (donor_names, donor_aff, donor_rot) = affines(donor)?;
        let (target_names, target_aff, target_rot) = affines(target)?;
        let scale = geom::diag(part.scale);
        let rot = geom::euler(part.rotate);
        Ok(Self {
            slot: part.slot,
            anchor: anchor_of(part.slot),
            donor_names,
            donor_aff,
            donor_rot,
            donor_frame: Frame::of(donor)?,
            target_names,
            target_aff,
            target_rot,
            target_frame: Frame::of(target)?,
            offset: geom::to_f64(part.offset),
            part: geom::mul(rot, scale),
        })
    }

    /// The target bone for a donor bone: the bone of the same name, else the first bone of the slot the target has.
    fn target_bone(&self, name: &str) -> Result<usize> {
        if let Some(j) = self.target_names.iter().position(|n| n == name) {
            return Ok(j);
        }
        for pattern in self.slot.bones() {
            let hit = self.target_names.iter().position(|n| {
                if pattern.ends_with('_') {
                    n.starts_with(pattern)
                } else {
                    n == pattern
                }
            });
            if let Some(j) = hit {
                return Ok(j);
            }
        }
        Err(Error::Format(format!(
            "the target car has none of the bones of {}, so the part has no bone to stand on",
            self.slot.name()
        )))
    }

    fn place(&self, donor_bone: usize, v: &Vertex) -> Result<Placed> {
        let dname = self
            .donor_names
            .get(donor_bone)
            .ok_or_else(|| Error::Format(format!("donor vertex is on unknown bone {donor_bone}")))?;
        let dworld = self.donor_aff[donor_bone].apply(geom::to_f64(v.pos));
        let src_anchor = self.donor_frame.anchor(self.anchor, dname)?;
        let dst_anchor = self.target_frame.anchor(self.anchor, dname)?;
        let moved = geom::add(
            geom::add(dst_anchor, self.offset),
            geom::mulv(self.part, geom::sub(dworld, src_anchor)),
        );
        let normal_world = geom::normalized(geom::mulv(
            self.part,
            geom::mulv(self.donor_rot[donor_bone], geom::to_f64(v.normal)),
        ));
        let tangent_world = geom::normalized(geom::mulv(
            self.part,
            geom::mulv(self.donor_rot[donor_bone], geom::to_f64(v.tangent_dir())),
        ));
        let tb = self.target_bone(dname)?;
        let local = self.target_aff[tb].invert(moved)?;
        let normal = geom::normalized(geom::mulv(geom::transpose(self.target_rot[tb]), normal_world));
        let tangent = geom::normalized(geom::mulv(geom::transpose(self.target_rot[tb]), tangent_world));
        let vertex = Vertex {
            pos: to_f32(local),
            normal: to_f32(normal),
            tangent: [
                tangent[0] as f32,
                tangent[1] as f32,
                tangent[2] as f32,
                v.tangent[3],
            ],
            uv: v.uv,
            uv1: v.uv1,
            bone: tb as u16,
            extra: v.extra,
        };
        Ok(Placed {
            vertex,
            world: moved,
            normal: normal_world,
        })
    }
}

fn to_f32(v: V3) -> [f32; 3] {
    [v[0] as f32, v[1] as f32, v[2] as f32]
}

impl Vertex {
    fn tangent_dir(&self) -> [f32; 3] {
        [self.tangent[0], self.tangent[1], self.tangent[2]]
    }
}

/// A record being filled: the vertices of one piece of a part, and its triangles into them.
#[derive(Default)]
pub(super) struct Piece {
    pub verts: Vec<Vertex>,
    pub tris: Vec<[u32; 3]>,
    local: HashMap<(usize, u32), u32>,
}

#[allow(clippy::too_many_arguments)]
fn add_part(
    model: &mut CarModel,
    donor: &CarModel,
    level: usize,
    source_level: usize,
    part: &Part,
    sel: &Selection,
    carry: Option<&CarryRef>,
    placer: &Placer,
    report: &mut Report,
) -> Result<(usize, usize)> {
    if sel.tris.is_empty() {
        return Ok((0, 0));
    }
    let donor_lod = donor.lod(source_level)?;
    let paint = carry::paint_name(model)?;
    let carbon = match part.finish {
        Finish::Carbon => Some(
            model
                .lod(level)?
                .records
                .iter()
                .find(|r| is_carbon(&r.name))
                .map(|r| r.name.clone())
                .ok_or_else(|| {
                    Error::Format(format!(
                        "{}: level {level} has no carbon record to bind to",
                        model.stem
                    ))
                })?,
        ),
        _ => None,
    };
    let mut donor_verts: HashMap<usize, Vec<Vertex>> = HashMap::new();
    let mut placed: HashMap<(usize, u32), (Placed, bool)> = HashMap::new();
    let mut groups: BTreeMap<String, Vec<(usize, [u32; 3])>> = BTreeMap::new();
    for t in &sel.tris {
        let rec = donor_lod
            .records
            .get(t.record)
            .ok_or_else(|| Error::Format(format!("{}: donor record {} is missing", donor.stem, t.record)))?;
        if let std::collections::hash_map::Entry::Vacant(e) = donor_verts.entry(t.record) {
            e.insert(donor.record_vertices(source_level, t.record)?);
        }
        let verts = &donor_verts[&t.record];
        for &v in &t.corners {
            if placed.contains_key(&(t.record, v)) {
                continue;
            }
            let dv = verts[v as usize];
            let bone = dv.bone as usize;
            let carried = part.finish == Finish::Livery && carry::is_painted(&rec.name);
            let p = placer.place(bone, &dv)?;
            placed.insert((t.record, v), (p, carried));
        }
        let dest = match &carbon {
            Some(c) => c.clone(),
            None => rec.name.clone(),
        };
        groups.entry(dest).or_default().push((t.record, t.corners));
    }
    if part.finish == Finish::Own {
        for dest in groups.keys() {
            if !report.own_materials.contains(dest) {
                report.own_materials.push(dest.clone());
            }
        }
    }
    let mut added = 0;
    let mut records = 0;
    for (dest, mut tris) in groups {
        let (record0, _) = tris[0];
        // The triangles of a bone stay together, so the part's own mesh and its ray tracing range are one run each.
        tris.sort_by_key(|(record, corners)| placed[&(*record, corners[0])].0.vertex.bone);
        let want = layout_of(donor, source_level, record0)?;
        let Some(target) = resolve_dest(model, level, &dest, &want, paint.as_deref())? else {
            report.skipped.push(format!("level {level}: {dest}"));
            continue;
        };
        let (target_name, streams, name_at) = {
            let t = &model.lod(level)?.records[target];
            (t.name.clone(), t.streams.clone(), t.name_at)
        };
        let mut piece = Piece::default();
        for (record, corners) in tris {
            let ps = corners.map(|v| placed[&(record, v)].0.clone());
            let carried = placed[&(record, corners[0])].1;
            let surfaces = match (carried, carry) {
                (true, Some(carry)) => {
                    let s = carry.triangle(
                        [ps[0].world, ps[1].world, ps[2].world],
                        [ps[0].normal, ps[1].normal, ps[2].normal],
                    );
                    Some(s.ok_or_else(|| {
                        Error::Format(format!(
                            "{}: no body surface to take a coordinate from",
                            model.stem
                        ))
                    })?)
                }
                (true, None) => {
                    return Err(Error::Format(
                        "a livery part has no target body to carry from".into(),
                    ));
                }
                _ => None,
            };
            let fresh = match surfaces {
                Some(_) => 3,
                None => corners
                    .iter()
                    .filter(|v| !piece.local.contains_key(&(record, **v)))
                    .count(),
            };
            if piece.verts.len() + fresh > MAX_PIECE {
                records += flush(
                    model,
                    level,
                    &target_name,
                    name_at,
                    &streams,
                    &mut piece,
                    &mut added,
                )?;
            }
            let mut tri = [0u32; 3];
            match surfaces {
                Some(surf) => {
                    for k in 0..3 {
                        let mut v = ps[k].vertex;
                        v.uv = surf[k].uv;
                        v.uv1 = surf[k].uv1;
                        tri[k] = piece.verts.len() as u32;
                        piece.verts.push(v);
                    }
                }
                None => {
                    for (k, &v) in corners.iter().enumerate() {
                        tri[k] = match piece.local.get(&(record, v)) {
                            Some(&i) => i,
                            None => {
                                let i = piece.verts.len() as u32;
                                piece.verts.push(placed[&(record, v)].0.vertex);
                                piece.local.insert((record, v), i);
                                i
                            }
                        };
                    }
                }
            }
            piece.tris.push(tri);
        }
        records += flush(
            model,
            level,
            &target_name,
            name_at,
            &streams,
            &mut piece,
            &mut added,
        )?;
    }
    Ok((added, records))
}

/// The stream layout of a record: each stream's usage, usage index and stride.
fn layout_of(model: &CarModel, level: usize, record: usize) -> Result<Vec<(u32, u32, usize)>> {
    let lod = model.lod(level)?;
    let r = lod
        .records
        .get(record)
        .ok_or_else(|| Error::Format(format!("{}: no record {record} in level {level}", model.stem)))?;
    r.streams
        .iter()
        .map(|&k| {
            let name = lod
                .refs
                .get(k)
                .ok_or_else(|| Error::Format(format!("{}: no stream {k}", model.stem)))?;
            let stride = model
                .buffers
                .get(name)
                .ok_or_else(|| Error::Format(format!("{name}: the vertex stream is not loaded")))?
                .head[1] as usize;
            let decl = lod
                .decl
                .get(k)
                .ok_or_else(|| Error::Format(format!("{}: stream {k} has no declaration", model.stem)))?;
            Ok((decl[2], decl[3], stride))
        })
        .collect()
}

/// Whether a record called `name` is the game's tiled carbon. A season car keeps it under its own prefix.
pub(super) fn is_carbon(name: &str) -> bool {
    name.starts_with("carbon_tile") || (name.starts_with("swofty_") && name.contains("_carbon_tile"))
}

/// The target record that takes a donor's records named `name`: the record of that name, else the target's `paint` for
/// painted bodywork, else a carbon record for a carbon part or where either car is a season car, whose other records
/// have a texture layout of their own, else the first record with the same stream layout. The target's own name then
/// binds the material.
fn resolve_dest(
    model: &CarModel,
    level: usize,
    name: &str,
    want: &[(u32, u32, usize)],
    paint: Option<&str>,
) -> Result<Option<usize>> {
    let records = &model.lod(level)?.records;
    let find = |ok: &dyn Fn(&str) -> bool| records.iter().position(|r| ok(&r.name));
    if let Some(i) = find(&|n| n == name) {
        return Ok(Some(i));
    }
    if carry::is_painted(name)
        && let Some(i) = find(&|n| Some(n) == paint).or_else(|| find(&carry::is_painted))
    {
        return Ok(Some(i));
    }
    let season = name.starts_with("swofty_") || paint.is_some_and(|p| p.starts_with("swofty_"));
    if (is_carbon(name) || season)
        && let Some(i) = find(&is_carbon)
    {
        return Ok(Some(i));
    }
    for i in 0..records.len() {
        if layout_of(model, level, i)? == want {
            return Ok(Some(i));
        }
    }
    Ok(None)
}

/// Writes a piece as a new record of `dest` and empties the piece. Returns the number of records written.
pub(super) fn flush(
    model: &mut CarModel,
    level: usize,
    dest: &str,
    name_at: u32,
    streams: &[usize],
    piece: &mut Piece,
    added: &mut usize,
) -> Result<usize> {
    if piece.tris.is_empty() {
        *piece = Piece::default();
        return Ok(0);
    }
    let base = model.append_vertices(level, streams, &piece.verts)?;
    let first = model.append_indices(level, &piece.tris)?;
    let sphere = sphere_of(piece.verts.iter().map(|v| v.pos));
    let bone = |t: &[u32; 3]| piece.verts[t[0] as usize].bone as u32;
    let runs: Vec<(u32, u32)> = piece
        .tris
        .chunk_by(|a, b| bone(a) == bone(b))
        .map(|run| (bone(&run[0]), 3 * run.len() as u32))
        .collect();
    let lod = model
        .lods
        .get_mut(level)
        .ok_or_else(|| Error::Format("a detail level is missing".into()))?;
    // The game leaves some materials, such as the rain on the car, out of its ray tracing.
    let traced = lod
        .ranges
        .iter()
        .any(|r| lod.records.get(r.record as usize).is_some_and(|r| r.name == dest));
    lod.records.push(Record {
        name: dest.to_owned(),
        name_at,
        first,
        count: 3 * piece.tris.len() as u32,
        base,
        sphere,
        streams: streams.to_vec(),
    });
    let record = lod.records.len() - 1;
    if traced {
        let mut at = first;
        for (bone, count) in runs {
            rays::add_range(lod, record, at, count, bone);
            at += count;
        }
    }
    lod.dirty = true;
    *added += piece.tris.len();
    *piece = Piece::default();
    Ok(1)
}
