use crate::asset::Source;
use serde::{Deserialize, Serialize};

/// The resource kinds a `car.*` op may write: the car's mesh, model, render, buffer, material binding, material,
/// surface and SRV resources. Anything else in a car archive, the handling files above all, stays as the game made it.
pub const WRITABLE_KINDS: [&str; 8] = [
    "GfxMeshRes",
    "GfxModelRes",
    "ModelProxyRes",
    "GfxBufferRes",
    "GfxMatBindRes",
    "GfxMaterialRes",
    "GfxSurfaceRes",
    "GfxSRVResource",
];

/// A part slot of a car, by the name the op file writes it under.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Serialize, Deserialize)]
#[serde(rename_all = "kebab-case")]
pub enum CarSlot {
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

impl CarSlot {
    /// The slot's name in op files.
    pub fn name(self) -> &'static str {
        match self {
            CarSlot::Nose => "nose",
            CarSlot::FrontWing => "front-wing",
            CarSlot::Sidepods => "sidepods",
            CarSlot::EngineCover => "engine-cover",
            CarSlot::Floor => "floor",
            CarSlot::Diffuser => "diffuser",
            CarSlot::RearWing => "rear-wing",
            CarSlot::Halo => "halo",
            CarSlot::Mirrors => "mirrors",
            CarSlot::CameraWing => "camera-wing",
            CarSlot::Wheels => "wheels",
            CarSlot::Brakes => "brakes",
            CarSlot::Suspension => "suspension",
            CarSlot::SteeringWheel => "steering-wheel",
            CarSlot::Chassis => "chassis",
        }
    }
}

/// The material a part takes: the car's livery, its carbon fibre, or the source's own.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "kebab-case")]
pub enum CarFinish {
    #[default]
    Livery,
    Carbon,
    Own,
}

/// Whether a `car.*` op may write the resource of this kind.
pub fn writable(kind: &str) -> bool {
    WRITABLE_KINDS.contains(&kind)
}

/// Whether `rel` is a car archive: exactly `2025_asset_groups/<x>_vehicle_package/teams/<folder>/wep/<file>.erp`,
/// compared without regard to case. The shared archives of the teams folder (`common.erp`, `tyrecompounds`) are not.
pub fn is_car_archive(rel: &str) -> bool {
    let rel = rel.to_ascii_lowercase();
    let parts: Vec<&str> = rel.split('/').collect();
    let plain = |s: &&str| !s.is_empty() && *s != "." && *s != ".." && !s.contains('\\');
    let in_teams = |root: &str, vehicle: &str, teams: &str| {
        root == "2025_asset_groups" && vehicle.ends_with("_vehicle_package") && teams == "teams"
    };
    match parts.as_slice() {
        [root, vehicle, teams, folder, wep, file] => {
            in_teams(root, vehicle, teams)
                && *wep == "wep"
                && file.ends_with(".erp")
                && parts.iter().all(plain)
                && !folder.is_empty()
        }
        [root, vehicle, teams, file] => {
            in_teams(root, vehicle, teams) && *file == "common_fom.erp" && parts.iter().all(plain)
        }
        _ => false,
    }
}

/// Whether `rel` is the `common.erp` of a team folder, the archive that may hold a copy of the shared car model.
pub fn is_fom_copy_archive(rel: &str) -> bool {
    let rel = rel.to_ascii_lowercase();
    let parts: Vec<&str> = rel.split('/').collect();
    matches!(parts.as_slice(), [root, vehicle, teams, file]
        if *root == "2025_asset_groups"
            && vehicle.ends_with("_vehicle_package")
            && *teams == "teams"
            && *file == "common.erp")
}

/// The parts of a car a `car.texture` op may change.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Serialize, Deserialize)]
#[serde(rename_all = "kebab-case")]
pub enum Area {
    Livery,
    Wheel,
    Dash,
}

/// Where a `car.part` takes its part from: a car archive the game or another add-on puts, or a car archive of the
/// add-on's own. Exactly one is set.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct CarFrom {
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub archive: Option<String>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub source: Option<Source>,
}

fn unit() -> [f32; 3] {
    [1.0; 3]
}

fn finish_default() -> CarFinish {
    CarFinish::Livery
}

