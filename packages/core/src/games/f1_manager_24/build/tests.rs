use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

use super::addons::{Folder, Kind, Source};
use super::core_dir::{self, CoreDir};
use super::stock::Stock;
use super::*;
use crate::games::f1_manager_24::volta;

struct Tree(PathBuf);

impl Tree {
    fn new(tag: &str) -> Self {
        let dir = std::env::temp_dir().join(format!("swofty-f1m-build-{tag}-{}", std::process::id()));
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

    fn data(&self) -> PathBuf {
        self.0.join("data")
    }

    fn addon(&self, id: &str, kind: serde_json::Value, extra: serde_json::Value) -> PathBuf {
        let mut m = serde_json::json!({
            "id": id,
            "name": format!("Addon {id}"),
            "version": "1.0.0",
            "author": "Swofty",
            "compat": { "game": "f1_manager_24" },
            "kind": kind,
        });
        if let serde_json::Value::Object(extra) = extra {
            m.as_object_mut().unwrap().extend(extra);
        }
        let rel = format!("data/games/f1_manager_24/addons/{id}");
        self.file(&format!("{rel}/swofty.json"), m.to_string().as_bytes());
        self.0.join(rel)
    }

    fn enable(&self, ids: &[&str]) {
        self.file(
            "data/games/f1_manager_24/enabled.json",
            serde_json::json!({ "enabled": ids }).to_string().as_bytes(),
        );
    }

    fn core(&self) -> CoreDir {
        self.file("core/core.js", b"define(['swofty/lib/slots'], function () {});");
        self.file("core/lib/slots.js", b"define([], function () { return {}; });");
        self.file("core/core.json", br#"{"core":"0.1.0"}"#);
        self.file("core/README.md", b"# The core");
        self.file(
            "core/hook/RequireConfig.js",
            b"var require = { baseUrl: 'js/', paths: { swofty: '../swofty' }, deps: ['swofty/core'] };",
        );
        CoreDir(self.0.join("core"))
    }
}

impl Drop for Tree {
    fn drop(&mut self) {
        std::fs::remove_dir_all(&self.0).ok();
    }
}

#[derive(Default)]
struct FakeStock {
    sizes: BTreeMap<String, u64>,
    packages: BTreeMap<String, Vec<u8>>,
}

impl FakeStock {
    fn pages() -> Self {
        let mut s = Self::default();
        s.sizes
            .insert(format!("{}/{}", ui::UI_ROOT, hook::TARGET), hook::STOCK_SIZE);
        s
    }
}

impl Stock for FakeStock {
    fn size(&self, rel: &str) -> crate::Result<u64> {
        self.sizes
            .get(rel)
            .copied()
            .ok_or_else(|| crate::Error::Other(format!("{rel}: not in the fake paks")))
    }

    fn package(&self, rel: &str) -> crate::Result<Vec<u8>> {
        self.packages
            .get(rel)
            .cloned()
            .ok_or_else(|| crate::Error::Other(format!("{rel}: not in the fake containers")))
    }
}

fn fstring(b: &[u8], i: &mut usize) -> String {
    let n = i32::from_le_bytes(b[*i..*i + 4].try_into().unwrap()) as usize;
    *i += 4;
    let s = String::from_utf8(b[*i..*i + n - 1].to_vec()).unwrap();
    *i += n;
    s
}

fn u32_at(b: &[u8], i: usize) -> usize {
    u32::from_le_bytes(b[i..i + 4].try_into().unwrap()) as usize
}

fn u64_at(b: &[u8], i: usize) -> usize {
    u64::from_le_bytes(b[i..i + 8].try_into().unwrap()) as usize
}

/// Every file of a pak the build wrote, by its full path under the mount point.
fn read_pak(path: &Path) -> BTreeMap<String, Vec<u8>> {
    let b = std::fs::read(path).unwrap();
    let footer = b.len() - 221;
    let index = &b[u64_at(&b, footer + 25)..][..u64_at(&b, footer + 33)];
    let mut i = 0;
    let mount = fstring(index, &mut i);
    i += 4 + 8 + 4 + 8 + 8 + 20 + 4;
    let dirs = &b[u64_at(index, i)..][..u64_at(index, i + 8)];
    i += 8 + 8 + 20;
    let encoded = &index[i + 4..][..u32_at(index, i)];
    let mut out = BTreeMap::new();
    let mut j = 4;
    for _ in 0..u32_at(dirs, 0) {
        let dir = fstring(dirs, &mut j);
        let n = u32_at(dirs, j);
        j += 4;
        for _ in 0..n {
            let name = fstring(dirs, &mut j);
            let at = u32_at(dirs, j);
            j += 4;
            let offset = u32_at(encoded, at + 4);
            let size = u32_at(encoded, at + 8);
            out.insert(
                format!("{mount}{dir}{name}"),
                b[offset + 53..offset + 53 + size].to_vec(),
            );
        }
    }
    out
}

fn ui_path(rel: &str) -> String {
    format!("{MOUNT}{}/{rel}", ui::UI_ROOT)
}

fn game(stamp: &str) -> Game {
    Game {
        stamp: stamp.into(),
        build: Some("17356935".into()),
    }
}

fn run(t: &Tree, stock: &FakeStock, core: Option<&CoreDir>) -> Built {
    build(
        &build_dir(&t.data()),
        &Folder::new(&t.data()),
        stock,
        &game("stock 1"),
        core,
    )
    .unwrap()
}

#[test]
fn the_generated_pak_holds_the_core_its_loader_the_addons_and_the_registry() {
    let t = Tree::new("whole");
    let core = t.core();
    t.addon(
        "swofty.hello",
        "ui".into(),
        serde_json::json!({ "options": [{ "id": "corner", "default": "top-left" }] }),
    );
    t.file(
        "data/games/f1_manager_24/addons/swofty.hello/ui/swofty/addons/swofty.hello/main.js",
        b"define([], 1);",
    );
    t.file(
        "data/games/f1_manager_24/addon-data/swofty.hello/options.json",
        br#"{"corner":"bottom-right"}"#,
    );
    t.enable(&["swofty.hello"]);
    let built = run(&t, &FakeStock::pages(), Some(&core));

    assert_eq!(built.files.len(), 1);
    assert_eq!(built.files[0].name, "zzzz_swofty_P.pak");
    assert!(built.warnings.is_empty(), "{:?}", built.warnings);
    let pak = read_pak(&built.files[0].src);
    assert_eq!(
        pak[&ui_path("swofty/core.js")],
        b"define(['swofty/lib/slots'], function () {});"
    );
    assert!(pak.contains_key(&ui_path("swofty/lib/slots.js")));
    assert!(!pak.contains_key(&ui_path("swofty/README.md")));
    assert_eq!(
        pak[&ui_path("swofty/addons/swofty.hello/main.js")],
        b"define([], 1);"
    );

    let registry: registry::Registry = serde_json::from_slice(&pak[&ui_path(registry::PATH)]).unwrap();
    assert_eq!(registry.core.as_deref(), Some("0.1.0"));
    assert_eq!(registry.game_build.as_deref(), Some("17356935"));
    assert_eq!(registry.addons.len(), 1);
    let entry = &registry.addons[0];
    assert_eq!(entry.entry.as_deref(), Some("swofty/addons/swofty.hello/main.js"));
    assert_eq!(entry.options["corner"], "bottom-right");
    assert_eq!(entry.kind, ["ui"]);

    assert_eq!(
        pak[&ui_path(hook::TARGET)],
        std::fs::read(core.0.join("hook/RequireConfig.js")).unwrap()
    );
    assert!(!pak.keys().any(|k| k.contains("swofty/hook")));
}

#[test]
fn two_addons_replacing_one_stock_file_clash_and_the_later_one_wins() {
    let t = Tree::new("clash");
    for id in ["a.first", "b.second"] {
        t.addon(id, "ui".into(), serde_json::Value::Null);
        t.file(
            &format!("data/games/f1_manager_24/addons/{id}/ui/js/project/RaceView.js"),
            id.as_bytes(),
        );
    }
    t.file(
        "data/games/f1_manager_24/addons/a.first/ui/swofty/addons/b.second/x.js",
        b"no",
    );
    t.file("data/games/f1_manager_24/addons/a.first/ui/swofty/core.js", b"no");
    t.enable(&["a.first", "b.second"]);
    let built = run(&t, &FakeStock::pages(), None);

    assert_eq!(
        built.clashes,
        [ui::Clash {
            path: "js/project/RaceView.js".into(),
            addons: vec!["a.first".into(), "b.second".into()],
        }]
    );
    let pak = read_pak(&built.files[0].src);
    assert_eq!(pak[&ui_path("js/project/RaceView.js")], b"b.second");
    assert!(!pak.contains_key(&ui_path("swofty/addons/b.second/x.js")));
    assert!(!pak.contains_key(&ui_path("swofty/core.js")));
    assert!(built.warnings.iter().any(|w| w.contains("b.second wins")));
    assert!(
        built
            .warnings
            .iter()
            .any(|w| w.contains("ui/swofty/core.js is left out"))
    );
    assert!(
        built
            .warnings
            .iter()
            .any(|w| w.contains("not installed with this launcher"))
    );
}

#[test]
fn the_cores_loader_wins_over_an_addons_and_a_changed_stock_config_is_a_warning() {
    let t = Tree::new("hook");
    let core = t.core();
    t.addon("x.config", "ui".into(), serde_json::Value::Null);
    t.file(
        "data/games/f1_manager_24/addons/x.config/ui/js/config/RequireConfig.js",
        b"var require = {};",
    );
    t.file(
        "data/games/f1_manager_24/addons/x.config/ui/js/config/FontConfig.js",
        b"fonts",
    );
    t.enable(&["x.config"]);
    let mut stock = FakeStock::pages();
    stock
        .sizes
        .insert(format!("{}/{}", ui::UI_ROOT, hook::TARGET), 120);
    let built = run(&t, &stock, Some(&core));

    let pak = read_pak(&built.files[0].src);
    assert!(pak[&ui_path(hook::TARGET)].starts_with(b"var require = { baseUrl"));
    assert_eq!(pak[&ui_path("js/config/FontConfig.js")], b"fonts");
    assert!(
        built
            .warnings
            .iter()
            .any(|w| w.starts_with("x.config: ui/js/config/RequireConfig.js is left out")),
        "{:?}",
        built.warnings
    );
    assert!(
        built.warnings.iter().any(|w| w.contains("is 120 bytes")),
        "{:?}",
        built.warnings
    );

    let without = run(&t, &FakeStock::default(), None);
    let pak = read_pak(&without.files[0].src);
    assert_eq!(pak[&ui_path(hook::TARGET)], b"var require = {};");
}

#[test]
fn a_core_without_its_loader_is_a_warning() {
    let t = Tree::new("nohook");
    let core = t.core();
    std::fs::remove_file(core.0.join("hook/RequireConfig.js")).unwrap();
    t.enable(&[]);
    let built = run(&t, &FakeStock::pages(), Some(&core));
    assert_eq!(
        built.warnings,
        ["the core has no hook/RequireConfig.js, so the game won't load it"]
    );
}

#[test]
fn the_same_inputs_reuse_the_build_and_any_change_builds_again_byte_for_byte() {
    let t = Tree::new("cache");
    let core = t.core();
    t.addon("a.one", "ui".into(), serde_json::Value::Null);
    t.file(
        "data/games/f1_manager_24/addons/a.one/ui/swofty/addons/a.one/main.js",
        b"1",
    );
    t.enable(&["a.one"]);
    let stock = FakeStock::pages();
    let first = run(&t, &stock, Some(&core));
    assert!(!first.reused);
    let bytes = std::fs::read(&first.files[0].src).unwrap();

    let again = run(&t, &stock, Some(&core));
    assert!(again.reused);
    assert_eq!(again.files, first.files);

    t.file(
        "data/games/f1_manager_24/addon-data/a.one/options.json",
        br#"{"x":1}"#,
    );
    let changed = run(&t, &stock, Some(&core));
    assert!(!changed.reused);
    assert_ne!(changed.hash, first.hash);

    std::fs::remove_file(t.data().join("games/f1_manager_24/addon-data/a.one/options.json")).unwrap();
    std::fs::remove_file(t.data().join("games/f1_manager_24/build/built.json")).unwrap();
    let rebuilt = run(&t, &stock, Some(&core));
    assert!(!rebuilt.reused);
    assert_eq!(std::fs::read(&rebuilt.files[0].src).unwrap(), bytes);

    let other = build(
        &build_dir(&t.data()),
        &Folder::new(&t.data()),
        &stock,
        &game("stock 2"),
        Some(&core),
    )
    .unwrap();
    assert!(!other.reused);
}

#[test]
fn the_folder_source_takes_enabled_addons_in_order_and_leaves_out_broken_ones() {
    let t = Tree::new("folder");
    t.addon(
        "b.two",
        serde_json::json!(["ui", "database", "shaders"]),
        serde_json::Value::Null,
    );
    t.addon(
        "a.one",
        "pak".into(),
        serde_json::json!({ "entry": "/swofty/addons/a.one/start" }),
    );
    t.file(
        "data/games/f1_manager_24/addons/c.other/swofty.json",
        br#"{"id":"c.other","name":"C","version":"1.0.0","compat":{"game":"f1_25"}}"#,
    );
    t.enable(&["b.two", "a.one", "c.other", "d.missing", "a.one"]);
    let (on, left) = Folder::new(&t.data()).on();
    let ids: Vec<_> = on.iter().map(|a| a.id.as_str()).collect();
    assert_eq!(ids, ["b.two", "a.one"]);
    assert_eq!(on[0].kinds, [Kind::Ui, Kind::Database]);
    assert_eq!(on[0].entry, None);
    assert_eq!(on[1].entry.as_deref(), Some("swofty/addons/a.one/start.js"));
    assert_eq!(left.len(), 2);
    assert!(left[0].starts_with("c.other is left out"));
    assert!(left[1].starts_with("d.missing is left out"));
}

#[test]
fn pak_addons_keep_their_sets_under_load_order_names() {
    let t = Tree::new("paks");
    t.addon("a.ui", "ui".into(), serde_json::Value::Null);
    let one = t.addon("x_track.one", "track".into(), serde_json::Value::Null);
    for ext in ["pak", "utoc", "ucas", "txt"] {
        t.file(
            &format!("data/games/f1_manager_24/addons/x_track.one/paks/Track_P.{ext}"),
            b"x",
        );
    }
    t.addon("y.two", "pak".into(), serde_json::Value::Null);
    t.file("data/games/f1_manager_24/addons/y.two/paks/A.pak", b"a");
    t.file("data/games/f1_manager_24/addons/y.two/paks/B.pak", b"b");
    t.enable(&["a.ui", "x_track.one", "y.two"]);
    let built = run(&t, &FakeStock::pages(), None);
    let names: Vec<_> = built.files.iter().map(|f| f.name.as_str()).collect();
    assert_eq!(
        names,
        [
            "zzzz_swofty_P.pak",
            "zzzz_swofty_2_x-track.one_P.pak",
            "zzzz_swofty_2_x-track.one_P.ucas",
            "zzzz_swofty_2_x-track.one_P.utoc",
            "zzzz_swofty_3_y.two_1_P.pak",
            "zzzz_swofty_3_y.two_2_P.pak",
        ]
    );
    assert_eq!(built.files[1].src, one.join("paks/Track_P.pak"));
}

#[test]
fn track_addons_are_listed_in_the_registry_with_their_slot() {
    let t = Tree::new("tracks");
    t.addon("swofty.bahrain-reverse", "track".into(), serde_json::Value::Null);
    t.file(
        "data/games/f1_manager_24/addons/swofty.bahrain-reverse/track.json",
        br#"{"slot":"Bahrain","name":"Bahrain Reverse","country":"Bahrain"}"#,
    );
    t.enable(&["swofty.bahrain-reverse"]);
    let built = run(&t, &FakeStock::pages(), None);
    let pak = read_pak(&built.files[0].src);
    let registry: registry::Registry = serde_json::from_slice(&pak[&ui_path(registry::PATH)]).unwrap();
    assert_eq!(
        registry.tracks,
        [registry::Track {
            addon: "swofty.bahrain-reverse".into(),
            name: "Bahrain Reverse".into(),
            country: Some("Bahrain".into()),
            slot: "Bahrain".into(),
        }]
    );
}

fn fixture_db(t: &Tree) -> Vec<u8> {
    let path = t.0.join("fixture.db");
    let conn = rusqlite::Connection::open(&path).unwrap();
    conn.execute_batch(
        "CREATE TABLE Races_Tracks (TrackID INTEGER PRIMARY KEY, Name TEXT NOT NULL, Laps INTEGER NOT NULL);
         INSERT INTO Races_Tracks VALUES (1, 'AlbertPark', 58), (2, 'Bahrain', 57), (16, 'Sochi', 53);
         CREATE TABLE Padding (x BLOB);",
    )
    .unwrap();
    for _ in 0..40 {
        conn.execute("INSERT INTO Padding VALUES (zeroblob(1000))", [])
            .unwrap();
    }
    conn.execute("DELETE FROM Padding", []).unwrap();
    drop(conn);
    std::fs::read(&path).unwrap()
}

fn fixture_package(db: &[u8]) -> Vec<u8> {
    let mut p = b"\xc1\x83\x2a\x9ezen package summary".to_vec();
    p.extend_from_slice(&(db.len() as u32).to_le_bytes());
    p.extend_from_slice(db);
    p.extend_from_slice(b"\0\0\0\0trailer");
    p
}

fn names(db: &[u8], dir: &Path) -> Vec<(i64, String, i64)> {
    let path = dir.join("read.db");
    std::fs::write(&path, db).unwrap();
    let conn = rusqlite::Connection::open(&path).unwrap();
    let mut stmt = conn
        .prepare("SELECT TrackID, Name, Laps FROM Races_Tracks ORDER BY TrackID")
        .unwrap();
    stmt.query_map([], |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?)))
        .unwrap()
        .map(|r| r.unwrap())
        .collect()
}

