use std::collections::HashMap;
use std::str::FromStr;

use super::CarModel;
use super::geom::{self, V3};
use crate::{Error, Result};

/// A part of the car that can be swapped. The names are the kebab-case names of the swap API.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum Slot {
    Nose,
    FrontWing,
    Sidepods,
    EngineCover,
    Floor,
    Diffuser,
    RearWing,
    Halo,
    Mirrors,
    CameraWing,
    Wheels,
    Brakes,
    Suspension,
    SteeringWheel,
    Chassis,
}

/// Every slot, in the order of the swap API's documentation.
pub const SLOTS: [Slot; 15] = [
    Slot::Nose,
    Slot::FrontWing,
    Slot::Sidepods,
    Slot::EngineCover,
    Slot::Floor,
    Slot::Diffuser,
    Slot::RearWing,
    Slot::Halo,
    Slot::Mirrors,
    Slot::CameraWing,
    Slot::Wheels,
    Slot::Brakes,
    Slot::Suspension,
    Slot::SteeringWheel,
    Slot::Chassis,
];

/// Bone names of a slot. A name ending in `_` matches every bone that starts with it; any other name must be equal.
const NOSE: &[&str] = &["nosecone"];
const FRONT_WING: &[&str] = &[
    "frontwing_fl_01",
    "frontwing_fr_01",
    "frontflap_fl",
    "frontflap_fr",
    "frontspoiler_fm",
    "frontwingmoving_fl",
    "frontwingmoving_fr",
];
const SIDEPODS: &[&str] = &["sidepod_"];
const ENGINE_COVER: &[&str] = &["topcanopy_bm"];
const FLOOR: &[&str] = &["floor_damage_l", "floor_damage_r"];
const DIFFUSER: &[&str] = &["diffuser_bm", "diffuser"];
const REAR_WING: &[&str] = &["rearwing_top", "rearwingmoving_top", "rearwingmoving_top_2"];
const HALO: &[&str] = &["halo"];
const MIRRORS: &[&str] = &["wing_mirror_l", "wing_mirror_r"];
const CAMERA_WING: &[&str] = &["camera_wing"];
const WHEELS: &[&str] = &["wheel_"];
const BRAKES: &[&str] = &["disc_", "hub_caliper_"];
const SUSPENSION: &[&str] = &[
    "suspension_",
    "suspension2_",
    "suspension3_",
    "suspension4_",
    "suspension5_",
    "suspension6_",
    "tether_",
];
const STEERING_WHEEL: &[&str] = &[
    "steering_wheel",
    "left_paddle",
    "right_paddle",
    "mix_dial",
    "tyre_dial",
];
const CHASSIS: &[&str] = &["safetycell", "cockpit", "driver_surround", "windscreen"];

impl Slot {
    /// The kebab-case name of the slot.
    pub fn name(self) -> &'static str {
        match self {
            Slot::Nose => "nose",
            Slot::FrontWing => "front-wing",
            Slot::Sidepods => "sidepods",
            Slot::EngineCover => "engine-cover",
            Slot::Floor => "floor",
            Slot::Diffuser => "diffuser",
            Slot::RearWing => "rear-wing",
            Slot::Halo => "halo",
            Slot::Mirrors => "mirrors",
            Slot::CameraWing => "camera-wing",
            Slot::Wheels => "wheels",
            Slot::Brakes => "brakes",
            Slot::Suspension => "suspension",
            Slot::SteeringWheel => "steering-wheel",
            Slot::Chassis => "chassis",
        }
    }

    /// The node names and prefixes of the bones that belong to the slot, covering the 2025 and 2026 names.
    pub fn bones(self) -> &'static [&'static str] {
        match self {
            Slot::Nose => NOSE,
            Slot::FrontWing => FRONT_WING,
            Slot::Sidepods => SIDEPODS,
            Slot::EngineCover => ENGINE_COVER,
            Slot::Floor => FLOOR,
            Slot::Diffuser => DIFFUSER,
            Slot::RearWing => REAR_WING,
            Slot::Halo => HALO,
            Slot::Mirrors => MIRRORS,
            Slot::CameraWing => CAMERA_WING,
            Slot::Wheels => WHEELS,
            Slot::Brakes => BRAKES,
            Slot::Suspension => SUSPENSION,
            Slot::SteeringWheel => STEERING_WHEEL,
            Slot::Chassis => CHASSIS,
        }
    }

    /// Whether the bone called `bone` belongs to the slot.
    pub fn takes(self, bone: &str) -> bool {
        self.bones().iter().any(|p| {
            if p.ends_with('_') {
                bone.starts_with(p)
            } else {
                bone == *p
            }
        })
    }
}

impl FromStr for Slot {
    type Err = Error;

    fn from_str(s: &str) -> Result<Self> {
        SLOTS.into_iter().find(|slot| slot.name() == s).ok_or_else(|| {
            Error::Format(format!(
                "{s:?} is not a car part: the parts are {}",
                SLOTS.map(Slot::name).join(", ")
            ))
        })
    }
}

