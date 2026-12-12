use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

use serde_json::{Value, json};
use swofty_formats::unreal::iostore::StoreEntry;
use swofty_formats::unreal::pak::PakReader;

use super::*;
use crate::games::f1_manager_24::addons::{self, Store};
use crate::games::f1_manager_24::build::addons::Folder;
use crate::games::f1_manager_24::build::records::Schemas;
use crate::games::f1_manager_24::build::stock::Stock;
use crate::games::f1_manager_24::build::{self, Built, Game, Std};

const MP4: &[u8] = b"\0\0\0\x18ftypisom an addon's mp4";

struct Data(PathBuf);

impl Data {
    fn new(tag: &str) -> Self {
        let dir = std::env::temp_dir().join(format!("swofty-f1m-movies-{tag}-{}", std::process::id()));
        std::fs::remove_dir_all(&dir).ok();
        std::fs::create_dir_all(&dir).unwrap();
        Self(dir)
    }

    fn file(&self, rel: &str, bytes: &[u8]) {
        let path = self.0.join("games/f1_manager_24").join(rel);
        std::fs::create_dir_all(path.parent().unwrap()).unwrap();
        std::fs::write(path, bytes).unwrap();
    }

    fn addon(&self, id: &str, options: Value, records: Value) {
        let manifest = json!({
            "id": id,
            "name": format!("Addon {id}"),
            "version": "1.0.0",
            "author": "Swofty",
            "compat": { "game": "f1_manager_24" },
            "options": options,
        });
        self.file(
            &format!("addons/{id}/swofty.json"),
            manifest.to_string().as_bytes(),
        );
        self.file(
            &format!("addons/{id}/registry/movies.json"),
            json!({ "records": records }).to_string().as_bytes(),
        );
        self.file(&format!("addons/{id}/movies/intro.mp4"), MP4);
    }

    fn enable(&self, ids: &[&str]) {
        self.file("enabled.json", json!({ "enabled": ids }).to_string().as_bytes());
    }

    fn build(&self) -> Built {
        let std_lib = Std {
            schemas: Schemas::built_in(),
            appliers: vec![Box::new(Movies)],
            ..Std::default()
        };
        let game = Game {
            stamp: "stock 1".into(),
            build: None,
            culture: None,
        };
        let mut built = build::build(
            &build::build_dir(&self.0),
            &Folder::new(&self.0),
            &NoStock,
            &game,
            &std_lib,
        )
        .unwrap();
        built
            .warnings
            .retain(|w| !w.starts_with("Swofty Std for F1 Manager 2024 is not installed"));
        built
    }
}

impl Drop for Data {
    fn drop(&mut self) {
        std::fs::remove_dir_all(&self.0).ok();
    }
}

struct NoStock;

impl Stock for NoStock {
    fn size(&self, rel: &str) -> crate::Result<u64> {
        Err(crate::Error::Other(format!("{rel}: no stock here")))
    }

    fn file(&self, rel: &str) -> crate::Result<Vec<u8>> {
        Err(crate::Error::Other(format!("{rel}: no stock here")))
    }

    fn package(&self, rel: &str) -> crate::Result<Vec<u8>> {
        Err(crate::Error::Other(format!("{rel}: no stock here")))
    }

    fn store_entry(&self, rel: &str) -> crate::Result<StoreEntry> {
        Err(crate::Error::Other(format!("{rel}: no stock here")))
    }
}

fn pak(built: &Built) -> BTreeMap<String, Vec<u8>> {
    let path = &built.files.iter().find(|f| f.name.ends_with(".pak")).unwrap().src;
    let reader = PakReader::new(std::io::Cursor::new(std::fs::read(path).unwrap()), None).unwrap();
    reader
        .entries()
        .iter()
        .map(|e| (e.path.clone(), reader.read_entry(e).unwrap()))
        .collect()
}

fn movies_in(pak: &BTreeMap<String, Vec<u8>>) -> Vec<&str> {
    pak.keys()
        .map(String::as_str)
        .filter(|k| k.starts_with("F1Manager24/Content/Movies/"))
        .collect()
}

