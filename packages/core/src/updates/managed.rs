use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::time::Duration;

use semver::{Version, VersionReq};
use sha2::{Digest, Sha256};

use crate::addons::files::{self, Problem};
use crate::launcher::Progress;
use crate::manifest::{AddonManifest, MANIFEST_FILE};
use crate::store::Store;
use crate::updates::release::{self, Asset, Failure, Release};
use crate::{Error, Result, io_err};

/// An add-on whose GitHub releases the launcher installs and keeps up to date.
#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub struct Managed {
    pub id: &'static str,
    pub name: &'static str,
    pub asset: &'static str,
    /// The GitHub repository that publishes the releases, as `owner/repo`.
    pub repo: &'static str,
    /// Whether the launcher offers it to players who do not have it. When false it is only updated once installed.
    pub offered: bool,
}

pub const SIMPLIFIED: Managed = Managed {
    id: "teamsimplified.mods",
    name: "Simplified for Swofty",
    asset: "teamsimplified.mods.swoftyaddon",
    repo: "TeamSimplified/simplified-swofty-addon",
    offered: true,
};

pub const CAR_DESIGNER: Managed = Managed {
    id: "swofty.car-designer",
    name: "Car Designer",
    asset: "swofty.car-designer.swoftyaddon",
    repo: "Swofty-Developments/CarDesignerEditorAddon",
    offered: false,
};

pub const ALL: [&Managed; 2] = [&SIMPLIFIED, &CAR_DESIGNER];

pub const ID: &str = SIMPLIFIED.id;
pub const NAME: &str = SIMPLIFIED.name;
pub const ASSET: &str = SIMPLIFIED.asset;
pub const MANIFEST_ASSET: &str = MANIFEST_FILE;
pub const LATEST_URL: &str =
    "https://api.github.com/repos/TeamSimplified/simplified-swofty-addon/releases/latest";
pub const LIST_URL: &str =
    "https://api.github.com/repos/TeamSimplified/simplified-swofty-addon/releases?per_page=20";
pub const RELEASES_URL: &str = "https://github.com/TeamSimplified/simplified-swofty-addon/releases";
const SUMS_TIMEOUT: Duration = Duration::from_secs(60);
const CACHE_DIR: &str = "cache/managed";

/// The managed add-on with this id, if there is one.
pub fn of(id: &str) -> Option<&'static Managed> {
    ALL.into_iter().find(|m| m.id == id)
}

/// Whether `id` is Simplified itself, which the multiplayer and load-order rules name.
pub fn is_managed(id: &str) -> bool {
    id == ID
}

pub fn newer(installed: Option<&Version>, release: &Version) -> bool {
    installed.is_none_or(|current| release > current)
}

pub fn installed(store: &Store, m: &Managed) -> Option<Version> {
    store.addons().ok()?.get(m.id).map(|a| a.version.clone())
}

/// The GitHub API address of the newest release of `m`.
pub fn latest_url(m: &Managed) -> String {
    format!("https://api.github.com/repos/{}/releases/latest", m.repo)
}

/// The GitHub API address of the newest releases of `m`, twenty to a page.
pub fn list_url(m: &Managed) -> String {
    format!("https://api.github.com/repos/{}/releases?per_page=20", m.repo)
}

/// The page on GitHub that lists the releases of `m`.
pub fn releases_url(m: &Managed) -> String {
    format!("https://github.com/{}/releases", m.repo)
}

pub fn fetch_latest(m: &Managed, timeout: Duration) -> std::result::Result<Release, Failure> {
    release::fetch_release(&latest_url(m), timeout)
}

pub fn fetch_releases(m: &Managed, timeout: Duration) -> std::result::Result<Vec<Release>, Failure> {
    release::fetch_json(&list_url(m), timeout)
}

pub fn package_asset<'a>(m: &Managed, release: &'a Release) -> Result<&'a Asset> {
    release
        .assets
        .iter()
        .find(|a| a.name == m.asset)
        .ok_or_else(|| Error::Other(format!("release {} has no {}", release.tag_name, m.asset)))
}