#[test]
fn volta_finds_its_database_and_takes_back_one_no_larger() {
    let t = Tree::new("volta");
    let db = fixture_db(&t);
    let package = fixture_package(&db);
    let range = volta::sqlite_range(&package).unwrap();
    assert_eq!(&package[range.clone()], db.as_slice());

    let smaller = &db[..db.len() - 4096];
    let mut cut = smaller.to_vec();
    cut[28..32].copy_from_slice(&((smaller.len() / 4096) as u32).to_be_bytes());
    let out = volta::package(&package, &cut).unwrap();
    assert_eq!(out.len(), package.len());
    assert_eq!(&out[range.start..range.start + cut.len()], cut.as_slice());
    assert!(out[range.start + cut.len()..range.end].iter().all(|b| *b == 0));
    assert_eq!(&out[range.end..], &package[range.end..]);

    let mut bigger = db.clone();
    bigger.extend_from_slice(&[0; 4096]);
    assert!(volta::package(&package, &bigger).is_err());
    assert!(volta::sqlite_range(b"no database here").is_err());
}

#[test]
fn volta_applies_each_addons_sql_and_json_and_leaves_out_one_that_fails() {
    let t = Tree::new("apply");
    let db = fixture_db(&t);
    let ops = vec![
        volta::Ops {
            addon: "a.rename".into(),
            steps: vec![
                volta::Step::Sql {
                    file: "database/1.sql".into(),
                    text: "UPDATE Races_Tracks SET Name = 'Sakhir' WHERE TrackID = 2; SELECT * FROM Races_Tracks;".into(),
                },
                volta::Step::Op {
                    file: "database/2.json".into(),
                    n: 1,
                    op: serde_json::from_value(serde_json::json!({
                        "op": "db.set", "table": "Races_Tracks", "where": { "TrackID": 16 },
                        "field": "Laps", "value": 40
                    }))
                    .unwrap(),
                },
            ],
        },
        volta::Ops {
            addon: "b.broken".into(),
            steps: vec![volta::Step::Sql {
                file: "database/x.sql".into(),
                text: "UPDATE Races_Tracks SET Laps = 1; UPDATE Nope SET a = 1;".into(),
            }],
        },
        volta::Ops {
            addon: "c.nomatch".into(),
            steps: vec![volta::Step::Op {
                file: "database/ops.json".into(),
                n: 3,
                op: serde_json::from_value(serde_json::json!({
                    "op": "db.set", "table": "Races_Tracks", "where": { "Name": "Hockenheim" },
                    "values": { "Laps": 67 }
                }))
                .unwrap(),
            }],
        },
    ];
    let applied = volta::apply(&db, &ops, &t.0.join("work")).unwrap();
    assert_eq!(applied.applied, ["a.rename"]);
    assert_eq!(applied.failed.len(), 2);
    assert_eq!(applied.failed[0].addon, "b.broken");
    assert!(
        applied.failed[0].error.starts_with("database/x.sql: statement 2"),
        "{}",
        applied.failed[0].error
    );
    assert!(
        applied.failed[0].error.contains("Nope"),
        "{}",
        applied.failed[0].error
    );
    assert!(
        applied.failed[1].error.contains("matches no row"),
        "{}",
        applied.failed[1].error
    );
    assert!(
        applied.failed[1]
            .error
            .starts_with("database/ops.json: operation 3")
    );
    assert_eq!(
        names(&applied.db, &t.0),
        [
            (1, "AlbertPark".into(), 58),
            (2, "Sakhir".into(), 57),
            (16, "Sochi".into(), 40)
        ]
    );
    assert!(applied.db.len() < db.len(), "the vacuum drops the free pages");
}

