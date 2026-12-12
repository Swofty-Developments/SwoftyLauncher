//! A slot's names in the game's own text: every culture's `Volta.locres`, derived from the player's copy with the
//! slot's keys set from its record. The game's C++ (inbox mails, keys nested in other keys) and screens drawn before
//! the std's hooks read these, not the runtime `string` records.

use swofty_formats::unreal::locres::{Entry, LocMeta, LocRes};

use super::super::build::stock::Stock;
use super::Track;
use crate::Result;

/// The game's localization target, below the pak mount root.
pub const TARGET: &str = "F1Manager24/Content/Localization/Volta";

/// The track's text, a slot id and its base's, for each track built.
pub type Named<'a> = (&'a Track, u32, u32);

/// Every culture's `Volta.locres` with the built slots' names, by path below the pak mount root. A culture the record
/// has no text for takes its English; a country or city the record leaves out is the base track's in that culture.
/// A culture without one of the keys gets it with the native culture's hashes.
pub fn localized(tracks: &[Named], stock: &dyn Stock) -> Result<Vec<(String, Vec<u8>)>> {
    let meta = LocMeta::parse(&stock.file(&format!("{TARGET}/Volta.locmeta"))?)?;
    let native = LocRes::parse(&stock.file(&format!("{TARGET}/{}", meta.native_locres))?)?;
    let mut out = Vec::new();
    for culture in &meta.cultures {
        let path = format!("{TARGET}/{culture}/Volta.locres");
        let mut res = if *culture == meta.native_culture {
            native.clone()
        } else {
            LocRes::parse(&stock.file(&path)?)?
        };
        for (track, slot, base) in tracks {
            for (prefix, text) in track.keyed(culture) {
                let text = match text {
                    Some(text) => text,
                    None if slot != base => {
                        let from = format!("{prefix}_{base}");
                        match res.get("", &from).or_else(|| native.get("", &from)) {
                            Some(e) => e.text.clone(),
                            None => continue,
                        }
                    }
                    None => continue,
                };
                let key = format!("{prefix}_{slot}");
                if !res.set("", &key, &text)
                    && let Some(e) = native.get("", &key)
                {
                    res.insert(Entry { text, ..e.clone() });
                }
            }
        }
        out.push((path, res.to_bytes()?));
    }
    Ok(out)
}
