use super::{ErpBuild, Slot};
use crate::Result;
use crate::content::texture_check::{shortfall, unfit_surface};
use crate::games::{ShortTexture, TextureFault};
use crate::ops::ErpOp;

const SURFACE: &str = "GfxSurfaceRes";

/// A surface as it was before an origin first wrote over it.
pub(super) struct Earlier {
    writer: Option<String>,
    copy: Slot,
}

/// An incomplete texture taken out of the build, and whose copy is there instead: the game's own without one.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct LeftOut {
    pub erp: String,
    pub resource: String,
    pub origin: String,
    pub instead: Option<String>,
}

fn target(op: &ErpOp) -> Option<(&str, &str)> {
    match op {
        ErpOp::ReplaceResource { erp, resource, .. } | ErpOp::AddResource { erp, resource, .. } => {
            Some((erp, resource))
        }
        ErpOp::CopyResource {
            erp,
            resource,
            rename,
            ..
        }
        | ErpOp::PutResource {
            erp,
            resource,
            rename,
            ..
        } => Some((erp, rename.as_deref().unwrap_or(resource))),
        _ => None,
    }
}

impl ErpBuild<'_> {
    /// Keeps the surface `op` is about to write over, the first time `origin` does.
    pub(super) fn keep_earlier(&mut self, op: &ErpOp, origin: &str) -> Result<()> {
        if let ErpOp::RemoveResource { erp, resource } = op {
            self.earlier.remove(&(erp.clone(), resource.clone()));
        }
        let Some((erp, name)) = target(op) else {
            return Ok(());
        };
        let key = (erp.to_owned(), name.to_owned());
        let writer = self.writers.get(&key);
        if writer.is_some_and(|w| w == origin) {
            return Ok(());
        }
        let writer = writer.cloned();
        let archive = self.erp(erp)?;
        let Ok(Some(i)) = archive.position(name) else {
            return Ok(());
        };
        if archive.entry(&archive.slots[i]).kind() != SURFACE {
            return Ok(());
        }
        let copy = match &archive.slots[i] {
            Slot::Stock(j) => Slot::Stock(*j),
            Slot::Owned(r) => Slot::Owned(r.clone()),
        };
        self.earlier
            .entry(key)
            .or_default()
            .push(Earlier { writer, copy });
        Ok(())
    }

    /// Puts the last complete copy back over every surface that ended up with fewer bytes than its header needs.
    /// One with no complete copy under it, such as a texture an addon adds, stays.
    pub fn drop_short_textures(&mut self) -> Result<Vec<LeftOut>> {
        let mut histories: Vec<_> = std::mem::take(&mut self.earlier).into_iter().collect();
        histories.sort_by(|a, b| a.0.cmp(&b.0));
        let mut out = Vec::new();
        for (key, mut history) in histories {
            let (erp, name) = &key;
            let Some(archive) = self.erps.get_mut(erp) else {
                continue;
            };
            let Ok(Some(i)) = archive.position(name) else {
                continue;
            };
            let Slot::Owned(now) = &archive.slots[i] else {
                continue;
            };
            if unfit_surface(now).is_none() {
                continue;
            }
            let mut left = vec![self.writers.get(&key).cloned()];
            let whole = loop {
                let Some(earlier) = history.pop() else {
                    break None;
                };
                let short = match &earlier.copy {
                    Slot::Owned(r) => unfit_surface(r).is_some(),
                    Slot::Stock(j) => {
                        unfit_surface(&archive.file.load(&archive.file.erp.resources[*j])?).is_some()
                    }
                };
                if !short {
                    break Some(earlier);
                }
                left.push(earlier.writer);
            };
            let Some(Earlier { writer, copy }) = whole else {
                continue;
            };
            archive.slots[i] = copy;
            match &writer {
                Some(w) => self.writers.insert(key.clone(), w.clone()),
                None => self.writers.remove(&key),
            };
            out.extend(left.into_iter().flatten().map(|origin| LeftOut {
                erp: erp.clone(),
                resource: name.clone(),
                origin,
                instead: writer.clone(),
            }));
        }
        Ok(out)
    }

    /// The textures the ops wrote that are still short of bytes, arrays among them, each under the addon that
    /// last wrote it: these archives are made by the build, so no scan of the addons' files finds them.
    pub fn short_written(&self) -> Vec<ShortTexture> {
        let mut out = Vec::new();
        for (erp, archive) in &self.erps {
            for r in archive.written().filter(|r| r.kind() == SURFACE) {
                let Some(origin) = self.writers.get(&(erp.clone(), r.name.clone())) else {
                    continue;
                };
                let head = r.fragments.first().and_then(|f| f.data().ok());
                let (Some(head), Some(pixels)) = (head, r.fragments.get(1)) else {
                    continue;
                };
                if let Some((have, need, TextureFault::Short)) =
                    shortfall(&head, pixels.size, None, &|_| None)
                {
                    out.push(ShortTexture {
                        addon: origin.split(" (").next().unwrap_or(origin).to_owned(),
                        file: erp.clone(),
                        texture: r.name.clone(),
                        have,
                        need,
                        fault: TextureFault::Short,
                    });
                }
            }
        }
        out
    }
}
