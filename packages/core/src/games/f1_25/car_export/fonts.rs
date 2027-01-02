//! The screen font: the game's own TrueType font for the wheel's screen, read from the UI package.

use std::path::Path;

use super::archive::Loaded;
use crate::Result;

/// The UI package's archive that holds the fonts, relative to the game folder.
pub const ARCHIVE: &str = "2025_asset_groups/ui_package/fonts_efigs_r_p.erp";
/// The font the game writes the screen with: its name in the archive.
pub const SCREEN: &str = "formula1-tv-600_bold_web.font";

/// The TrueType font inside a font resource's data: the first table directory whose tables all lie inside the font's
/// own length. `None` when the data holds no such font.
pub fn sfnt(data: &[u8]) -> Option<&[u8]> {
    let be16 = |at: usize| data.get(at..at + 2).map(|b| u16::from_be_bytes([b[0], b[1]]));
    let be32 = |at: usize| {
        data.get(at..at + 4)
            .map(|b| u32::from_be_bytes([b[0], b[1], b[2], b[3]]))
    };
    for at in 4..data.len().saturating_sub(12) {
        if data.get(at..at + 4) != Some(&[0, 1, 0, 0]) {
            continue;
        }
        let (Some(tables), Some(len)) = (
            be16(at + 4),
            data.get(at - 4..at)
                .map(|b| u32::from_le_bytes([b[0], b[1], b[2], b[3]]) as usize),
        ) else {
            continue;
        };
        let tables = tables as usize;
        if !(4..=64).contains(&tables) || len > data.len() - at || len < 12 + tables * 16 {
            continue;
        }
        let inside = (0..tables).all(|t| {
            let rec = at + 12 + t * 16;
            matches!((be32(rec + 8), be32(rec + 12)), (Some(off), Some(size)) if off as u64 + size as u64 <= len as u64)
        });
        if inside {
            return Some(&data[at..at + len]);
        }
    }
    None
}

/// The screen font's TrueType file, or `None` when the archive has no such font.
pub fn screen_font(game: &Path) -> Result<Option<Vec<u8>>> {
    let archive = Loaded::open(&game.join(ARCHIVE), |name, kind| {
        kind == "UIFont" && name.ends_with(SCREEN)
    })?;
    let Some(res) = archive.resources.iter().find(|r| r.name.ends_with(SCREEN)) else {
        return Ok(None);
    };
    let mut data = Vec::new();
    for f in &res.fragments {
        data.extend(f.data()?);
    }
    Ok(sfnt(&data).map(<[u8]>::to_vec))
}