pub fn ready(m: &Managed, release: &Release) -> bool {
    package_asset(m, release).is_ok_and(|a| release::verifiable(release, a))
}

fn cache_name(tag: &str) -> String {
    tag.chars()
        .map(|c| match c {
            'a'..='z' | 'A'..='Z' | '0'..='9' | '.' | '-' | '+' => c,
            _ => '_',
        })
        .collect()
}

fn cache_dir(store: &Store, m: &Managed) -> PathBuf {
    store.root.join(CACHE_DIR).join(cache_name(m.id))
}

fn cached(store: &Store, m: &Managed, release: &Release) -> PathBuf {
    cache_dir(store, m)
        .join(cache_name(&release.tag_name))
        .join(m.asset)
}

fn hash_file(path: &Path) -> Option<(u64, String)> {
    let bytes = std::fs::read(path).ok()?;
    let sha = Sha256::digest(&bytes)
        .iter()
        .map(|b| format!("{b:02x}"))
        .collect();
    Some((bytes.len() as u64, sha))
}

static PARTS: AtomicUsize = AtomicUsize::new(0);

pub fn fetch_package(
    store: &Store,
    m: &Managed,
    release: &Release,
    progress: &dyn Progress,
) -> Result<PathBuf> {
    let asset = package_asset(m, release)?;
    if !release::verifiable(release, asset) {
        return Err(Error::Other(format!(
            "release {} has no SHA-256 for {}",
            release.tag_name, m.asset
        )));
    }
    let sums = match release.sums() {
        Some(s) => Some(release::parse_sums(&release::get_text(
            &s.browser_download_url,
            SUMS_TIMEOUT,
        )?)),
        None => None,
    };
    let file = cached(store, m, release);
    if hash_file(&file)
        .is_some_and(|(len, sha)| release::check_download(asset, len, &sha, sums.as_ref()).is_ok())
    {
        return Ok(file);
    }
    let dir = file.parent().expect("under the cache folder");
    std::fs::create_dir_all(dir).map_err(io_err(dir))?;
    let part = dir.join(format!(
        "{}.{}-{}.part",
        m.asset,
        std::process::id(),
        PARTS.fetch_add(1, Ordering::Relaxed)
    ));
    let total = asset.size.max(1) as f32;
    let text = format!("Downloading {}", release.tag_name);
    let fetched = release::download(asset, &part, &|n| progress.report(0.9 * n as f32 / total, &text))
        .and_then(|(len, sha256)| release::check_download(asset, len, &sha256, sums.as_ref()))
        .and_then(|()| std::fs::rename(&part, &file).map_err(io_err(&file)));
    std::fs::remove_file(&part).ok();
    fetched.map(|()| file)
}

fn launcher_needs(m: &Managed, manifest: &AddonManifest) -> Result<VersionReq> {
    if manifest.id != m.id {
        return Err(Error::Other(format!(
            "the manifest is for {}, not {}",
            manifest.id, m.id
        )));
    }
    Ok(manifest.compat.launcher.clone().unwrap_or(VersionReq::STAR))
}

pub(crate) struct Quiet;

impl Progress for Quiet {
    fn report(&self, _: f32, _: &str) {}
}

pub fn requirement(store: &Store, m: &Managed, release: &Release) -> Result<VersionReq> {
    let published = release
        .assets
        .iter()
        .find(|a| a.name == MANIFEST_ASSET)
        .and_then(|a| release::get_text(&a.browser_download_url, release::CHECK_TIMEOUT).ok())
        .and_then(|text| AddonManifest::parse(&text).ok())
        .and_then(|manifest| launcher_needs(m, &manifest).ok());
    match published {
        Some(needs) => Ok(needs),
        None => launcher_needs(
            m,
            &crate::addons::package::manifest(&fetch_package(store, m, release, &Quiet)?)?,
        ),
    }
}

