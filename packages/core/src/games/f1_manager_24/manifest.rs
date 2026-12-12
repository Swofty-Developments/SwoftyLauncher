//! An F1 Manager 2024 addon's `swofty.json`: who it is, the game it is for, its kinds (`ui`, `pak`, `database`,
//! `track`), the module the in-game core starts it with and its options.

use std::path::Path;

use semver::Version;
use serde::{Deserialize, Serialize};
use serde_json::Value;
use swofty_addon::game::{F1_MANAGER_24, GameId};

use crate::games::store::{inside, valid_id};
use crate::manifest::{AddonManifest, MANIFEST_FILE, Requirement};
use crate::{Error, Result};

/// The kinds of addon this game has.
#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub enum Kind {
    /// Files under `ui/`, mapped onto `/Game/UIGameface/`.
    Ui,
    /// Prebuilt containers under `paks/`.
    Pak,
    /// Operations on the game database under `database/`.
    Database,
    /// A track package, which may carry all three.
    Track,
}

impl Kind {
    pub const ALL: [Kind; 4] = [Kind::Ui, Kind::Pak, Kind::Database, Kind::Track];

    pub fn parse(s: &str) -> Option<Self> {
        Self::ALL.into_iter().find(|k| k.name() == s)
    }

    pub fn name(self) -> &'static str {
        match self {
            Self::Ui => "ui",
            Self::Pak => "pak",
            Self::Database => "database",
            Self::Track => "track",
        }
    }

    /// The folder of the addon its files are in.
    pub fn folder(self) -> Option<&'static str> {
        match self {
            Self::Ui => Some("ui"),
            Self::Pak => Some("paks"),
            Self::Database => Some("database"),
            Self::Track => None,
        }
    }
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct Compat {
    pub game: String,
}

/// An option of the addon: its id and default, and the rest of its fields as the in-game core reads them.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct AddonOption {
    pub id: String,
    #[serde(default)]
    pub default: Value,
    #[serde(flatten)]
    pub rest: serde_json::Map<String, Value>,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct Manifest {
    pub id: String,
    pub name: String,
    pub version: Version,
    #[serde(default)]
    pub author: String,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub description: Option<String>,
    pub compat: Compat,
    /// One kind or a list of them.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub kind: Option<Value>,
    /// The module the in-game core requires to start the addon, under `/Game/UIGameface/`.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub entry: Option<String>,
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    pub options: Vec<AddonOption>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub icon: Option<String>,
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    pub requires: Vec<Requirement>,
}

impl Manifest {
    /// Reads and checks the `swofty.json` in `dir`.
    pub fn load(dir: &Path) -> Result<Self> {
        if let Some(why) = crate::games::other_game_refusal(dir, GameId::F1Manager24) {
            return Err(Error::Manifest(why));
        }
        let m: Self = crate::read_json(&dir.join(MANIFEST_FILE))?;
        m.check()?;
        Ok(m)
    }

    pub fn check(&self) -> Result<()> {
        if self.compat.game != F1_MANAGER_24.id {
            return Err(Error::Manifest(format!(
                "compat.game {} is not {}",
                self.compat.game, F1_MANAGER_24.id
            )));
        }
        if !valid_id(&self.id) {
            return Err(Error::Manifest(format!(
                "{:?} is not an addon id: use letters, digits, '.', '-' and '_'",
                self.id
            )));
        }
        if self.name.trim().is_empty() {
            return Err(Error::Manifest(format!("{} has no name", self.id)));
        }
        let (_, unknown) = self.kinds();
        if let Some(bad) = unknown.first() {
            return Err(Error::Manifest(format!(
                "{} is not a kind of {} addon: use {}",
                bad,
                F1_MANAGER_24.name,
                Kind::ALL.map(Kind::name).join(", ")
            )));
        }
        if let Some(bad) = self.icon.iter().find(|a| !inside(a)) {
            return Err(Error::Manifest(format!(
                "{bad} is not a path inside the addon's folder"
            )));
        }
        Ok(())
    }

    /// The kinds `kind` names, each once, and the names this game doesn't have.
    pub fn kinds(&self) -> (Vec<Kind>, Vec<String>) {
        let names: Vec<&str> = match &self.kind {
            Some(Value::String(s)) => vec![s.as_str()],
            Some(Value::Array(a)) => a.iter().filter_map(Value::as_str).collect(),
            _ => Vec::new(),
        };
        let mut known = Vec::new();
        let mut unknown = Vec::new();
        for n in names {
            match Kind::parse(n) {
                Some(k) if !known.contains(&k) => known.push(k),
                Some(_) => {}
                None => unknown.push(n.to_owned()),
            }
        }
        (known, unknown)
    }

    /// The folders its kinds name that `dir` lacks.
    pub fn missing(&self, dir: &Path) -> Vec<&'static str> {
        self.kinds()
            .0
            .into_iter()
            .filter_map(Kind::folder)
            .filter(|f| !dir.join(f).is_dir())
            .collect()
    }

    /// The addon as the catalog, the Addon Browser and the requirement checks read an addon.
    pub fn listing(&self) -> AddonManifest {
        let value = serde_json::json!({
            "schema_version": 1,
            "id": self.id,
            "name": self.name,
            "version": self.version.to_string(),
            "author": self.author,
            "description": self.description,
            "icon": self.icon,
            "compat": { "game": self.compat.game },
            "requires": self.requires,
        });
        serde_json::from_value(value).expect("an F1 Manager 2024 manifest reads as an addon listing")
    }
}
