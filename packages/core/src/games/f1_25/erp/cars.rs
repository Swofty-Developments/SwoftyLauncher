use std::collections::BTreeSet;
use std::path::Path;

use swofty_addon::ops::writable;
use swofty_formats::car_model::CarFile;
use swofty_formats::erp::{Erp, ErpFile, Packer, Resource};

use super::archive::Slot;
use super::{ErpBuild, fail, unread};
use crate::Result;

/// The resources of one car archive a `car.*` op edits, as [`CarFile`]. Its writes are the only ones a car op
/// makes: a resource whose kind is not one of [`swofty_addon::ops::WRITABLE_KINDS`] is refused.
#[derive(Clone)]
pub struct CarResources {
    resources: Vec<Resource>,
    changed: BTreeSet<usize>,
    packer: Packer,
    /// The archive's header and version, with no resources.
    template: Erp,
}

fn guard(name: &str, kind: &str) -> swofty_formats::Result<()> {
    match writable(kind) {
        true => Ok(()),
        false => Err(swofty_formats::Error::Format(format!(
            "{name} is a {kind}, which a car op may not write"
        ))),
    }
}

impl CarResources {
    /// Every resource of the car archive at `path`, loaded, as the car archive's own copy.
    pub fn open(path: &Path) -> Result<Self> {
        let file = ErpFile::open(path).map_err(unread(path.display()))?;
        let resources = file
            .erp
            .resources
            .iter()
            .map(|r| file.load(r))
            .collect::<swofty_formats::Result<Vec<_>>>()
            .map_err(unread(path.display()))?;
        Ok(Self {
            resources,
            changed: BTreeSet::new(),
            packer: Packer::default(),
            template: Erp {
                resources: Vec::new(),
                ..file.erp.clone()
            },
        })
    }

    pub fn resource(&self, name: &str) -> Option<&Resource> {
        self.resources.iter().find(|r| r.name == name)
    }

    /// Puts `resource` in place of the one of the same name, which must have the same kind and a writable one.
    pub fn put_resource(&mut self, resource: Resource) -> Result<()> {
        let at = self
            .resources
            .iter()
            .position(|r| r.name == resource.name)
            .ok_or_else(|| fail(format!("{} is not in the car archive", resource.name)))?;
        let kind = resource.kind();
        if kind != self.resources[at].kind() {
            return Err(fail(format!(
                "{} changes kind from {} to {kind}",
                resource.name,
                self.resources[at].kind()
            )));
        }
        guard(&resource.name, &kind).map_err(crate::Error::Formats)?;
        self.resources[at] = resource;
        self.changed.insert(at);
        Ok(())
    }

    /// Adds `resource`, whose name the archive must not have, of a writable kind.
    pub fn add_resource(&mut self, resource: Resource) -> Result<()> {
        if self.resource(&resource.name).is_some() {
            return Err(fail(format!("{} is already in the car archive", resource.name)));
        }
        guard(&resource.name, &resource.kind()).map_err(crate::Error::Formats)?;
        self.changed.insert(self.resources.len());
        self.resources.push(resource);
        Ok(())
    }

    /// The car archive with its changed resources, as an archive of those alone, for the build's cache.
    pub fn changed_archive(&self) -> Result<Vec<u8>> {
        let resources = self.changed.iter().map(|&i| self.resources[i].clone()).collect();
        let mut erp = Erp {
            resources,
            ..self.template.clone()
        };
        erp.to_bytes().map_err(crate::Error::Formats)
    }

    /// Puts the resources of a [`CarResources::changed_archive`] in place, each by its name, and adds its new ones.
    pub fn put_changed(&mut self, bytes: &[u8]) -> Result<()> {
        let erp = Erp::parse(bytes).map_err(crate::Error::Formats)?;
        for r in erp.resources {
            match self.resource(&r.name) {
                Some(_) => self.put_resource(r)?,
                None => self.add_resource(r)?,
            }
        }
        Ok(())
    }

