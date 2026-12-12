use std::path::{Path, PathBuf};

use swofty_addon::game::{GameId, StoreId, Support};

use super::*;
use crate::games::{Found, Probe, def};
use crate::session::Config;

const STEAM: StoreId = StoreId::Steam { app_id: 2_591_280 };

struct Tree(PathBuf);

impl Tree {
    fn new(tag: &str) -> Self {
        let dir = std::env::temp_dir().join(format!("swofty-f1m-{tag}-{}", std::process::id()));
        std::fs::remove_dir_all(&dir).ok();
        std::fs::create_dir_all(&dir).unwrap();
        Self(dir)
    }

    fn file(&self, rel: &str, bytes: &[u8]) -> PathBuf {
        let path = self.0.join(rel);
        std::fs::create_dir_all(path.parent().unwrap()).unwrap();
        std::fs::write(&path, bytes).unwrap();
        path
    }

    fn steam_root(&self) -> PathBuf {
        let root = self.0.join("steam");
        self.file(
            "steam/steamapps/libraryfolders.vdf",
            format!(
                r#""libraryfolders" {{ "0" {{ "path" "{}" }} }}"#,
                root.display().to_string().replace('\\', "\\\\")
            )
            .as_bytes(),
        );
        root
    }

    fn steam_copy(&self, buildid: &str, exes: &[&str]) -> PathBuf {
        self.file(
            "steam/steamapps/appmanifest_2591280.acf",
            format!(
                r#""AppState" {{ "appid" "2591280" "installdir" "F1 Manager 2024" "buildid" "{buildid}" }}"#
            )
            .as_bytes(),
        );
        let dir = self.0.join("steam/steamapps/common/F1 Manager 2024");
        std::fs::create_dir_all(&dir).unwrap();
        for exe in exes {
            self.file(
                &Path::new("steam/steamapps/common/F1 Manager 2024")
                    .join(exe)
                    .to_string_lossy(),
                b"MZ",
            );
        }
        dir
    }
}

impl Drop for Tree {
    fn drop(&mut self) {
        std::fs::remove_dir_all(&self.0).ok();
    }
}

fn probe<'a>(config: &'a Config, steam_roots: &[PathBuf], epic: &[PathBuf]) -> Probe<'a> {
    Probe {
        config,
        steam_roots: steam_roots.to_vec(),
        epic_manifests: epic.to_vec(),
    }
}

#[test]
fn it_is_the_def_its_game_id_names() {
    let d = def(GameId::F1Manager24);
    assert!(std::ptr::eq(d, &DEF));
    assert_eq!(d.info.id, "f1_manager_24");
    assert_eq!(d.info.name, "F1 Manager 2024");
    assert_eq!(d.info.support, Support::Full);
    assert!(!d.caps().online);
    assert!(!d.caps().time_trial);
    assert!(!d.caps().levels);
}

#[test]
fn a_steam_copy_is_found_by_its_root_exe_with_its_build_id() {
    let t = Tree::new("steam");
    let root = t.steam_root();
    let dir = t.steam_copy(
        "17356935",
        &["F1Manager24.exe", "F1Manager24/Binaries/Win64/F1Manager24.exe"],
    );
    let config = Config::default();
    assert_eq!(
        DEF.find(&probe(&config, std::slice::from_ref(&root), &[])),
        vec![Found {
            game: GameId::F1Manager24,
            dir,
            store: Some(STEAM),
            build_id: Some(17_356_935),
        }]
    );
}

#[test]
fn a_steam_folder_without_the_root_exe_is_not_a_copy() {
    let t = Tree::new("no-exe");
    let root = t.steam_root();
    t.steam_copy("17356935", &["F1Manager24/Binaries/Win64/F1Manager24.exe"]);
    let config = Config::default();
    assert!(DEF.find(&probe(&config, &[root], &[])).is_empty());
}

#[test]
fn an_epic_copy_is_found_by_its_manifest() {
    let t = Tree::new("epic");
    let dir = t.0.join("Epic/F1Manager2024");
    t.file("Epic/F1Manager2024/F1Manager24.exe", b"MZ");
    let item = serde_json::json!({
        "InstallLocation": dir,
        "LaunchExecutable": "F1Manager24.exe",
    });
    t.file("Manifests/f1m.item", item.to_string().as_bytes());
    let config = Config::default();
    assert_eq!(
        DEF.find(&probe(&config, &[], &[t.0.join("Manifests")])),
        vec![Found {
            game: GameId::F1Manager24,
            dir,
            store: Some(StoreId::Epic {
                exe: "F1Manager24.exe"
            }),
            build_id: None,
        }]
    );
}
