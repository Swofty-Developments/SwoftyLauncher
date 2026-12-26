use std::path::{Path, PathBuf};

use swofty_formats::erp::{ErpFile, REFIT_LEVEL};

use super::files::{cached_edit, edit_key, identity};
use super::tracks::Tracks;
use super::{Built, Pipeline};
use crate::{Result, io_err};

/// `0` leaves the archives' zstd frames as the addons ship them.
const OFF_ENV: &str = "SWOFTY_FRAME_FIT";
/// How many frames of one archive that stay as they are the build names.
const NAMED: usize = 5;

pub(super) fn off() -> bool {
    std::env::var(OFF_ENV).is_ok_and(|v| v.trim() == "0")
}

impl Pipeline<'_, '_> {
    /// Packs the zstd frames again that make the game's decoder set aside more than its own archives do, in every
    /// archive the plan places. The game reads many at once from one fixed heap, and a track full of 8 MiB
    /// frames runs it out while the session loads. The addon's own file stays as it is.
    pub(super) fn fit_frames(&mut self, tracks: &Tracks) -> Result<()> {
        if off() {
            self.built
                .lines
                .push(format!("frames: left as they are, {OFF_ENV}=0"));
            return Ok(());
        }
        let run = self.run;
        let cache = run.store.root.join("cache").join(crate::cache::ARCHIVES_DIR);
        let dirs: Vec<(PathBuf, &str)> = run
            .order
            .iter()
            .map(|id| (run.store.addon_dir(id), id.as_str()))
            .collect();
        let owner = |rel: &str, src: &Path| {
            let from = dirs.iter().find(|(dir, _)| src.starts_with(dir));
            from.map(|(_, id)| (*id).to_owned())
                .or_else(|| track_owner(tracks, rel))
        };
        fit_frames(&mut self.built, &cache, &owner, &|| run.cancel())
    }
}

/// The addon whose track the game file `rel` belongs to: the track's code names the file or a folder it is in.
fn track_owner(tracks: &Tracks, rel: &str) -> Option<String> {
    tracks
        .kept
        .iter()
        .find(|(_, pkg, _)| in_track(rel, &pkg.track_code))
        .map(|(_, _, origin)| origin.addon.clone())
}

pub(super) fn in_track(rel: &str, code: &str) -> bool {
    rel.split('/').any(|part| {
        let name = part.split_once('.').map_or(part, |(name, _)| name);
        name.eq_ignore_ascii_case(code)
    })
}

/// `owner` names the addon a game file and its source come from, for the log.
pub(super) fn fit_frames(
    built: &mut Built,
    cache: &Path,
    owner: &dyn Fn(&str, &Path) -> Option<String>,
    cancel: &dyn Fn() -> Result<()>,
) -> Result<()> {
    let Built {
        plan, overlay, lines, ..
    } = built;
    for (rel, src) in plan.data.iter_mut().chain(plan.added.iter_mut()) {
        if !rel.to_ascii_lowercase().ends_with(".erp") {
            continue;
        }
        cancel()?;
        let out = overlay.join("frames").join(rel);
        let name = match owner(rel, src) {
            Some(addon) => format!("{addon}: {rel}"),
            None => rel.clone(),
        };
        let key = identity(src).map(|id| edit_key("frames", &format!("{id}|{name}|{REFIT_LEVEL}")));
        let edit = |lines: &mut Vec<String>| {
            let dir = out.parent().expect("has parent");
            std::fs::create_dir_all(dir).map_err(io_err(dir))?;
            let did = ErpFile::open(src)?.refit(&out)?;
            if did.fitted > 0 {
                lines.push(format!(
                    "frames: {name}: {} zstd frame(s) packed again",
                    did.fitted
                ));
            }
            for kept in did.kept.iter().take(NAMED) {
                lines.push(format!("frames: {name}: kept as it is: {kept}"));
            }
            if did.kept.len() > NAMED {
                lines.push(format!(
                    "frames: {name}: {} more kept as they are",
                    did.kept.len() - NAMED
                ));
            }
            Ok(did.fitted)
        };
        match cached_edit(cache, key.as_deref(), &out, lines, edit) {
            Ok(0) => {}
            Ok(_) => *src = out,
            Err(e) => lines.push(format!("frames: {name}: left as it is: {e}")),
        }
    }
    Ok(())
}
