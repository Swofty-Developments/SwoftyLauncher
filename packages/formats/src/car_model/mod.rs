//! The car model of one F1 25 car archive: its nodes, bones, detail levels and the vertex and index buffers they
//! share. A model is read from a `CarFile`, changed in memory and written back; the layouts it reads and writes are
//! described in `docs/reference/mods/car-model-parts.md`.

mod carry;
mod codec;

pub use codec::f16_to_f32;
mod compact;
pub mod deform;
mod geom;
mod model;
mod parts;
mod rays;
mod read;
mod repaint;
mod shape;
mod slots;
mod swap;
mod wheel;
mod write;

#[cfg(test)]
mod tests;

use std::collections::BTreeMap;

use crate::erp::Erp;
use crate::{Error, Result};

pub use compact::{INDEX_LIMIT, compact, index_counts};
pub use deform::{Dab, Reach, Step, Tool};
pub use model::{Corner, ModelPart, ModelTri, fit_model};
pub use parts::refresh_parts;
pub use repaint::{Layout, repaint};
pub use shape::reshape;
pub use slots::{Found, Selection, Slot, Tri, select};
pub use swap::{Finish, LodReport, Part, Report, remove, swap};
pub use wheel::{WheelModel, fit_wheel};

/// The resources of one car archive.
pub trait CarFile {
    fn names(&self) -> Vec<String>;
    fn kind(&self, name: &str) -> Option<String>;
    fn fragment(&self, name: &str, index: usize) -> Result<Vec<u8>>;
    fn set_fragment(&mut self, name: &str, index: usize, data: Vec<u8>) -> Result<()>;
}

impl CarFile for Erp {
    fn names(&self) -> Vec<String> {
        self.resources.iter().map(|r| r.name.clone()).collect()
    }

    fn kind(&self, name: &str) -> Option<String> {
        self.resources.iter().find(|r| r.name == name).map(|r| r.kind())
    }

    fn fragment(&self, name: &str, index: usize) -> Result<Vec<u8>> {
        let res = self.find(name)?;
        let fragment = res
            .fragments
            .get(index)
            .ok_or_else(|| Error::Format(format!("{name}: no fragment {index}")))?;
        fragment.data()
    }

    fn set_fragment(&mut self, name: &str, index: usize, data: Vec<u8>) -> Result<()> {
        self.find_mut(name)?.set_fragment(index, &data)
    }
}

/// A car's main model: the nodes of its `?model` resource and the detail levels, which share the buffers.
#[derive(Debug, Clone)]
pub struct CarModel {
    /// The model's name without `?model`, such as `eaid://…/idf/mclaren.idf`.
    pub stem: String,
    pub nodes: Vec<Node>,
    /// The node index of each bone, in bone order. A vertex's bone is an index into this list.
    pub bones: Vec<usize>,
    pub lods: Vec<Lod>,
    /// Vertex streams by resource name, and the index buffer, which is the last reference of every level.
    pub buffers: BTreeMap<String, Buffer>,
    model: Vec<u8>,
    model_dirty: bool,
}

/// One node of the model. Bones are the nodes whose tail value is 2.
#[derive(Debug, Clone, PartialEq)]
pub struct Node {
    pub name: String,
    pub parent: i32,
    pub t: [f32; 3],
    pub q: [f32; 4],
    pub s: [f32; 3],
    pub bone: Option<usize>,
}

/// One detail level, a mesh of the whole car.
#[derive(Debug, Clone)]
pub struct Lod {
    pub level: usize,
    /// The mesh resource name.
    pub name: String,
    pub records: Vec<Record>,
    /// The vertex stream resource names, then the index buffer.
    pub refs: Vec<String>,
    pub decl: Vec<[u32; 5]>,
    /// The node that every trail entry of this level names.
    pub trail_node: u32,
    /// The raw name table that record names point into.
    pub names: Vec<u8>,
    /// The ray tracing parts of the level, each owning a run of `ranges`. Empty on a car without them.
    pub parts: Vec<RayPart>,
    /// The ray tracing ranges: a record and a run of its index buffer, in part order.
    pub ranges: Vec<RayRange>,
    pub dirty: bool,
}

