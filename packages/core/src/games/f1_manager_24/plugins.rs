//! `plugins.json`: what Swofty Std native is told about the DLLs addons ship with `operations.native` and about the
//! tracks the build added. Play puts it beside `arm.json`, and the DLLs in `plugins/` next to it.

use serde::{Deserialize, Serialize};
use serde_json::{Map, Value};

pub const PLUGINS_FILE: &str = "plugins.json";
pub const PLUGINS_DIR: &str = "plugins";
pub const SCHEMA: u32 = 1;

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct PluginsFile {
    pub schema: u32,
    /// In load order.
    pub plugins: Vec<Plugin>,
    /// By id.
    pub tracks: Vec<AddedTrack>,
}

/// One DLL of an addon that is on.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct Plugin {
    /// Its name in `plugins/`, `<load order>-<addon>-<n>.dll`.
    pub file: String,
    pub addon: String,
    pub name: String,
    pub version: String,
    /// The addon's folder and its data folder, as the game sees them.
    pub dir: String,
    pub data: String,
    /// Every option's value: the player's where set, the default otherwise.
    pub options: Map<String, Value>,
}

/// A track the build added past the game's own.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct AddedTrack {
    pub id: u8,
    /// Its `ERaceTrack` enumerator.
    #[serde(rename = "enum")]
    pub enum_name: String,
    /// `<addon>/<record key>`, the same in every install.
    pub key: String,
    pub addon: String,
    pub version: String,
    pub name: String,
    /// SHA-256 of the record and the files it uses.
    pub hash: String,
}