/// Deletes the cached packages of `m` whose tags are not in `keep`. The Simplified pass also clears downloads left
/// in the old flat layout, which no other managed add-on uses.
pub fn prune(store: &Store, m: &Managed, keep: &[&str]) {
    let keep: Vec<String> = keep.iter().map(|t| cache_name(t)).collect();
    let remove = |path: PathBuf| match path.is_dir() {
        true => std::fs::remove_dir_all(&path).ok(),
        false => std::fs::remove_file(&path).ok(),
    };
    for entry in std::fs::read_dir(cache_dir(store, m))
        .into_iter()
        .flatten()
        .flatten()
    {
        if keep.iter().any(|k| entry.file_name() == k.as_str()) {
            continue;
        }
        remove(entry.path());
    }
    if m.id != SIMPLIFIED.id {
        return;
    }
    for entry in std::fs::read_dir(store.root.join(CACHE_DIR))
        .into_iter()
        .flatten()
        .flatten()
    {
        let named = entry.file_name();
        if ALL.iter().any(|a| named.to_str() == Some(a.id)) {
            continue;
        }
        remove(entry.path());
    }
}

pub fn install_release(
    store: &Store,
    m: &Managed,
    release: &Release,
    launcher: &Version,
    progress: &dyn Progress,
) -> Result<Version> {
    let file = fetch_package(store, m, release, progress)?;
    compatible(&file, m, release, launcher)?;
    progress.report(0.95, &format!("Installing {}", release.tag_name));
    let installed = store
        .install_managed_release(&file, launcher)
        .map(|manifest| manifest.version);
    if installed.is_ok()
        && let Some(dir) = file.parent()
    {
        std::fs::remove_dir_all(dir).ok();
    }
    installed
}

/// Whether Play of `profile` uses the addon.
pub fn on_in(store: &Store, profile: &str) -> bool {
    store
        .profile(profile)
        .is_ok_and(|p| !p.is_vanilla() && p.enabled().any(|id| id == ID))
}

/// The files the installed copy declares that are gone, as an antivirus removes them: its DLLs, its data and its
/// program.
pub fn missing(store: &Store, m: &Managed) -> Vec<String> {
    let Some(found) = store.addons().ok().and_then(|mut all| all.remove(m.id)) else {
        return Vec::new();
    };
    let dir = store.addons_dir().join(m.id);
    let mut gone: Vec<String> = files::check(&dir, &found)
        .into_iter()
        .filter(|d| d.stops && d.problem == Problem::Missing)
        .map(|d| d.path)
        .collect();
    let program = found.launcher.as_ref().and_then(|l| l.program());
    gone.extend(
        program
            .filter(|rel| !dir.join(rel).is_file() && !gone.iter().any(|g| g == rel))
            .map(str::to_owned),
    );
    gone
}

pub fn broken(store: &Store, m: &Managed) -> Option<Version> {
    (!missing(store, m).is_empty())
        .then(|| installed(store, m))
        .flatten()
}

/// The release of `version`, else the newest one `fits` accepts.
fn pick<'a>(
    m: &Managed,
    releases: &'a [Release],
    version: &Version,
    fits: impl Fn(&Release) -> bool,
) -> Option<&'a Release> {
    releases
        .iter()
        .find(|r| r.version().as_ref() == Some(version) && ready(m, r))
        .or_else(|| {
            let mut newest: Vec<&Release> = releases
                .iter()
                .filter(|r| !r.draft && !r.prerelease && ready(m, r) && r.version().is_some())
                .collect();
            newest.sort_by_key(|r| std::cmp::Reverse(r.version()));
            newest.into_iter().find(|r| fits(r))
        })
}

fn launcher_version() -> Version {
    Version::parse(env!("CARGO_PKG_VERSION")).expect("the workspace version")
}

