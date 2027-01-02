//! The export folder's stamp: which folders are made, for which game and format, so a run goes on where it stopped.

use std::path::Path;

use serde::{Deserialize, Serialize};

use crate::{Result, io_err};

/// The layout of the export folder, raised when what a folder holds changes.
pub const FORMAT: u32 = 1;
const FILE: &str = "stamp.json";

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct Stamp {
    pub format: u32,
    pub game: String,
    pub done: Vec<String>,
}

impl Stamp {
    /// The stamp of `out` for `game`: the folders already made when the format and the game still match, else none.
    pub fn read(out: &Path, game: &str) -> Stamp {
        let fresh = Stamp {
            format: FORMAT,
            game: game.to_owned(),
            done: Vec::new(),
        };
        let Ok(text) = std::fs::read(out.join(FILE)) else {
            return fresh;
        };
        match serde_json::from_slice::<Stamp>(&text) {
            Ok(s) if s.format == FORMAT && s.game == game => s,
            _ => fresh,
        }
    }

    /// Writes the stamp to `out`, through a file that is renamed into place.
    pub fn write(&self, out: &Path) -> Result<()> {
        let tmp = out.join(format!("{FILE}.tmp"));
        let text = serde_json::to_vec(self).map_err(|e| crate::Error::Other(format!("stamp: {e}")))?;
        std::fs::write(&tmp, text).map_err(io_err(&tmp))?;
        std::fs::rename(&tmp, out.join(FILE)).map_err(io_err(out.join(FILE)))
    }
}

/// The game's build id: its main program's size and modified time, which change when the game is updated.
pub fn game_id(game: &Path) -> Result<String> {
    let exe = game.join("F1_25.exe");
    let meta = std::fs::metadata(&exe).map_err(io_err(&exe))?;
    let mtime = meta
        .modified()
        .map_err(io_err(&exe))?
        .duration_since(std::time::UNIX_EPOCH)
        .map_or(0, |d| d.as_secs());
    Ok(format!("{}-{mtime}", meta.len()))
}
