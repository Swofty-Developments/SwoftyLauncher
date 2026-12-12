//! The generated container's packages: a utoc/ucas pair beside the generated pak, for the packages the build
//! changes, such as the merged Volta. Written with `swofty_formats::unreal::iostore::ContainerWriter`.

use std::path::{Path, PathBuf};

use crate::{Error, Result};

/// Writes `packages` (path below the mount root, bytes) as `<base>.utoc` and `<base>.ucas`; gives the files written.
pub fn write(base: &Path, packages: &[(String, Vec<u8>)]) -> Result<Vec<PathBuf>> {
    let names: Vec<&str> = packages.iter().map(|(p, _)| p.as_str()).collect();
    Err(Error::Other(format!(
        "{}: writing {} needs swofty_formats::unreal::iostore::ContainerWriter",
        base.display(),
        names.join(", ")
    )))
}