/// The release to install `version` again from: its own, or the newest this launcher can run when it is gone.
pub fn release_of(
    store: &Store,
    m: &Managed,
    version: &Version,
    timeout: Duration,
) -> std::result::Result<Release, Failure> {
    let releases = fetch_releases(m, timeout)?;
    let launcher = launcher_version();
    pick(m, &releases, version, |r| {
        requirement(store, m, r).is_ok_and(|needs| needs.matches(&launcher))
    })
    .cloned()
    .ok_or_else(|| Failure::Failed(format!("no release of {} can be installed again", m.name)))
}

/// The release of `version`, asked for in a single try, for Play, which waits on it.
pub fn release_now(m: &Managed, version: &Version, timeout: Duration) -> Result<Release> {
    let url = list_url(m);
    let text = release::get_once(&url, timeout)?
        .read_to_string()
        .map_err(|e| Error::Other(format!("{url}: {e}")))?;
    let releases: Vec<Release> =
        serde_json::from_str(&text).map_err(|e| Error::Other(format!("{url}: {e}")))?;
    pick(m, &releases, version, |_| false)
        .cloned()
        .ok_or_else(|| Error::Other(format!("there is no release {version} of {}", m.name)))
}

/// Installs `release` of `m` over the installed copy, and says which of its files are gone again straight after.
pub fn install_again_for(store: &Store, m: &Managed, release: &Release) -> Result<(Version, Vec<String>)> {
    let version = install_release(store, m, release, &launcher_version(), &Quiet)?;
    Ok((version, missing(store, m)))
}

/// [`install_again_for`] for Simplified.
pub fn install_again(store: &Store, release: &Release) -> Result<(Version, Vec<String>)> {
    install_again_for(store, &SIMPLIFIED, release)
}

pub fn repair(store: &Store, m: &Managed, release: &Release) -> Result<Version> {
    let (version, gone) = install_again_for(store, m, release)?;
    if gone.is_empty() {
        return Ok(version);
    }
    Err(Error::Other(format!(
        "{} is still missing after installing {} {version}; an antivirus most likely removes it. \
         Allow {} in your antivirus, then press Play again",
        gone.join(", "),
        m.name,
        store.addons_dir().join(m.id).display()
    )))
}

// Checked before installing, because a launcher only checks an addon's
// launcher requirement when it loads it: installing first would replace a
// working copy with one the launcher then refuses to load.
fn compatible(package: &Path, m: &Managed, release: &Release, launcher: &Version) -> Result<()> {
    let needs = launcher_needs(m, &crate::addons::package::manifest(package)?)?;
    match needs.matches(launcher) {
        true => Ok(()),
        false => Err(Error::Other(format!(
            "{} {} needs Swofty Launcher {needs}, not {launcher}",
            m.name, release.tag_name
        ))),
    }
}

#[cfg(test)]
pub(crate) mod testing {
    use super::*;

    pub(crate) use super::Quiet;

    pub const PROGRAM: &str = "bin/helper";

    pub fn package(path: &Path, version: &str, launcher: &str) {
        package_with(path, version, launcher, Helper::None);
    }

    #[derive(Clone, Copy, PartialEq)]
    pub enum Helper {
        None,
        Declared,
        Shipped,
        /// Ships a native DLL, `DLL`.
        Native,
    }

    pub const DLL: &str = "native/simplified.dll";

    pub fn package_with(path: &Path, version: &str, launcher: &str, program: Helper) {
        package_for(path, &SIMPLIFIED, version, launcher, program);
    }

