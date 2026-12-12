//! `swofty/registry.json`, what the in-game core reads first: the addons on in load order with their entry
//! modules and option values, and the custom tracks with the stock slot each one takes. The core's README
//! (`games/f1_manager_24/core/README.md`, "The registry") is the other side of this format.

use serde::{Deserialize, Serialize};
use serde_json::{Map, Value};

use super::addons::{Kind, OnAddon};

/// The registry's place in the UI tree.
pub const PATH: &str = "swofty/registry.json";
pub const SCHEMA: u32 = 1;

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct Registry {
    pub schema: u32,
    /// The launcher version that built it.
    pub launcher: String,
    /// The core version, from the core's `core.json`, when it has one.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub core: Option<String>,
    /// The Steam build of the copy it was built for, when known.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub game_build: Option<String>,
    pub addons: Vec<Entry>,
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    pub tracks: Vec<Track>,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct Entry {
    pub id: String,
    pub name: String,
    pub version: String,
    pub author: String,
    pub kind: Vec<String>,
    /// Its place in the load order, from 0.
    pub order: usize,
    /// Its entry module as a path under `/Game/UIGameface/`; none for an addon without scripts.
    pub entry: Option<String>,
    pub options: Map<String, Value>,
}

/// A custom track, as the SWOFTY menu lists it.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct Track {
    pub addon: String,
    pub name: String,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub country: Option<String>,
    /// The stock track the custom one takes the place of, as the game names its circuit folder.
    pub slot: String,
}

impl Registry {
    pub fn new(
        launcher: &str,
        core: Option<String>,
        game_build: Option<String>,
        on: &[OnAddon],
        tracks: Vec<Track>,
    ) -> Self {
        Self {
            schema: SCHEMA,
            launcher: launcher.to_owned(),
            core,
            game_build,
            addons: on
                .iter()
                .enumerate()
                .map(|(order, a)| Entry {
                    id: a.id.clone(),
                    name: a.name.clone(),
                    version: a.version.clone(),
                    author: a.author.clone(),
                    kind: a.kinds.iter().map(|k| Kind::name(*k).to_owned()).collect(),
                    order,
                    entry: a.entry.clone(),
                    options: a.options.clone(),
                })
                .collect(),
            tracks,
        }
    }

    pub fn to_bytes(&self) -> Vec<u8> {
        let mut out = serde_json::to_vec_pretty(self).expect("a registry serialises");
        out.push(b'\n');
        out
    }
}