fn startup() -> &'static str {
    Movie::by_key(STARTUP).unwrap().path
}

#[test]
fn the_core_puts_its_intro_at_the_startup_path_unless_the_player_turned_it_off() {
    let d = Data::new("core");
    d.addon("a.ui", json!([]), json!([]));
    d.enable(&["a.ui"]);
    let built = d.build();
    assert!(built.warnings.is_empty(), "{:?}", built.warnings);
    assert!(
        built.lines.contains(
            &"movie startup: the Swofty startup intro (swofty.core option startup_intro)".to_owned()
        ),
        "{:?}",
        built.lines
    );
    let p = pak(&built);
    assert_eq!(movies_in(&p), [startup()]);
    assert_eq!(p[startup()], INTRO);
    assert!(is_mp4(INTRO));

    let store = Store::new(&d.0);
    assert_eq!(addons::core_options(&store)[STARTUP_INTRO], true);
    addons::set_core_option(&store, STARTUP_INTRO, false.into()).unwrap();
    assert_eq!(addons::core_options(&store)[STARTUP_INTRO], false);
    let built = d.build();
    assert!(!built.reused, "the core option is one of the build's inputs");
    assert!(movies_in(&pak(&built)).is_empty());
    assert!(
        !built.lines.iter().any(|l| l.starts_with("movie ")),
        "{:?}",
        built.lines
    );
}

#[test]
fn an_addons_record_lands_at_its_movies_stock_path() {
    let d = Data::new("addon");
    d.addon(
        "a.career",
        json!([]),
        json!([{ "registry": "movie", "key": "new_career", "data": { "file": "movies/intro.mp4" } }]),
    );
    d.enable(&["a.career"]);
    let built = d.build();
    assert!(built.warnings.is_empty(), "{:?}", built.warnings);
    let career = Movie::by_key("new_career").unwrap().path;
    let p = pak(&built);
    assert_eq!(movies_in(&p), [career, startup()]);
    assert_eq!(p[career], MP4);
    assert_eq!(p[startup()], INTRO);
    assert!(
        built
            .lines
            .contains(&"movie new_career: a.career/new_career".to_owned())
    );
    let registry = &p[&format!("{}/{}", build::ui::UI_ROOT, build::registry::PATH)];
    let registry: build::registry::Registry = serde_json::from_slice(registry).unwrap();
    assert!(!registry.records.contains_key(REGISTRY));
}

#[test]
fn an_addons_startup_record_beats_the_cores_intro_without_a_conflict() {
    let d = Data::new("beats");
    d.addon(
        "a.intro",
        json!([]),
        json!([{ "registry": "movie", "key": "startup", "data": { "file": "movies/intro.mp4" } }]),
    );
    d.enable(&["a.intro"]);
    let built = d.build();
    assert!(built.conflicts.is_empty(), "{:?}", built.conflicts);
    assert!(built.warnings.is_empty(), "{:?}", built.warnings);
    let p = pak(&built);
    assert_eq!(movies_in(&p), [startup()]);
    assert_eq!(p[startup()], MP4);
    assert!(
        !built.lines.iter().any(|l| l.contains("Swofty startup intro")),
        "{:?}",
        built.lines
    );
}

#[test]
fn two_addons_startup_records_conflict_and_the_later_one_wins() {
    let d = Data::new("clash");
    let record = json!([{ "registry": "movie", "key": "startup", "data": { "file": "movies/intro.mp4" } }]);
    d.addon("a.first", json!([]), record.clone());
    d.addon("b.second", json!([]), record);
    d.file(
        "addons/b.second/movies/intro.mp4",
        b"\0\0\0\x18ftypisom the second",
    );
    d.enable(&["a.first", "b.second"]);
    let built = d.build();
    assert_eq!(built.conflicts.len(), 1, "{:?}", built.conflicts);
    assert_eq!(built.conflicts[0].registry, REGISTRY);
    assert_eq!(built.conflicts[0].target, "startup");
    assert_eq!(built.conflicts[0].winner, "b.second");
    assert_eq!(pak(&built)[startup()], b"\0\0\0\x18ftypisom the second");
}