    pub fn package_for(path: &Path, m: &Managed, version: &str, launcher: &str, program: Helper) {
        std::fs::create_dir_all(path.parent().unwrap()).unwrap();
        let helper = match matches!(program, Helper::Declared | Helper::Shipped) {
            true => format!(
                r#","launcher":{{"program":{{"{}":"{PROGRAM}"}},"build":true}}"#,
                std::env::consts::OS
            ),
            false if program == Helper::Native => {
                format!(r#","operations":{{"native":[{{"dll":"{DLL}"}}]}}"#)
            }
            false => String::new(),
        };
        let manifest = format!(
            r#"{{"schema_version":1,"id":"{}","name":"{}","version":"{version}","author":"t","compat":{{"game":"f1_25","launcher":"{launcher}"}}{helper}}}"#,
            m.id, m.name
        );
        let mut z = zip::ZipWriter::new(std::fs::File::create(path).unwrap());
        z.start_file(MANIFEST_FILE, zip::write::SimpleFileOptions::default())
            .unwrap();
        std::io::Write::write_all(&mut z, manifest.as_bytes()).unwrap();
        if program == Helper::Shipped {
            z.start_file(PROGRAM, zip::write::SimpleFileOptions::default())
                .unwrap();
            std::io::Write::write_all(&mut z, b"helper").unwrap();
        }
        if program == Helper::Native {
            z.start_file(DLL, zip::write::SimpleFileOptions::default())
                .unwrap();
            std::io::Write::write_all(&mut z, b"MZ\x90\x00").unwrap();
        }
        z.finish().unwrap();
    }

    pub fn seed(store: &Store, version: &str, launcher: &str) -> Release {
        seed_with(store, version, launcher, Helper::None)
    }

    pub fn seed_with(store: &Store, version: &str, launcher: &str, program: Helper) -> Release {
        seed_for(store, &SIMPLIFIED, version, launcher, program)
    }

    pub fn seed_for(store: &Store, m: &Managed, version: &str, launcher: &str, program: Helper) -> Release {
        let mut release = Release {
            tag_name: format!("v{version}"),
            ..Default::default()
        };
        let file = cached(store, m, &release);
        package_for(&file, m, version, launcher, program);
        let (size, sha) = hash_file(&file).unwrap();
        release.assets.push(Asset {
            name: m.asset.into(),
            size,
            browser_download_url: format!("https://example.invalid/{version}/{}", m.asset),
            digest: Some(format!("sha256:{sha}")),
        });
        release
    }

    pub fn store(name: &str) -> Store {
        let root = std::env::temp_dir().join(format!("swofty-managed-{name}-{}", std::process::id()));
        std::fs::remove_dir_all(&root).ok();
        Store::new(root)
    }
}

#[cfg(test)]
mod tests {
    use std::collections::BTreeMap;

    use super::*;
    use crate::updates::release::SUMS_FILE;
    use testing::Helper;

    fn v(s: &str) -> Version {
        Version::parse(s).unwrap()
    }

    fn asset(name: &str, size: u64) -> Asset {
        Asset {
            name: name.into(),
            size,
            browser_download_url: format!("https://example.invalid/{name}"),
            digest: None,
        }
    }

    fn release(tag: &str) -> Release {
        Release {
            tag_name: tag.into(),
            assets: vec![asset(ASSET, 10), asset(SUMS_FILE, 98)],
            ..Default::default()
        }
    }

    #[test]
    fn knows_the_managed_addon_id() {
        assert!(is_managed(ID));
        assert!(is_managed("teamsimplified.mods"));
        assert!(!is_managed("swofty.core"));
        assert!(!is_managed("teamsimplified.mods.extra"));
    }

    #[test]
    fn lists_car_designer_as_managed_but_not_offered() {
        assert_eq!(of("swofty.car-designer"), Some(&CAR_DESIGNER));
        assert!(
            !is_managed("swofty.car-designer"),
            "the multiplayer exemptions stay Simplified's"
        );
        assert_eq!([SIMPLIFIED.offered, CAR_DESIGNER.offered], [true, false]);
        assert_eq!(CAR_DESIGNER.repo, "Swofty-Developments/CarDesignerEditorAddon");
        assert_eq!(CAR_DESIGNER.asset, "swofty.car-designer.swoftyaddon");
        assert_eq!(CAR_DESIGNER.name, "Car Designer");
    }

    #[test]
    fn simplified_urls_are_the_same_as_before() {
        assert_eq!(latest_url(&SIMPLIFIED), LATEST_URL);
        assert_eq!(list_url(&SIMPLIFIED), LIST_URL);
        assert_eq!(releases_url(&SIMPLIFIED), RELEASES_URL);
    }

