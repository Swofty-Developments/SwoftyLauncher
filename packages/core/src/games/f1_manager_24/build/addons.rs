//! The addons a build takes, in load order: what it needs of each one's `swofty.json`, its folder and its option
//! values, and the core's option values. [`Source`] is where they come from; [`Folder`] reads the game's addon folder
//! itself.

use std::path::{Path, PathBuf};

use serde::Deserialize;
use serde_json::{Map, Value};

use super::records::Dropped;
use crate::Result;

pub const GAME_DIR: &str = "games/f1_manager_24";
pub const ADDONS_DIR: &str = "addons";
pub const ENABLED_FILE: &str = "enabled.json";
pub const ADDON_DATA_DIR: &str = "addon-data";
pub const OPTIONS_FILE: &str = "options.json";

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
    pub fn parse(s: &str) -> Option<Self> {
        match s {
            "ui" => Some(Self::Ui),
            "pak" => Some(Self::Pak),
            "database" => Some(Self::Database),
            "track" => Some(Self::Track),
            _ => None,
        }
    }

    pub fn name(self) -> &'static str {
        match self {
            Self::Ui => "ui",
            Self::Pak => "pak",
            Self::Database => "database",
            Self::Track => "track",
        }
    }
}

/// One addon a build takes.
#[derive(Debug, Clone, PartialEq)]
pub struct OnAddon {
    pub id: String,
    pub name: String,
    pub version: String,
    pub author: String,
    pub kinds: Vec<Kind>,
    /// The addon's entry module, as a path under `/Game/UIGameface/`.
    pub entry: Option<String>,
    /// The manifest's `options`, each `{ "id": ..., "default": ..., ... }`; they become `option` records.
    pub option_list: Vec<Value>,
    /// The option values the player set.
    pub saved: Map<String, Value>,
    pub dir: PathBuf,
}

impl OnAddon {
    pub fn has(&self, kind: Kind) -> bool {
        self.kinds.contains(&kind)
    }

    /// The addon carries `kind`'s files: it is of that kind, or a track, which carries every kind.
    pub fn carries(&self, kind: Kind) -> bool {
        self.has(kind) || self.has(Kind::Track)
    }
}

/// Where a build finds the addons on.
pub trait Source {
    /// The addons on, installed and whole, in load order; and each one left out.
    fn on(&self) -> (Vec<OnAddon>, Vec<Dropped>);

    /// The player's picks where addons conflict, by [`crate::games::Conflict::key`].
    fn picks(&self) -> super::records::Picks {
        super::records::Picks::default()
    }

    /// Runtime records the launcher adds itself: the DB Editor's texts for careers' mail.
    fn strings(&self) -> Vec<super::records::Record> {
        Vec::new()
    }

    /// The core's option values the player set, such as `startup_intro`.
    fn core_options(&self) -> Map<String, Value> {
        Map::new()
    }

    /// The URL of the options bridge the in-game core reads and sets option values through while the game runs.
    fn bridge(&self) -> Option<String> {
        None
    }
}

/// Another source with the options bridge URL `url`.
pub struct Bridged<'a> {
    pub source: &'a dyn Source,
    pub url: Option<String>,
}

impl Source for Bridged<'_> {
    fn on(&self) -> (Vec<OnAddon>, Vec<Dropped>) {
        self.source.on()
    }

    fn picks(&self) -> super::records::Picks {
        self.source.picks()
    }

    fn strings(&self) -> Vec<super::records::Record> {
        self.source.strings()
    }

    fn core_options(&self) -> Map<String, Value> {
        self.source.core_options()
    }

    fn bridge(&self) -> Option<String> {
        self.url.clone()
    }
}

/// The fields of a `swofty.json` a build reads.
#[derive(Debug, Clone, Deserialize)]
struct Manifest {
    id: String,
    name: String,
    version: String,
    #[serde(default)]
    author: String,
    compat: Compat,
    #[serde(default)]
    kind: Option<Value>,
    #[serde(default)]
    entry: Option<String>,
    #[serde(default)]
    options: Vec<Value>,
}

#[derive(Debug, Clone, Deserialize)]
struct Compat {
    game: String,
}

#[derive(Debug, Clone, Default, Deserialize)]
struct Enabled {
    #[serde(default)]
    enabled: Vec<String>,
}