#[test]
fn a_database_addon_changes_the_merged_volta_and_a_failing_one_is_only_a_warning() {
    let t = Tree::new("merge");
    let db = fixture_db(&t);
    let mut stock = FakeStock::pages();
    stock.packages.insert(volta::PACKAGE.into(), fixture_package(&db));
    t.addon("a.rename", "database".into(), serde_json::Value::Null);
    t.file(
        "data/games/f1_manager_24/addons/a.rename/database/rename.sql",
        b"UPDATE Races_Tracks SET Name = 'Sakhir' WHERE TrackID = 2;",
    );
    t.addon("b.bad", "database".into(), serde_json::Value::Null);
    t.file(
        "data/games/f1_manager_24/addons/b.bad/database/ops.json",
        br#"[{"op":"db.set","table":"Races_Tracks","where":{},"field":"Laps","value":1}]"#,
    );
    t.enable(&["a.rename", "b.bad"]);

    let (ops, warnings) = database::ops(&Folder::new(&t.data()).on().0);
    assert!(warnings.is_empty());
    let merged = database::merge(&stock, ops, &t.0.join("work"));
    assert_eq!(merged.lines, ["database: changed by a.rename"]);
    assert_eq!(merged.warnings.len(), 1);
    assert!(
        merged.warnings[0].starts_with("b.bad: its database changes are left out"),
        "{:?}",
        merged.warnings
    );
    let package = merged.package.unwrap();
    let range = volta::sqlite_range(&package).unwrap();
    assert_eq!(names(&package[range], &t.0)[1].1, "Sakhir");

    let built = run(&t, &stock, None);
    assert!(built.lines.iter().any(|l| l == "database: changed by a.rename"));
}