/// How a slot's triangles were found: by their bones, by the chassis pieces that lie where a wing lies, or by both.
/// `Bones` is also the answer when nothing at all was found on a coarser level.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Found {
    Bones,
    Fallback,
    Both,
}

/// One triangle of a record: its position in the record's index range and its local vertex indices.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Tri {
    pub record: usize,
    pub index: usize,
    pub corners: [u32; 3],
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Selection {
    pub found: Found,
    pub tris: Vec<Tri>,
}

const WELD: f64 = 10_000.0;

/// The triangles of `slot` on detail level `level`. Triangles whose three vertices all sit on a bone of the slot are
/// taken. The front and rear wings also take the chassis pieces that lie where the wing lies. Whether they do is
/// decided once per car on level 0, and the same rule then applies on every level. A slot with no triangles on level
/// 0 is an error, because the car has that part joined to its body; a coarser level with none gives an empty
/// selection. Degenerate triangles are never taken.
pub fn select(model: &CarModel, level: usize, slot: Slot) -> Result<Selection> {
    let rule = chassis_rule(model, slot)?;
    select_with(model, level, slot, rule)
}

/// Whether a wing takes the car's chassis triangles in its region. The answer comes from the car as it is when asked,
/// so a swap asks for every part before it edits any level, and the coarser levels then follow level 0's answer.
/// Any other slot has no such rule.
pub(crate) fn chassis_rule(model: &CarModel, slot: Slot) -> Result<bool> {
    if !matches!(slot, Slot::FrontWing | Slot::RearWing) {
        return Ok(false);
    }
    takes_chassis(model, slot)
}

/// The triangles of `slot` on `level` with the chassis rule already decided by `chassis_rule`.
pub(crate) fn select_with(model: &CarModel, level: usize, slot: Slot, chassis: bool) -> Result<Selection> {
    let bones = bone_tris(model, level, slot)?;
    let chassis = if chassis {
        chassis_region(model, level, slot)?.singles
    } else {
        Vec::new()
    };
    if bones.is_empty() && chassis.is_empty() && level == 0 {
        return Err(Error::Format(format!(
            "{}: detail level 0 has no {} triangles, so the car has that part joined to its body and it cannot be taken alone",
            model.stem,
            slot.name()
        )));
    }
    let found = match (bones.is_empty(), chassis.is_empty()) {
        (false, false) => Found::Both,
        (true, false) => Found::Fallback,
        _ => Found::Bones,
    };
    let mut tris = bones;
    tris.extend(chassis);
    Ok(Selection { found, tris })
}

fn degenerate(c: [u32; 3]) -> bool {
    c[0] == c[1] || c[1] == c[2] || c[0] == c[2]
}

fn bone_tris(model: &CarModel, level: usize, slot: Slot) -> Result<Vec<Tri>> {
    let wanted: Vec<bool> = model
        .bones
        .iter()
        .map(|&n| slot.takes(&model.nodes[n].name))
        .collect();
    let lod = model.lod(level)?;
    let mut tris = Vec::new();
    for record in 0..lod.records.len() {
        let corners = model.triangles(level, record)?;
        if corners.is_empty() {
            continue;
        }
        let verts = model.record_vertices(level, record)?;
        for (index, c) in corners.iter().enumerate() {
            let on_slot = c.iter().all(|&v| {
                wanted
                    .get(verts[v as usize].bone as usize)
                    .copied()
                    .unwrap_or(false)
            });
            if on_slot && !degenerate(*c) {
                tris.push(Tri {
                    record,
                    index,
                    corners: *c,
                });
            }
        }
    }
    Ok(tris)
}

pub(crate) fn node_point(model: &CarModel, name: &str) -> Result<V3> {
    let i = model.nodes.iter().position(|n| n.name == name).ok_or_else(|| {
        Error::Format(format!(
            "{}: the car has no node {name}, so its axles cannot be found",
            model.stem
        ))
    })?;
    Ok(geom::world(&model.nodes, i)?.apply([0.0; 3]))
}

/// Whether the car's chassis pieces in the wing's region count: on level 0 they must hold more than a quarter as
/// many triangles as the slot's bones do, or the slot has no bone triangles at all.
fn takes_chassis(model: &CarModel, slot: Slot) -> Result<bool> {
    let pieces = chassis_region(model, 0, slot)?.pieces.len();
    if pieces == 0 {
        return Ok(false);
    }
    let bones = bone_tris(model, 0, slot)?.len();
    Ok(bones == 0 || pieces as f64 > 0.25 * bones as f64)
}

struct Region {
    /// Chassis triangles of the connected pieces that lie wholly in the region.
    pieces: Vec<Tri>,
    /// Chassis triangles that lie wholly in the region, connected or not.
    singles: Vec<Tri>,
}