/// The kinds a manifest's `kind` names, one string or a list; the names this game doesn't have are given back.
pub fn kinds(kind: Option<&Value>) -> (Vec<Kind>, Vec<String>) {
    let names: Vec<&str> = match kind {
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

/// The entry module of an addon in `dir` with the id `id`, as a path under `/Game/UIGameface/`: the manifest's, or
/// `swofty/addons/<id>/main.js` when the addon has that file.
pub fn entry_of(dir: &Path, id: &str, named: Option<&str>) -> Option<String> {
    if let Some(e) = named
        .map(|e| e.trim().trim_start_matches('/'))
        .filter(|e| !e.is_empty())
    {
        return Some(match e.ends_with(".js") {
            true => e.to_owned(),
            false => format!("{e}.js"),
        });
    }
    let default = format!("swofty/addons/{id}/main.js");
    dir.join("ui").join(&default).is_file().then_some(default)
}

/// The addon folder of a data folder: `<data>/games/f1_manager_24/addons/<id>/`, the ones on and their order in
/// `enabled.json`, option values in `addon-data/<id>/options.json`, the player's picks in the store's `picks.json`.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Folder {
    pub dir: PathBuf,
}

impl Folder {
    pub fn new(root: &Path) -> Self {
        Self {
            dir: root.join(GAME_DIR),
        }
    }

    fn enabled(&self) -> Vec<String> {
        crate::read_json::<Enabled>(&self.dir.join(ENABLED_FILE))
            .map(|e| e.enabled)
            .unwrap_or_default()
    }

    fn read(&self, id: &str) -> Result<OnAddon> {
        let dir = self.dir.join(ADDONS_DIR).join(id);
        let m: Manifest = crate::read_json(&dir.join(crate::manifest::MANIFEST_FILE))?;
        if m.id != id {
            return Err(crate::Error::Manifest(format!("its swofty.json names {}", m.id)));
        }
        if m.compat.game != swofty_addon::game::F1_MANAGER_24.id {
            return Err(crate::Error::Manifest(format!(
                "compat.game {} is not {}",
                m.compat.game,
                swofty_addon::game::F1_MANAGER_24.id
            )));
        }
        let (kinds, _) = kinds(m.kind.as_ref());
        let set = self.dir.join(ADDON_DATA_DIR).join(id).join(OPTIONS_FILE);
        let saved = match crate::read_json::<Value>(&set) {
            Ok(Value::Object(values)) => values,
            _ => Map::new(),
        };
        Ok(OnAddon {
            entry: entry_of(&dir, id, m.entry.as_deref()),
            id: m.id,
            name: m.name,
            version: m.version,
            author: m.author,
            kinds,
            option_list: m.options,
            saved,
            dir,
        })
    }

    /// Every addon in the folder that reads, on or off, by id.
    pub fn installed(&self) -> Vec<OnAddon> {
        let Ok(entries) = std::fs::read_dir(self.dir.join(ADDONS_DIR)) else {
            return Vec::new();
        };
        let mut ids: Vec<String> = entries
            .flatten()
            .filter(|e| e.path().is_dir())
            .filter_map(|e| e.file_name().to_str().map(str::to_owned))
            .collect();
        ids.sort();
        ids.iter().filter_map(|id| self.read(id).ok()).collect()
    }
}

impl Source for Folder {
    fn on(&self) -> (Vec<OnAddon>, Vec<Dropped>) {
        let mut on = Vec::new();
        let mut left = Vec::new();
        for id in self.enabled() {
            if on.iter().any(|a: &OnAddon| a.id == id) {
                continue;
            }
            match self.read(&id) {
                Ok(a) => on.push(a),
                Err(e) => left.push(Dropped::of(&id, format!("{id} is left out: {e}"))),
            }
        }
        (on, left)
    }

    fn picks(&self) -> super::records::Picks {
        crate::games::f1_manager_24::addons::Store::at(self.dir.clone()).picks()
    }

    fn strings(&self) -> Vec<super::records::Record> {
        crate::games::f1_manager_24::career::strings::records(&self.dir)
    }

    fn core_options(&self) -> Map<String, Value> {
        let set = self
            .dir
            .join(ADDON_DATA_DIR)
            .join(crate::games::f1_manager_24::movies::CORE_ID)
            .join(OPTIONS_FILE);
        match crate::read_json::<Value>(&set) {
            Ok(Value::Object(values)) => values,
            _ => Map::new(),
        }
    }
}