    fn index(&self, name: &str) -> swofty_formats::Result<usize> {
        self.resources
            .iter()
            .position(|r| r.name == name)
            .ok_or_else(|| swofty_formats::Error::Format(format!("{name} is not in the car archive")))
    }
}

impl CarFile for CarResources {
    fn names(&self) -> Vec<String> {
        self.resources.iter().map(|r| r.name.clone()).collect()
    }

    fn kind(&self, name: &str) -> Option<String> {
        self.resources.iter().find(|r| r.name == name).map(Resource::kind)
    }

    fn fragment(&self, name: &str, index: usize) -> swofty_formats::Result<Vec<u8>> {
        let r = &self.resources[self.index(name)?];
        r.fragments
            .get(index)
            .ok_or_else(|| swofty_formats::Error::Format(format!("{name}: no fragment {index}")))?
            .data()
    }

    fn set_fragment(&mut self, name: &str, index: usize, data: Vec<u8>) -> swofty_formats::Result<()> {
        let at = self.index(name)?;
        guard(name, &self.resources[at].kind())?;
        self.resources[at].set_fragment_with(&self.packer, index, &data)?;
        self.changed.insert(at);
        Ok(())
    }
}

impl ErpBuild<'_> {
    /// Whether the archive `rel` as it stands has a resource whose name ends in `ending`, read without writing the
    /// archive. An archive the build does not have is a miss.
    pub fn holds(&mut self, rel: &str, ending: &str) -> bool {
        self.load(rel).is_ok()
            && self
                .erps
                .get(rel)
                .is_some_and(|a| a.slots.iter().any(|s| a.name(s).ends_with(ending)))
    }

    /// The content key of the archive `rel` as it stands, for a cache of what `car.*` ops make of it.
    pub fn car_key(&mut self, rel: &str) -> Result<Option<String>> {
        self.load(rel)?;
        Ok(self.erps.get(rel).and_then(|a| a.key()))
    }

    /// Edits the car archive `rel` through `edit`. The edit runs on a copy; when it succeeds its changed resources
    /// replace the archive's, written by `origin`, and the copy is returned. An error leaves the archive as it was.
    pub fn edit_car(
        &mut self,
        rel: &str,
        origin: &str,
        edit: &mut dyn FnMut(&mut CarResources) -> Result<()>,
    ) -> Result<CarResources> {
        if !swofty_addon::ops::is_car_archive(rel) && !swofty_addon::ops::is_fom_copy_archive(rel) {
            return Err(fail(format!("{rel} is not a car archive")));
        }
        self.load(rel)?;
        let archive = self.erps.get(rel).expect("loaded above");
        let mut resources = Vec::with_capacity(archive.slots.len());
        for slot in &archive.slots {
            resources.push(match slot {
                Slot::Stock(i) => archive
                    .file
                    .load(&archive.file.erp.resources[*i])
                    .map_err(unread(rel))?,
                Slot::Owned(r) => r.clone(),
            });
        }
        let mut car = CarResources {
            resources,
            changed: BTreeSet::new(),
            packer: self.packer.clone(),
            template: Erp {
                resources: Vec::new(),
                ..archive.file.erp.clone()
            },
        };
        edit(&mut car)?;
        let changed: Vec<usize> = car.changed.iter().copied().collect();
        let archive = self.erps.get_mut(rel).expect("loaded above");
        for &i in &changed {
            let owned = Slot::Owned(car.resources[i].clone());
            // A resource the edit added comes after the archive's own, in the order it was added.
            match archive.slots.get_mut(i) {
                Some(slot) => *slot = owned,
                None => archive.slots.push(owned),
            }
            self.writers
                .insert((rel.to_owned(), car.resources[i].name.clone()), origin.to_owned());
        }
        if !changed.is_empty() && !self.origins.iter().any(|o| o == origin) {
            self.origins.push(origin.to_owned());
        }
        Ok(car)
    }
}
