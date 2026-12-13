//! An F1 Manager 2024 addon's `swofty.json`: who it is, the game it is for, its kinds (`ui`, `pak`, `database`,
//! `track`), the module the in-game core starts it with, its options and the Swofty Std native capabilities it asks
//! for.

use std::path::Path;

use semver::Version;
use serde::{Deserialize, Serialize};
use serde_json::Value;
use swofty_addon::game::{F1_MANAGER_24, GameId};

pub use super::build::addons::Kind;
use crate::games::store::{inside, valid_id};
use crate::manifest::{AddonManifest, Category, MANIFEST_FILE, Requirement};
use crate::{Error, Result};

/// The Library's category for an addon of `kind` without its own: a track is under Tracks, database changes under
/// Career and screens under Utility; prebuilt paks can be anything.
pub fn category_of(kind: Kind) -> Option<Category> {
    match kind {
        Kind::Track => Some(Category::Tracks),
        Kind::Database => Some(Category::Career),
        Kind::Ui => Some(Category::Utility),
        Kind::Pak => None,
    }
}

/// A `category` read as F1 25's manifest reads it.
#[derive(Deserialize)]
struct Categorised {
    #[serde(default, deserialize_with = "Category::read")]
    category: Option<Category>,
}

/// Every kind, in the order a refusal names them.
const KINDS: [Kind; 4] = [Kind::Ui, Kind::Pak, Kind::Database, Kind::Track];

/// The folder of an addon the files of `kind` are in; a track carries any of them.
pub fn folder(kind: Kind) -> Option<&'static str> {
    match kind {
        Kind::Ui => Some("ui"),
        Kind::Pak => Some("paks"),
        Kind::Database => Some("database"),
        Kind::Track => None,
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
    /// The Swofty Std native capabilities its scripts call (`game`, `career.live`, ...), which arm the native core
    /// in the game while the addon is on; shown on its addon page like a permission.
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    pub native: Vec<String>,
    /// What the addon is for, as F1 25's `category`; one this launcher doesn't know reads as none.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub category: Option<Value>,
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
                KINDS.map(Kind::name).join(", ")
            )));
        }
        if let Some(bad) = self.icon.iter().find(|a| !inside(a)) {
            return Err(Error::Manifest(format!(
                "{bad} is not a path inside the addon's folder"
            )));
        }
        Ok(())
    }

    /// What a load says about the manifest without refusing it: the `native` names this launcher doesn't know,
    /// which a later launcher may.
    pub fn warnings(&self) -> Vec<String> {
        super::native::unknown(&self.native)
            .into_iter()
            .map(|n| {
                format!(
                    "{} asks for the native capability {n:?}, which this launcher doesn't know; it is left out",
                    self.id
                )
            })
            .collect()
    }

    /// The kinds `kind` names, each once, and the names this game doesn't have.
    pub fn kinds(&self) -> (Vec<Kind>, Vec<String>) {
        super::build::addons::kinds(self.kind.as_ref())
    }

    /// The folders its kinds name that `dir` lacks.
    pub fn missing(&self, dir: &Path) -> Vec<&'static str> {
        self.kinds()
            .0
            .into_iter()
            .filter_map(folder)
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
        let mut listing: AddonManifest =
            serde_json::from_value(value).expect("an F1 Manager 2024 manifest reads as an addon listing");
        listing.category = self
            .category
            .clone()
            .and_then(|c| serde_json::from_value::<Categorised>(serde_json::json!({ "category": c })).ok())
            .and_then(|c| c.category)
            .or_else(|| self.kinds().0.into_iter().find_map(category_of));
        listing
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn manifest(extra: Value) -> Manifest {
        let mut m = serde_json::json!({
            "id": "you.addon", "name": "Addon", "version": "1.0.0", "compat": { "game": "f1_manager_24" }
        });
        m.as_object_mut()
            .unwrap()
            .extend(extra.as_object().unwrap().clone());
        serde_json::from_value(m).unwrap()
    }

    #[test]
    fn the_library_category_is_the_manifests_own_else_its_kinds() {
        let category = |extra: Value| manifest(extra).listing().category;
        assert_eq!(
            category(serde_json::json!({ "kind": ["track"] })),
            Some(Category::Tracks)
        );
        assert_eq!(
            category(serde_json::json!({ "kind": "ui" })),
            Some(Category::Utility)
        );
        assert_eq!(
            category(serde_json::json!({ "kind": ["database"] })),
            Some(Category::Career)
        );
        assert_eq!(category(serde_json::json!({ "kind": ["pak"] })), None);
        assert_eq!(category(serde_json::json!({})), None);
        assert_eq!(
            category(serde_json::json!({ "kind": ["ui"], "category": "cars" })),
            Some(Category::Cars)
        );
        assert_eq!(
            category(serde_json::json!({ "kind": ["ui"], "category": "liveries" })),
            Some(Category::Cars)
        );
        assert_eq!(
            category(serde_json::json!({ "kind": ["track"], "category": "something-new" })),
            Some(Category::Tracks)
        );
        assert_eq!(
            category(serde_json::json!({ "kind": ["ui"], "category": 3 })),
            Some(Category::Utility)
        );
    }
}
