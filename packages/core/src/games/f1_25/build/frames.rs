use std::path::Path;

use swofty_formats::erp::{ErpFile, REFIT_LEVEL};

use super::files::{cached_edit, edit_key, identity};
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
    pub(super) fn fit_frames(&mut self) -> Result<()> {
        if off() {
            self.built
                .lines
                .push(format!("frames: left as they are, {OFF_ENV}=0"));
            return Ok(());
        }
        let run = self.run;
        let cache = run.store.root.join("cache").join(crate::cache::ARCHIVES_DIR);
        fit_frames(&mut self.built, &cache, &|| run.cancel())
    }
}

pub(super) fn fit_frames(built: &mut Built, cache: &Path, cancel: &dyn Fn() -> Result<()>) -> Result<()> {
    let Built {
        plan, overlay, lines, ..
    } = built;
    for (rel, src) in plan.data.iter_mut().chain(plan.added.iter_mut()) {
        if !rel.to_ascii_lowercase().ends_with(".erp") {
            continue;
        }
        cancel()?;
        let out = overlay.join("frames").join(rel);
        let key = identity(src).map(|id| edit_key("frames", &format!("{id}|{rel}|{REFIT_LEVEL}")));
        let edit = |lines: &mut Vec<String>| {
            let dir = out.parent().expect("has parent");
            std::fs::create_dir_all(dir).map_err(io_err(dir))?;
            let did = ErpFile::open(src)?.refit(&out)?;
            if did.fitted > 0 {
                lines.push(format!(
                    "frames: {rel}: {} zstd frame(s) packed again",
                    did.fitted
                ));
            }
            for kept in did.kept.iter().take(NAMED) {
                lines.push(format!("frames: {rel}: kept as it is: {kept}"));
            }
            if did.kept.len() > NAMED {
                lines.push(format!(
                    "frames: {rel}: {} more kept as they are",
                    did.kept.len() - NAMED
                ));
            }
            Ok(did.fitted)
        };
        match cached_edit(cache, key.as_deref(), &out, lines, edit) {
            Ok(0) => {}
            Ok(_) => *src = out,
            Err(e) => lines.push(format!("frames: {rel}: left as it is: {e}")),
        }
    }
    Ok(())
}