    #[test]
    fn installs_only_a_newer_release() {
        assert!(newer(None, &v("0.5.0")));
        assert!(newer(Some(&v("0.4.0")), &v("0.5.0")));
        assert!(!newer(Some(&v("0.5.0")), &v("0.5.0")));
        assert!(!newer(Some(&v("0.6.0")), &v("0.5.0")));
    }

    #[test]
    fn selects_the_package_asset_and_verifies_its_sum() {
        let r = release("v0.5.0");
        assert_eq!(r.version(), Some(v("0.5.0")));
        let picked = package_asset(&SIMPLIFIED, &r).unwrap();
        assert_eq!(picked.name, ASSET);
        let good = "a".repeat(64);
        let bad = "b".repeat(64);
        let sums = BTreeMap::from([(ASSET.to_owned(), good.clone())]);
        assert!(release::check_download(picked, 10, &good, Some(&sums)).is_ok());
        assert!(release::check_download(picked, 10, &bad, Some(&sums)).is_err());
        assert!(release::check_download(picked, 9, &good, Some(&sums)).is_err());
        let empty = Release {
            assets: vec![asset(SUMS_FILE, 98)],
            ..release("v0.5.0")
        };
        assert!(package_asset(&SIMPLIFIED, &empty).is_err());
    }

    #[test]
    fn offers_only_a_release_it_can_verify() {
        assert!(ready(&SIMPLIFIED, &release("v0.5.0")));
        let unsummed = Release {
            assets: vec![asset(ASSET, 10)],
            ..release("v0.5.0")
        };
        assert!(!ready(&SIMPLIFIED, &unsummed));
        let digested = Release {
            assets: vec![Asset {
                digest: Some(format!("sha256:{}", "a".repeat(64))),
                ..asset(ASSET, 10)
            }],
            ..release("v0.5.0")
        };
        assert!(ready(&SIMPLIFIED, &digested));
        let empty = Release {
            assets: vec![asset(SUMS_FILE, 98)],
            ..release("v0.5.0")
        };
        assert!(!ready(&SIMPLIFIED, &empty));
    }

    #[test]
    fn refuses_a_release_that_needs_a_newer_launcher() {
        let r = release("v0.7.0");
        let pkg = std::env::temp_dir()
            .join(format!("swofty-managed-compat-{}", std::process::id()))
            .join(ASSET);
        testing::package(&pkg, "0.7.0", ">=1.3.0");
        assert!(compatible(&pkg, &SIMPLIFIED, &r, &v("1.3.0")).is_ok());
        assert!(compatible(&pkg, &SIMPLIFIED, &r, &v("1.4.2")).is_ok());
        let err = compatible(&pkg, &SIMPLIFIED, &r, &v("1.2.6"))
            .unwrap_err()
            .to_string();
        assert!(err.contains("needs Swofty Launcher >=1.3.0, not 1.2.6"), "{err}");
        std::fs::remove_dir_all(pkg.parent().unwrap()).ok();
    }

    #[test]
    fn installs_for_the_launcher_that_runs_next() {
        let store = testing::store("next");
        let release = testing::seed(&store, "0.7.0", ">=1.3.0");
        let quiet = Quiet;
        let err = install_release(&store, &SIMPLIFIED, &release, &v("1.2.6"), &quiet)
            .unwrap_err()
            .to_string();
        assert!(err.contains("needs Swofty Launcher >=1.3.0"), "{err}");
        assert!(
            installed(&store, &SIMPLIFIED).is_none(),
            "nothing is installed for a launcher it refuses"
        );
        assert!(
            cached(&store, &SIMPLIFIED, &release).is_file(),
            "the download is kept for later"
        );
        assert_eq!(
            install_release(&store, &SIMPLIFIED, &release, &v("1.3.0"), &quiet).unwrap(),
            v("0.7.0")
        );
        assert_eq!(installed(&store, &SIMPLIFIED), Some(v("0.7.0")));
        assert!(
            !cached(&store, &SIMPLIFIED, &release).exists(),
            "an installed download is removed"
        );
        std::fs::remove_dir_all(&store.root).ok();
    }

