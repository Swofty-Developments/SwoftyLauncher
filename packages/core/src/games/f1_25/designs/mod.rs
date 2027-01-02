//! Car designs: the liveries, parts and setups players make in Car Designer and publish to the designs server for
//! F1 25. A design is a zip of `design.json`, `thumbnail.png` and `images/<name>.png`. It is data, not an add-on: the
//! server lists it apart from the add-ons, and it counts for no creator.

pub mod api;
pub mod checks;

#[cfg(test)]
mod tests;

use serde::{Deserialize, Deserializer, Serialize};
use serde_json::Value;

use crate::online::server::listing::Uploader;

pub const ADDON: &str = "swofty.car-designer";
pub const EXTENSION: &str = "cardesign";
pub const DESIGN_FILE: &str = "design.json";
pub const THUMBNAIL_FILE: &str = "thumbnail.png";
pub const IMAGES_DIR: &str = "images/";
/// The newest `design.json` schema this launcher reads.
pub const SCHEMA: u32 = 1;
pub const ZIP_LIMIT: u64 = 24 * 1024 * 1024;
pub const UNPACKED_LIMIT: u64 = 96 * 1024 * 1024;
pub const DESIGN_LIMIT: u64 = 512 * 1024;
pub const MAX_ENTRIES: usize = 512;
pub const NAME_MAX: usize = 64;
pub const DESCRIPTION_MAX: usize = 1000;
pub const PAGE_MAX: u64 = 100;

/// What a design holds. Kinds this launcher doesn't know are `Other` and are left out of the labels and filters.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum Kind {
    Livery,
    Parts,
    Wing,
    Wheel,
    Display,
    Driver,
    #[serde(other)]
    Other,
}

impl Kind {
    pub const KNOWN: [Kind; 6] = [
        Kind::Livery,
        Kind::Parts,
        Kind::Wing,
        Kind::Wheel,
        Kind::Display,
        Kind::Driver,
    ];

    /// The word the server filters by.
    pub fn param(self) -> &'static str {
        match self {
            Self::Livery => "livery",
            Self::Parts => "parts",
            Self::Wing => "wing",
            Self::Wheel => "wheel",
            Self::Display => "display",
            Self::Driver => "driver",
            Self::Other => "",
        }
    }

    pub fn parse(s: &str) -> Option<Self> {
        Self::KNOWN.into_iter().find(|k| k.param() == s)
    }
}

#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub enum Sort {
    #[default]
    New,
    Downloads,
    Stars,
    Trending,
}

impl Sort {
    pub const ALL: [Sort; 4] = [Sort::New, Sort::Downloads, Sort::Stars, Sort::Trending];

    pub fn param(self) -> &'static str {
        match self {
            Self::New => "new",
            Self::Downloads => "downloads",
            Self::Stars => "stars",
            Self::Trending => "trending",
        }
    }

    pub fn parse(s: &str) -> Option<Self> {
        Self::ALL.into_iter().find(|v| v.param() == s)
    }
}

/// What the grid asks for: the search, the sort, the filters and the page.
#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct Query {
    pub search: String,
    pub sort: Sort,
    pub kind: Option<Kind>,
    pub car: Option<String>,
    pub season: Option<String>,
    pub by: Option<String>,
    pub offset: u64,
    pub limit: u64,
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize)]
pub struct Car {
    #[serde(default)]
    pub id: String,
    #[serde(default)]
    pub name: String,
    #[serde(default, deserialize_with = "text_or_number")]
    pub season: Option<String>,
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize)]
pub struct DesignAddon {
    #[serde(default)]
    pub id: String,
    #[serde(default)]
    pub version: String,
    #[serde(default)]
    pub name: String,
    #[serde(default)]
    pub available: bool,
}

/// A design the server lists. Unknown fields are ignored.
#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize)]
pub struct Design {
    #[serde(default)]
    pub schema: u32,
    #[serde(default)]
    pub game: String,
    #[serde(default)]
    pub id: String,
    #[serde(default)]
    pub version: u32,
    #[serde(default)]
    pub name: String,
    #[serde(default)]
    pub description: String,
    #[serde(default)]
    pub car: Car,
    #[serde(default)]
    pub kinds: Vec<Kind>,
    #[serde(default)]
    pub addons: Vec<DesignAddon>,
    #[serde(default)]
    pub uploader: Uploader,
    #[serde(default)]
    pub author: String,
    #[serde(default)]
    pub uploaded: String,
    #[serde(default)]
    pub updated: String,
    #[serde(default)]
    pub downloads: u64,
    #[serde(default)]
    pub stars: u64,
    #[serde(default)]
    pub comments: u32,
    #[serde(default)]
    pub size: u64,
    #[serde(default)]
    pub sha256: String,
    #[serde(default)]
    pub thumbnail: Option<String>,
}

impl Design {
    /// The kinds this launcher knows, in the order they are listed.
    pub fn known_kinds(&self) -> Vec<Kind> {
        Kind::KNOWN
            .into_iter()
            .filter(|k| self.kinds.contains(k))
            .collect()
    }

    /// Who to credit: the uploader, else the author the design names.
    pub fn by(&self) -> &str {
        match self.uploader.name.trim() {
            "" => self.author.as_str(),
            name => name,
        }
    }

    /// The addons the design uses that this computer doesn't have on, at the version it uses.
    pub fn addons_missing(&self, installed: &dyn Fn(&str, &str) -> bool) -> Vec<&DesignAddon> {
        self.addons
            .iter()
            .filter(|a| !installed(&a.id, &a.version))
            .collect()
    }
}

#[derive(Debug, Clone, Default, PartialEq, Eq, Deserialize)]
pub struct Listing {
    #[serde(default)]
    pub designs: Vec<Value>,
    #[serde(default)]
    pub total: u64,
}

/// One page of designs: the ones this launcher reads for F1 25, and the total the server counts.
#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct Page {
    pub designs: Vec<Design>,
    pub total: u64,
}

/// The designs of a `/v1/designs` answer; an entry this launcher can't read, or one for another game or with an id
/// that isn't 12 hex digits, is left out.
pub fn parse_list(text: &[u8]) -> Option<Page> {
    let listed: Listing = serde_json::from_slice(text).ok()?;
    let designs = listed
        .designs
        .into_iter()
        .filter_map(|v| serde_json::from_value::<Design>(v).ok())
        .filter(|d| valid_id(&d.id) && d.game == swofty_addon::game::F1_25.id)
        .collect();
    Some(Page {
        designs,
        total: listed.total,
    })
}

/// Whether `id` is a design id: 12 lowercase hex digits.
pub fn valid_id(id: &str) -> bool {
    id.len() == 12
        && id
            .bytes()
            .all(|b| b.is_ascii_digit() || (b'a'..=b'f').contains(&b))
}

fn text_or_number<'de, D: Deserializer<'de>>(d: D) -> Result<Option<String>, D::Error> {
    Ok(match Option::<Value>::deserialize(d)? {
        Some(Value::String(s)) if !s.trim().is_empty() => Some(s),
        Some(Value::Number(n)) => Some(n.to_string()),
        _ => None,
    })
}
