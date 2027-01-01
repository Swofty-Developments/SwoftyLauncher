use swofty_formats::emb;
use swofty_formats::erp::{Erp, Fragment, HEADER_LEN, MAGIC, Resource, STORED};

use super::archives::install_ops;
use super::*;
use crate::content::texture_scan::{known_car_bindings, short_textures};

const CAR: &str = "2025_asset_groups/f1_2026_vehicle_package/teams/audi/wep/audi.erp";
const BINDING: &str = "eaid://f1_2026_vehicle_package/teams/audi/idf/audi.emb?context=1";

fn binding(slot: &str) -> Vec<u8> {
    let data = emb::write(&[(slot.to_owned(), "eaid://a.material".to_owned())]);
    let mut header = [0u8; HEADER_LEN];
    header[..4].copy_from_slice(MAGIC);
    header[4..8].copy_from_slice(&3u32.to_le_bytes());
    let mut kind = [0u8; 16];
    kind[..13].copy_from_slice(b"GfxMatBindRes");
    Erp {
        header,
        version: 3,
        resources: vec![Resource {
            name: BINDING.into(),
            kind,
            unk: vec![0; 4],
            fragments: vec![Fragment::new(*b"temp", data.len() as u64, 0, STORED, data)],
            hash: [0; 16],
        }],
    }
    .to_bytes()
    .unwrap()
}

#[test]
fn a_binding_the_build_does_not_use_is_not_warned_of() {
    if loader_dir().is_some() {
        return;
    }
    let root = std::env::temp_dir().join(format!("swofty-build-bindings-{}", std::process::id()));
    std::fs::remove_dir_all(&root).ok();
    let dir = root.join("game");
    std::fs::create_dir_all(dir.join("game_package/gamedatabases")).unwrap();
    std::fs::create_dir_all(dir.join(CAR).parent().unwrap()).unwrap();
    std::fs::write(dir.join(crate::GAME_EXE), "exe").unwrap();
    std::fs::write(dir.join(GVDB), Gvdb::default().to_bytes()).unwrap();
    std::fs::write(dir.join(CAR), binding("body")).unwrap();
    let game = Game {
        identity: Identity::detect(&dir, Some(1)).unwrap(),
        dir,
        user_reg: None,
    };
    let store = Store::new(root.join("data"));
    let put = format!(r#"{{"op":"file.put","source":"car.erp","target":"{CAR}"}}"#);
    install_ops(
        &store,
        &root,
        "a.bare",
        "Bare",
        &put,
        &[("car.erp", binding("wing"))],
    );
    install_ops(
        &store,
        &root,
        "b.good",
        "Good",
        &put,
        &[("car.erp", binding("body"))],
    );
    let ids = ["a.bare".to_owned(), "b.good".to_owned()];
    short_textures(&store, &ids);
    let warned = || {
        known_car_bindings(&store, "default", &ids)
            .into_iter()
            .map(|b| (b.addon, b.cars))
            .collect::<Vec<_>>()
    };
    let bare = vec![("a.bare".to_owned(), vec!["audi".to_owned()])];
    assert_eq!(warned(), bare, "without a build every file counts");

    let build_now = || {
        let built = build(&store, "default", &game).unwrap();
        let plan = built.overlay.join(crate::build::PLAN_FILE);
        if !plan.is_file() {
            std::fs::write(plan, "{}").unwrap();
        }
    };
    build_now();
    assert_eq!(warned(), Vec::new(), "the later put replaces the bare one");

    store
        .update_profile("default", |p| p.set_enabled("b.good", false))
        .unwrap();
    build_now();
    assert_eq!(warned(), bare, "the build that uses it says so");
    std::fs::remove_dir_all(&root).ok();
}
