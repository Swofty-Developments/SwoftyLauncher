//! The `movie` registry's build half: one of the game's videos replaced by an MP4 in an addon. The game plays its
//! movies from H.264 MP4 files through Windows Media Foundation (its WebM path is switched off on PC: `UseWebM` is
//! false), so the build puts the addon's file at the stock movie's path inside the generated pak, which the game
//! reads over its own paks; the stock file stays as it is. Records come in settled: one per key. The core's Swofty
//! startup intro is the `startup` movie while its `startup_intro` option is on and no addon's `startup` record is
//! used, so any addon's beats it without a conflict.

#[cfg(test)]
mod tests;

use std::path::Path;

use serde_json::{Map, Value, json};

use super::build::apply::{Applier, Ctx, Out};
use super::build::records::{self, Record};
use super::tracks::addon_file;
use crate::{Error, Result};

pub const REGISTRY: &str = "movie";

/// The core's id, under which its option values are kept like an addon's.
pub const CORE_ID: &str = swofty_addon::CORE_ID;
/// The core's option for its startup intro: on unless the player turned it off.
pub const STARTUP_INTRO: &str = "startup_intro";
/// The key of the movie the game plays when it starts.
pub const STARTUP: &str = "startup";

/// The Swofty startup intro, made with `addons/swoftymod/startup_intro/tools/make_intro.py --format f1m`; the video
/// and generator are vmknolle's work, as for F1 25's.
pub const INTRO: &[u8] = include_bytes!("../../../../../games/f1_manager_24/startup_intro/startup.mp4");

/// One of the game's videos: its key and the stock MP4 the game plays it from, below the pak mount point.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Movie {
    pub key: &'static str,
    /// When the game shows it.
    pub when: &'static str,
    pub path: &'static str,
}

pub const MOVIES: [Movie; 3] = [
    Movie {
        key: STARTUP,
        when: "when the game starts, before the main menu",
        path: "F1Manager24/Content/Movies/Title/F1_Final_Comp_RENDER_25FPS_1.mp4",
    },
    Movie {
        key: "new_career",
        when: "when a new career starts",
        path: "F1Manager24/Content/Movies/NewCareer/INGAME_CAREER_VIDEO.mp4",
    },
    Movie {
        key: "create_a_team",
        when: "when a new Create a Team career starts",
        path: "F1Manager24/Content/Movies/NewCareer/INGAME_CAT_VIDEO.mp4",
    },
];

impl Movie {
    pub fn by_key(key: &str) -> Option<&'static Movie> {
        MOVIES.iter().find(|m| m.key == key)
    }
}

/// Whether `bytes` start like an MP4: an ISO media `ftyp` box.
pub fn is_mp4(bytes: &[u8]) -> bool {
    bytes.get(4..8) == Some(b"ftyp")
}

/// The core's options, as a manifest lists them.
pub fn core_options() -> Vec<Value> {
    vec![json!({
        "id": STARTUP_INTRO,
        "type": "toggle",
        "label": "Swofty startup intro",
        "description": "Play the 6 second Swofty logo intro in place of F1 Manager 2024's title sequence when the game starts. Another addon that replaces the startup movie takes its place. Applies the next time you press Play.",
        "default": true,
        "multiplayer": "cosmetic"
    })]
}

/// Whether the core's startup intro is on with the core option values `set` the player set.
pub fn intro_on(set: &Map<String, Value>) -> bool {
    set.get(STARTUP_INTRO).and_then(Value::as_bool).unwrap_or(true)
}

/// Whether a record's `when` holds for its addon's option `values`; a record without one always does.
pub fn when_holds(data: &Value, values: &Map<String, Value>) -> bool {
    let Some(when) = data.get("when") else {
        return true;
    };
    let have = when
        .get("option")
        .and_then(Value::as_str)
        .and_then(|o| values.get(o))
        .unwrap_or(&Value::Null);
    match (when.get("is"), when.get("not")) {
        (Some(want), _) => have == want,
        (None, Some(other)) => have != other,
        (None, None) => true,
    }
}

pub struct Movies;

impl Applier for Movies {
    fn registry(&self) -> &'static str {
        REGISTRY
    }

    fn apply(&self, records: &[Record], cx: &Ctx, out: &mut Out) {
        let mut taken = Vec::new();
        for r in records {
            let Some(addon) = cx.on.iter().find(|a| a.id == r.addon) else {
                continue;
            };
            if !when_holds(&r.data, &records::option_values(cx.resolved, addon)) {
                out.lines
                    .push(format!("movie {}: {} is off by its when", r.key, r.id));
                continue;
            }
            match place(r, &addon.dir) {
                Ok((movie, bytes)) => {
                    out.files.push((movie.path.to_owned(), bytes));
                    out.lines.push(format!("movie {}: {}", movie.key, r.id));
                    taken.push(movie.key);
                }
                Err(e) => out.warnings.push(format!(
                    "{}: {}: movie {} is left out: {e}",
                    r.addon, r.file, r.key
                )),
            }
        }
        if !taken.contains(&STARTUP) && intro_on(cx.core) {
            let startup = Movie::by_key(STARTUP).expect("the catalogue has the startup movie");
            out.files.push((startup.path.to_owned(), INTRO.to_vec()));
            out.lines.push(format!(
                "movie {STARTUP}: the Swofty startup intro ({CORE_ID} option {STARTUP_INTRO})"
            ));
        }
    }
}

fn place(r: &Record, dir: &Path) -> Result<(&'static Movie, Vec<u8>)> {
    let movie = Movie::by_key(&r.key)
        .ok_or_else(|| Error::Other(format!("the movies are {}", MOVIES.map(|m| m.key).join(", "))))?;
    let rel = r
        .data
        .get("file")
        .and_then(Value::as_str)
        .ok_or_else(|| Error::Other("it names no file".into()))?;
    let bytes = addon_file(dir, rel)?;
    match is_mp4(&bytes) {
        true => Ok((movie, bytes)),
        false => Err(Error::Other(format!("{rel} is not an MP4 file"))),
    }
}