#[test]
fn the_core_is_found_from_the_variable_the_bundle_or_a_checkout() {
    let t = Tree::new("coredir");
    assert_eq!(
        core_dir::find_for(Some(t.0.join("anywhere")), Some(&t.0.join("x/swofty"))),
        Some(CoreDir(t.0.join("anywhere")))
    );
    assert_eq!(
        core_dir::find_for(None, Some(&t.0.join("bundle/bin/swofty-launcher"))),
        None
    );
    t.file("bundle/cores/f1_manager_24/core.js", b"define([], 1);");
    assert_eq!(
        core_dir::find_for(None, Some(&t.0.join("bundle/bin/swofty-launcher"))),
        Some(CoreDir(t.0.join("bundle/cores/f1_manager_24")))
    );
    t.file("repo/games/f1_manager_24/core/core.js", b"define([], 1);");
    assert_eq!(
        core_dir::find_for(None, Some(&t.0.join("repo/target/debug/swofty-launcher"))),
        Some(CoreDir(t.0.join("repo/games/f1_manager_24/core")))
    );
}

#[test]
fn the_game_build_comes_from_the_steam_librarys_app_manifest() {
    let t = Tree::new("acf");
    t.file(
        "lib/steamapps/appmanifest_2591280.acf",
        b"\"AppState\"\n{\n\t\"appid\"\t\t\"2591280\"\n\t\"buildid\"\t\t\"17356935\"\n}\n",
    );
    let game_dir = t.0.join("lib/steamapps/common/F1 Manager 2024");
    assert_eq!(stock::game_build(&game_dir).as_deref(), Some("17356935"));
    assert_eq!(stock::game_build(&t.0.join("elsewhere/x")), None);
}