/// One ray tracing part: its 64 transform bytes, its five words (1, 119, the part's number, its first range and its
/// range count), and the 8 bytes after them. The number is the bone the part belongs to.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct RayPart {
    pub transform: [u8; 64],
    pub words: [u32; 5],
    pub tail: [u8; 8],
}

/// One ray tracing range: a flag, the record it draws from, and the first index and index count of its triangles
/// in the index buffer, which lie inside that record's draw range.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct RayRange {
    pub flag: u32,
    pub record: u32,
    pub first: u32,
    pub count: u32,
}

/// A draw record: one material slot, a range of indices, and the vertices those indices point at from `base`.
#[derive(Debug, Clone, PartialEq)]
pub struct Record {
    pub name: String,
    pub name_at: u32,
    pub first: u32,
    pub count: u32,
    pub base: u32,
    pub sphere: [f32; 4],
    /// Indices into the level's `refs`, one per vertex stream.
    pub streams: Vec<usize>,
}

/// A vertex stream or the index buffer. `head` holds the buffer's own four words: marker, stride, count and format.
#[derive(Debug, Clone)]
pub struct Buffer {
    pub head: [u32; 4],
    pub data: Vec<u8>,
    pub dirty: bool,
}

/// One vertex with every attribute a stream of this car can hold. Attributes a stream lacks are zero.
#[derive(Debug, Clone, Copy, Default, PartialEq)]
pub struct Vertex {
    pub pos: [f32; 3],
    pub normal: [f32; 3],
    pub tangent: [f32; 4],
    pub uv: [f32; 4],
    pub uv1: [f32; 4],
    pub bone: u16,
    pub extra: [u16; 3],
}

impl CarModel {
    pub fn lod(&self, level: usize) -> Result<&Lod> {
        self.lods
            .get(level)
            .ok_or_else(|| Error::Format(format!("{}: no detail level {level}", self.stem)))
    }

    /// The world position of a point given in the space of bone `bone`.
    pub fn world_point(&self, bone: usize, local: [f32; 3]) -> Result<[f64; 3]> {
        let node = *self
            .bones
            .get(bone)
            .ok_or_else(|| Error::Format(format!("{}: bone {bone} is not a bone of this car", self.stem)))?;
        Ok(geom::world(&self.nodes, node)?.apply(geom::to_f64(local)))
    }

    /// The world position of a point given in the space of node `node`.
    pub fn node_world(&self, node: usize, local: [f64; 3]) -> Result<[f64; 3]> {
        Ok(geom::world(&self.nodes, node)?.apply(local))
    }

    /// The position in node `node`'s space of a world point.
    pub fn node_local(&self, node: usize, world: [f64; 3]) -> Result<[f64; 3]> {
        geom::world(&self.nodes, node)?.invert(world)
    }

    /// The bone index of the node called `name`.
    pub fn bone_named(&self, name: &str) -> Option<usize> {
        self.bones.iter().position(|&n| self.nodes[n].name == name)
    }

    /// The name of the bone `index`, or an error when the index is not a bone of this car.
    pub fn bone_name(&self, index: usize) -> Result<&str> {
        self.bones
            .get(index)
            .map(|&n| self.nodes[n].name.as_str())
            .ok_or_else(|| Error::Format(format!("{}: bone {index} is not a bone of this car", self.stem)))
    }

    /// The bounding sphere (centre and radius) and the box (min and max) that the `?model` resource stores.
    pub fn model_bounds(&self) -> Result<([f32; 4], [f32; 3], [f32; 3])> {
        let at = |i: usize| -> Result<f32> {
            let b = self
                .model
                .get(i..i + 4)
                .ok_or_else(|| Error::Format(format!("{}: the model is too short", self.stem)))?;
            Ok(f32::from_le_bytes([b[0], b[1], b[2], b[3]]))
        };
        let sphere = [at(0x10)?, at(0x14)?, at(0x18)?, at(0x1c)?];
        let lo = [at(0x24)?, at(0x28)?, at(0x2c)?];
        let hi = [at(0x30)?, at(0x34)?, at(0x38)?];
        Ok((sphere, lo, hi))
    }
}