    #[test]
    fn reads_the_launcher_requirement_before_installing() {
        let store = testing::store("needs");
        let release = testing::seed(&store, "0.7.0", ">=1.3.0");
        assert_eq!(
            requirement(&store, &SIMPLIFIED, &release).unwrap(),
            ">=1.3.0".parse().unwrap()
        );
        let file = cached(&store, &SIMPLIFIED, &release);
        std::fs::write(&file, b"tampered").unwrap();
        assert!(
            requirement(&store, &SIMPLIFIED, &release).is_err(),
            "a cached package that fails its SHA-256 is fetched again"
        );
        std::fs::remove_dir_all(&store.root).ok();
    }

    #[test]
    fn installs_again_a_copy_that_lost_its_program() {
        let store = testing::store("repair");
        assert_eq!(broken(&store, &SIMPLIFIED), None);
        let release = testing::seed_with(&store, "0.7.0", ">=1.3.0", Helper::Shipped);
        assert_eq!(repair(&store, &SIMPLIFIED, &release).unwrap(), v("0.7.0"));
        let program = store.addons_dir().join(ID).join(testing::PROGRAM);
        assert!(program.is_file());
        assert_eq!(broken(&store, &SIMPLIFIED), None);
        std::fs::remove_file(&program).unwrap();
        assert_eq!(broken(&store, &SIMPLIFIED), Some(v("0.7.0")));
        let release = testing::seed_with(&store, "0.7.0", ">=1.3.0", Helper::Shipped);
        assert_eq!(repair(&store, &SIMPLIFIED, &release).unwrap(), v("0.7.0"));
        assert!(program.is_file());
        assert_eq!(broken(&store, &SIMPLIFIED), None);
        let without = testing::seed_with(&store, "0.7.1", ">=1.3.0", Helper::None);
        install_release(
            &store,
            &SIMPLIFIED,
            &without,
            &v(env!("CARGO_PKG_VERSION")),
            &Quiet,
        )
        .unwrap();
        assert_eq!(
            broken(&store, &SIMPLIFIED),
            None,
            "a copy with no program is not broken"
        );
        std::fs::remove_dir_all(&store.root).ok();
    }

    #[test]
    fn says_when_the_program_is_still_missing() {
        let store = testing::store("still");
        let release = testing::seed_with(&store, "0.7.0", ">=1.3.0", Helper::Declared);
        let err = repair(&store, &SIMPLIFIED, &release).unwrap_err().to_string();
        assert!(err.contains("an antivirus most likely removes it"), "{err}");
        std::fs::remove_dir_all(&store.root).ok();
    }

    #[test]
    fn installs_again_a_copy_that_lost_a_dll_its_manifest_names() {
        let store = testing::store("dll");
        let release = testing::seed_with(&store, "0.7.0", ">=1.3.0", Helper::Native);
        assert_eq!(install_again(&store, &release).unwrap(), (v("0.7.0"), Vec::new()));
        let dll = store.addons_dir().join(ID).join(testing::DLL);
        std::fs::remove_file(&dll).unwrap();
        assert_eq!(missing(&store, &SIMPLIFIED), [testing::DLL]);
        assert_eq!(broken(&store, &SIMPLIFIED), Some(v("0.7.0")));
        let release = testing::seed_with(&store, "0.7.0", ">=1.3.0", Helper::Native);
        assert_eq!(repair(&store, &SIMPLIFIED, &release).unwrap(), v("0.7.0"));
        assert!(dll.is_file());
        assert_eq!(broken(&store, &SIMPLIFIED), None);
        std::fs::remove_dir_all(&store.root).ok();
    }