#[test]
fn a_record_switched_off_by_its_when_leaves_the_cores_intro() {
    let d = Data::new("when");
    d.addon(
        "a.intro",
        json!([{ "id": "mine", "type": "toggle", "default": false }]),
        json!([{ "registry": "movie", "key": "startup", "when": { "option": "mine", "is": true },
                 "data": { "file": "movies/intro.mp4" } }]),
    );
    d.enable(&["a.intro"]);
    let built = d.build();
    assert_eq!(pak(&built)[startup()], INTRO);
    assert!(
        built
            .lines
            .contains(&"movie startup: a.intro/startup is off by its when".to_owned())
    );

    d.file("addon-data/a.intro/options.json", br#"{"mine":true}"#);
    let built = d.build();
    assert_eq!(pak(&built)[startup()], MP4);
}

#[test]
fn bad_movie_records_are_left_out_with_a_warning_naming_them() {
    let d = Data::new("bad");
    d.addon(
        "a.bad",
        json!([]),
        json!([
            { "registry": "movie", "key": "credits", "data": { "file": "movies/intro.mp4" } },
            { "registry": "movie", "key": "new_career", "data": { "file": "movies/fake.mp4" } },
            { "registry": "movie", "key": "create_a_team", "data": { "file": "../other/intro.mp4" } },
            { "registry": "movie", "key": "startup", "data": { "file": "movies/intro.webm" } }
        ]),
    );
    d.file("addons/a.bad/movies/fake.mp4", b"not a video");
    d.enable(&["a.bad"]);
    let built = d.build();
    let has = |text: &str| {
        assert!(
            built.warnings.iter().any(|w| w.contains(text)),
            "no warning with {text:?} in {:#?}",
            built.warnings
        )
    };
    has(
        "a.bad: registry/movies.json: movie credits is left out: the movies are startup, new_career, create_a_team",
    );
    has("movie new_career is left out: movies/fake.mp4 is not an MP4 file");
    has("movie create_a_team is left out: file is \"../other/intro.mp4\", which this registry doesn't allow");
    has("movie startup is left out: file is \"movies/intro.webm\", which doesn't match");
    assert_eq!(movies_in(&pak(&built)), [startup()]);
}

#[test]
fn the_cores_option_changes_what_play_applies() {
    let d = Data::new("inputs");
    d.addon("a.ui", json!([]), json!([]));
    d.enable(&["a.ui"]);
    let store = Store::new(&d.0);
    let game = Path::new("/games/F1 Manager 2024");
    let before = addons::inputs(&store, game, &d.0.join("paks"), "1.0.0");
    addons::set_core_option(&store, STARTUP_INTRO, false.into()).unwrap();
    assert_ne!(before, addons::inputs(&store, game, &d.0.join("paks"), "1.0.0"));
}

#[test]
fn a_when_holds_by_is_or_not_and_the_catalogue_names_each_movie_once() {
    let values = serde_json::from_value(json!({ "on": true, "pick": "b" })).unwrap();
    assert!(when_holds(&json!({}), &values));
    assert!(when_holds(
        &json!({ "when": { "option": "on", "is": true } }),
        &values
    ));
    assert!(!when_holds(
        &json!({ "when": { "option": "on", "is": false } }),
        &values
    ));
    assert!(when_holds(
        &json!({ "when": { "option": "pick", "not": "a" } }),
        &values
    ));
    assert!(!when_holds(
        &json!({ "when": { "option": "gone", "is": true } }),
        &values
    ));
    for (i, m) in MOVIES.iter().enumerate() {
        assert!(MOVIES[..i].iter().all(|o| o.key != m.key && o.path != m.path));
        assert!(
            m.path.starts_with("F1Manager24/Content/Movies/") && m.path.ends_with(".mp4"),
            "{m:?}"
        );
    }
    assert!(intro_on(&Default::default()));
    let off = serde_json::from_value(json!({ STARTUP_INTRO: false })).unwrap();
    assert!(!intro_on(&off));
}