/// A `car.*` op: a part of a car swapped in, a texture of a car replaced, its body painted, its rear wing's opening set,
/// its steering wheel replaced, a slot of a car removed, or its parts reshaped by a recipe.
#[derive(Debug, Clone, Serialize, Deserialize, PartialEq)]
#[serde(tag = "op", rename_all = "kebab-case", deny_unknown_fields)]
pub enum CarOp {
    Part {
        car: String,
        slot: CarSlot,
        from: CarFrom,
        #[serde(default)]
        offset: [f32; 3],
        #[serde(default = "unit")]
        scale: [f32; 3],
        #[serde(default)]
        rotate: [f32; 3],
        #[serde(default = "finish_default")]
        finish: CarFinish,
    },
    Texture {
        car: String,
        area: Area,
        resource: String,
        source: Source,
    },
    /// Paints the whole body: `colour` and `surface` are PNG sheets laid out as the file `layout` says.
    Paint {
        car: String,
        layout: Source,
        colour: Source,
        #[serde(default, skip_serializing_if = "Option::is_none")]
        surface: Option<Source>,
    },
    /// How the car's rear wing opens: how far the flap turns, in degrees, how fast, and the share of the turn the
    /// actuator makes.
    Wing {
        car: String,
        angle: f32,
        #[serde(default, skip_serializing_if = "Option::is_none")]
        speed: Option<f32>,
        #[serde(default, skip_serializing_if = "Option::is_none")]
        actuator: Option<f32>,
    },
    /// Puts a steering wheel made in the editor on the car in place of its own: `model` is its `wheel.bin`,
    /// `colour` and `surface` are its pictures, and `lights` are the 15 rev light colours, as `#rrggbb`.
    Wheel {
        car: String,
        model: Source,
        colour: Source,
        surface: Source,
        #[serde(default, skip_serializing_if = "Option::is_none")]
        lights: Option<Box<[String; 15]>>,
    },
    Remove {
        car: String,
        slot: CarSlot,
    },
    /// Reshapes the car's parts by `recipe`, a JSON list of closed-form deformations of the body. Names no mesh.
    Shape {
        car: String,
        recipe: Source,
    },
    /// Puts a model made in the editor in a slot of the car in place of the slot's own pieces: `model` is its
    /// `model.bin`, whose first triangles wear the car's paint and the rest bare carbon.
    Model {
        car: String,
        slot: CarSlot,
        model: Source,
    },
}

/// Whether `text` is a colour as `#rrggbb`.
pub fn hex_colour(text: &str) -> bool {
    text.len() == 7 && text.starts_with('#') && text[1..].bytes().all(|b| b.is_ascii_hexdigit())
}

impl CarOp {
    /// Rewrites the car archive the op writes and the game archive it reads through `f`.
    pub fn map_paths(&mut self, f: impl Fn(&str) -> String) {
        match self {
            CarOp::Part { car, from, .. } => {
                *car = f(car.as_str());
                if let Some(archive) = &mut from.archive {
                    *archive = f(archive.as_str());
                }
            }
            CarOp::Texture { car, .. }
            | CarOp::Paint { car, .. }
            | CarOp::Wing { car, .. }
            | CarOp::Wheel { car, .. }
            | CarOp::Shape { car, .. }
            | CarOp::Model { car, .. }
            | CarOp::Remove { car, .. } => {
                *car = f(car.as_str());
            }
        }
    }

    /// The car archive the op writes.
    pub fn car(&self) -> &str {
        match self {
            CarOp::Part { car, .. }
            | CarOp::Texture { car, .. }
            | CarOp::Paint { car, .. }
            | CarOp::Wing { car, .. }
            | CarOp::Wheel { car, .. }
            | CarOp::Shape { car, .. }
            | CarOp::Model { car, .. }
            | CarOp::Remove { car, .. } => car,
        }
    }

    /// Why the op is refused: a car path that is not a car archive, or a `from` that names no source or two.
    pub fn refusal(&self) -> Option<String> {
        if !is_car_archive(self.car()) {
            return Some(format!("{} is not a car archive", self.car()));
        }
        match self {
            CarOp::Part { from, .. } => match (&from.archive, &from.source) {
                (Some(_), Some(_)) | (None, None) => Some(format!(
                    "{}: from needs exactly one of archive or source",
                    self.car()
                )),
                (Some(archive), None) if !is_car_archive(archive) => {
                    Some(format!("{archive} is not a car archive"))
                }
                _ => None,
            },
            CarOp::Wing {
                angle,
                speed,
                actuator,
                ..
            } if !angle.is_finite()
                || angle.abs() > 360.0
                || speed.is_some_and(|s| !s.is_finite() || s <= 0.0)
                || actuator.is_some_and(|a| !a.is_finite()) =>
            {
                Some(format!(
                    "{}: a wing opens by at most 360 degrees and at a speed above 0",
                    self.car()
                ))
            }
            CarOp::Model {
                slot: CarSlot::SteeringWheel,
                ..
            } => Some(format!(
                "{}: the steering wheel is not modelled; use car.wheel for it",
                self.car()
            )),
            CarOp::Texture { resource, .. } if resource.is_empty() => {
                Some(format!("{}: a texture needs a resource name", self.car()))
            }
            CarOp::Wheel {
                lights: Some(lights), ..
            } if !lights.iter().all(|c| hex_colour(c)) => {
                Some(format!("{}: each rev light is a colour as #rrggbb", self.car()))
            }
            _ => None,
        }
    }

    /// The add-on sources the op reads.
    pub fn sources(&self) -> Vec<&Source> {
        match self {
            CarOp::Part { from, .. } => from.source.iter().collect(),
            CarOp::Texture { source, .. } => vec![source],
            CarOp::Shape { recipe, .. } => vec![recipe],
            CarOp::Model { model, .. } => vec![model],
            CarOp::Paint {
                layout,
                colour,
                surface,
                ..
            } => [layout, colour].into_iter().chain(surface).collect(),
            CarOp::Wheel {
                model,
                colour,
                surface,
                ..
            } => vec![model, colour, surface],
            CarOp::Wing { .. } | CarOp::Remove { .. } => Vec::new(),
        }
    }

    /// The game archives the op reads, besides the car it writes.
    pub fn archives(&self) -> Vec<&str> {
        match self {
            CarOp::Part { from, .. } => from.archive.iter().map(String::as_str).collect(),
            _ => Vec::new(),
        }
    }
}
