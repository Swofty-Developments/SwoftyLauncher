//! The resources of one game archive that an export reads, loaded from the file once.

use std::path::Path;

use swofty_formats::Error as FormatError;
use swofty_formats::car_model::CarFile;
use swofty_formats::erp::{ErpFile, Resource};

use crate::Result;

/// The resources of one archive that its filter let through, with their data loaded.
pub struct Loaded {
    pub resources: Vec<Resource>,
}

impl Loaded {
    /// Opens the archive at `path` and loads every resource whose name and kind `want` accepts.
    pub fn open(path: &Path, want: impl Fn(&str, &str) -> bool) -> Result<Self> {
        let file = ErpFile::open(path)?;
        let wanted: Vec<&Resource> = file
            .erp
            .resources
            .iter()
            .filter(|r| want(&r.name, &r.kind()))
            .collect();
        let mut from = file.reader()?;
        let resources = wanted
            .into_iter()
            .map(|r| file.load_with(&mut from, r))
            .collect::<swofty_formats::Result<Vec<_>>>()?;
        Ok(Self { resources })
    }

    /// The resources of `kind`, in the archive's order.
    pub fn of_kind<'a>(&'a self, kind: &'a str) -> impl Iterator<Item = &'a Resource> + 'a {
        self.resources.iter().filter(move |r| r.kind() == kind)
    }

    pub fn get(&self, name: &str) -> Option<&Resource> {
        self.resources.iter().find(|r| r.name == name)
    }
}

impl CarFile for Loaded {
    fn names(&self) -> Vec<String> {
        self.resources.iter().map(|r| r.name.clone()).collect()
    }

    fn kind(&self, name: &str) -> Option<String> {
        self.get(name).map(|r| r.kind())
    }

    fn fragment(&self, name: &str, index: usize) -> swofty_formats::Result<Vec<u8>> {
        let res = self
            .get(name)
            .ok_or_else(|| FormatError::Format(format!("{name}: not loaded from the archive")))?;
        res.fragments
            .get(index)
            .ok_or_else(|| FormatError::Format(format!("{name}: no fragment {index}")))?
            .data()
    }

    fn set_fragment(&mut self, name: &str, _index: usize, _data: Vec<u8>) -> swofty_formats::Result<()> {
        Err(FormatError::Format(format!(
            "{name}: an export archive is read only"
        )))
    }
}