#[test]
fn the_aes_key_reads_as_32_bytes() {
    let key = stock::aes_key();
    assert_eq!(key[0], 0x43);
    assert_eq!(key[31], 0xf9);
}

#[test]
fn the_real_stock_config_and_database_read_when_the_game_is_there() {
    let Some(game) = std::env::var_os("F1M_GAME_DIR").map(PathBuf::from) else {
        return;
    };
    let paks = stock::Paks::new(&game);
    assert_eq!(
        paks.size(&format!("{}/{}", ui::UI_ROOT, hook::TARGET)).unwrap(),
        hook::STOCK_SIZE
    );
    let db = volta::stock_db(&game).unwrap();
    assert!(db.starts_with(b"SQLite format 3\0"));
}

#[test]
fn the_repos_core_and_example_addon_build_into_a_pak_the_core_can_start() {
    let repo = Path::new(env!("CARGO_MANIFEST_DIR")).join("../../games/f1_manager_24");
    let core = CoreDir(repo.join("core"));
    assert!(CoreDir::holds_core(&core.0));
    let t = Tree::new("repo");
    for (rel, src) in ui::files_under(&repo.join("examples/hello-weekend")) {
        t.file(
            &format!("data/games/f1_manager_24/addons/swofty.hello-weekend/{rel}"),
            &std::fs::read(src).unwrap(),
        );
    }
    t.enable(&["swofty.hello-weekend"]);
    let built = run(&t, &FakeStock::pages(), Some(&core));
    assert!(built.warnings.is_empty(), "{:?}", built.warnings);

    let pak = read_pak(&built.files[0].src);
    assert!(pak.contains_key(&ui_path("swofty/core.js")));
    assert!(!pak.contains_key(&ui_path("swofty/README.md")));
    let loader = String::from_utf8(pak[&ui_path(hook::TARGET)].clone()).unwrap();
    assert!(loader.contains("swofty/core"), "{loader}");
    let registry: registry::Registry = serde_json::from_slice(&pak[&ui_path(registry::PATH)]).unwrap();
    let entry = registry.addons[0].entry.clone().unwrap();
    assert!(pak.contains_key(&ui_path(&entry)), "{entry}");
    assert_eq!(registry.addons[0].options["corner"], "top-right");
}