    #[test]
    fn takes_the_installed_release_else_the_newest_that_fits() {
        let releases = [release("v0.8.0"), release("v0.7.0"), release("v0.9.0")];
        let tag = |version: &str, fits: fn(&Release) -> bool| {
            pick(&SIMPLIFIED, &releases, &v(version), fits).map(|r| r.tag_name.as_str())
        };
        assert_eq!(tag("0.7.0", |_| true), Some("v0.7.0"));
        assert_eq!(tag("0.6.0", |_| true), Some("v0.9.0"));
        assert_eq!(tag("0.6.0", |r| r.tag_name != "v0.9.0"), Some("v0.8.0"));
        assert_eq!(tag("0.6.0", |_| false), None);
    }

    #[test]
    fn play_uses_it_only_once_installed_and_never_in_vanilla() {
        let store = testing::store("on-in");
        assert!(!on_in(&store, "default"));
        let release = testing::seed(&store, "0.7.0", ">=1.3.0");
        install_again(&store, &release).unwrap();
        assert!(on_in(&store, "default"));
        assert!(!on_in(&store, crate::profile::VANILLA));
        std::fs::remove_dir_all(&store.root).ok();
    }

    #[test]
    fn prunes_downloads_no_release_needs() {
        let store = testing::store("prune");
        let keep = testing::seed(&store, "0.8.0", ">=1.4.0");
        let gone = testing::seed(&store, "0.7.0", ">=1.3.0");
        std::fs::write(store.root.join(CACHE_DIR).join(ASSET), b"left by 1.3.0").unwrap();
        prune(&store, &SIMPLIFIED, &[keep.tag_name.as_str()]);
        assert!(cached(&store, &SIMPLIFIED, &keep).is_file());
        assert!(!cached(&store, &SIMPLIFIED, &gone).exists());
        assert!(!store.root.join(CACHE_DIR).join(ASSET).exists());
        std::fs::remove_dir_all(&store.root).ok();
    }

    #[test]
    fn keeps_each_managed_addon_downloads_apart_by_id_and_tag() {
        let store = testing::store("apart");
        let simplified = testing::seed(&store, "0.7.0", ">=1.3.0");
        let car = testing::seed_for(&store, &CAR_DESIGNER, "0.7.0", ">=1.3.0", Helper::None);
        assert_eq!(simplified.tag_name, car.tag_name, "the two share a tag");
        assert_ne!(
            cached(&store, &SIMPLIFIED, &simplified),
            cached(&store, &CAR_DESIGNER, &car)
        );
        assert!(cached(&store, &SIMPLIFIED, &simplified).is_file());
        assert!(cached(&store, &CAR_DESIGNER, &car).is_file());
        std::fs::remove_dir_all(&store.root).ok();
    }

    #[test]
    fn prune_never_deletes_another_managed_addons_downloads() {
        let store = testing::store("prune-apart");
        let simplified = testing::seed(&store, "0.7.0", ">=1.3.0");
        let car = testing::seed_for(&store, &CAR_DESIGNER, "0.3.0", ">=1.3.0", Helper::None);
        prune(&store, &CAR_DESIGNER, &[]);
        assert!(!cached(&store, &CAR_DESIGNER, &car).exists());
        assert!(cached(&store, &SIMPLIFIED, &simplified).is_file());
        prune(&store, &SIMPLIFIED, &[]);
        assert!(!cached(&store, &SIMPLIFIED, &simplified).exists());
        std::fs::remove_dir_all(&store.root).ok();
    }

    #[test]
    fn a_car_designer_package_is_refused_as_simplified() {
        let store = testing::store("wrong-id");
        let car = testing::seed_for(&store, &CAR_DESIGNER, "0.3.0", ">=1.3.0", Helper::None);
        assert!(requirement(&store, &SIMPLIFIED, &car).is_err());
        assert!(install_release(&store, &SIMPLIFIED, &car, &v("1.3.0"), &Quiet).is_err());
        assert_eq!(installed(&store, &SIMPLIFIED), None);
        std::fs::remove_dir_all(&store.root).ok();
    }
}