fn axles(model: &CarModel) -> Result<(f64, f64)> {
    let front = (node_point(model, "wheel_fl")?[2] + node_point(model, "wheel_fr")?[2]) / 2.0;
    let rear = (node_point(model, "wheel_bl")?[2] + node_point(model, "wheel_br")?[2]) / 2.0;
    Ok((front, rear))
}

/// Looks only at triangles whose three vertices sit on a chassis bone. Pieces are joined through welded positions.
fn chassis_region(model: &CarModel, level: usize, slot: Slot) -> Result<Region> {
    let (front_z, rear_z) = axles(model)?;
    let inside = |p: V3| match slot {
        Slot::FrontWing => p[2] >= front_z + 0.15,
        _ => p[2] <= rear_z - 0.35 && p[1] >= 0.25,
    };
    let chassis: Vec<bool> = model
        .bones
        .iter()
        .map(|&n| Slot::Chassis.takes(&model.nodes[n].name))
        .collect();
    let bone_affine = model
        .bones
        .iter()
        .map(|&n| geom::world(&model.nodes, n))
        .collect::<Result<Vec<_>>>()?;
    let lod = model.lod(level)?;
    let mut ids: HashMap<[i64; 3], usize> = HashMap::new();
    let mut parent: Vec<usize> = Vec::new();
    let mut bad: Vec<bool> = Vec::new();
    let mut all: Vec<(Tri, [usize; 3], bool)> = Vec::new();
    for record in 0..lod.records.len() {
        let corners = model.triangles(level, record)?;
        if corners.is_empty() {
            continue;
        }
        let verts = model.record_vertices(level, record)?;
        for (index, c) in corners.iter().enumerate() {
            if degenerate(*c) {
                continue;
            }
            let on_chassis = c.iter().all(|&v| {
                chassis
                    .get(verts[v as usize].bone as usize)
                    .copied()
                    .unwrap_or(false)
            });
            if !on_chassis {
                continue;
            }
            let mut key_ids = [0usize; 3];
            let mut wholly = true;
            for (k, &v) in c.iter().enumerate() {
                let vert = verts[v as usize];
                let bone = bone_affine.get(vert.bone as usize).ok_or_else(|| {
                    Error::Format(format!("{}: a vertex is on bone {}", model.stem, vert.bone))
                })?;
                let p = bone.apply(geom::to_f64(vert.pos));
                let key = p.map(|x| (x * WELD).round() as i64);
                let id = *ids.entry(key).or_insert_with(|| {
                    parent.push(parent.len());
                    bad.push(false);
                    parent.len() - 1
                });
                if !inside(p) {
                    bad[id] = true;
                    wholly = false;
                }
                key_ids[k] = id;
            }
            all.push((
                Tri {
                    record,
                    index,
                    corners: *c,
                },
                key_ids,
                wholly,
            ));
        }
    }
    for (_, ids3, _) in &all {
        union(&mut parent, ids3[0], ids3[1]);
        union(&mut parent, ids3[1], ids3[2]);
    }
    let mut root_bad = vec![false; parent.len()];
    for (id, &b) in bad.iter().enumerate() {
        if b {
            let r = find(&mut parent, id);
            root_bad[r] = true;
        }
    }
    let mut region = Region {
        pieces: Vec::new(),
        singles: Vec::new(),
    };
    for (t, ids3, wholly) in all {
        if wholly {
            region.singles.push(t);
        }
        if !root_bad[find(&mut parent, ids3[0])] {
            region.pieces.push(t);
        }
    }
    Ok(region)
}

fn find(parent: &mut [usize], mut i: usize) -> usize {
    while parent[i] != i {
        parent[i] = parent[parent[i]];
        i = parent[i];
    }
    i
}

fn union(parent: &mut [usize], a: usize, b: usize) {
    let (ra, rb) = (find(parent, a), find(parent, b));
    if ra != rb {
        parent[rb] = ra;
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn slot_names_round_trip_through_from_str() {
        for slot in SLOTS {
            assert_eq!(slot.name().parse::<Slot>().unwrap(), slot);
        }
        assert!("front_wing".parse::<Slot>().is_err());
    }

    #[test]
    fn bone_names_match_exactly_or_by_prefix() {
        assert!(Slot::Wheels.takes("wheel_fl"));
        assert!(!Slot::Wheels.takes("wing_mirror_l"));
        assert!(Slot::RearWing.takes("rearwingmoving_top_2"));
        assert!(!Slot::RearWing.takes("rearwing_top_extra"));
        assert!(Slot::Suspension.takes("suspension5_bl"));
        assert!(Slot::Suspension.takes("tether_fl"));
        assert!(Slot::Brakes.takes("hub_caliper_fr"));
        assert!(Slot::Diffuser.takes("diffuser"));
        assert!(Slot::Chassis.takes("safetycell"));
        assert!(!Slot::Chassis.takes("safetycell_2"));
    }

    #[test]
    fn every_slot_has_bones() {
        for slot in SLOTS {
            assert!(!slot.bones().is_empty(), "{}", slot.name());
        }
    }
}
