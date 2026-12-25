use std::sync::Mutex;

use swofty_formats::gvdb::Record;

use super::tracks::record_track_game;
use super::*;

const EVENT: &str = "schedule.all_track_events.fixed_event";

/// A build hook that makes a row of the tracks `profile_tracks` gives it.
struct Calendar {
    manifest: AddonManifest,
    asks: bool,
    /// Adds an event at a stock track, named by how many it was told of, so each answer makes another list.
    restless: bool,
    told: Arc<Mutex<Vec<Vec<String>>>>,
}

impl Addon for Calendar {
    fn manifest(&self) -> &AddonManifest {
        &self.manifest
    }

    fn build(&self, cx: &BuildCx) -> swofty_addon::Result<AssetBatch> {
        let tracks = match self.asks {
            true => {
                let game = cx.cx.game.expect("a game");
                game.profile_tracks(&cx.cx.profile.name)?.expect("tracks").tracks
            }
            false => Vec::new(),
        };
        let added: Vec<String> = tracks
            .iter()
            .filter(|t| t.modded)
            .map(|t| t.code.clone())
            .collect();
        self.told.lock().unwrap().push(added.clone());
        let mut ops: Vec<serde_json::Value> = added
            .iter()
            .map(|code| {
                serde_json::json!({ "op": "db.add-row", "table": "entrants.teams",
                    "from": "entrants.teams.team[_metadata_=mclaren_26]",
                    "set": { "_metadata_": format!("round_{code}") } })
            })
            .collect();
        if self.restless {
            let events: usize = tracks.iter().map(|t| t.events.len()).sum();
            ops.push(
                serde_json::json!({ "op": "db.add-row", "table": "schedule.all_track_events",
                "from": format!("{EVENT}[_metadata_=rw_melbourne]"),
                "set": { "_metadata_": format!("rw_extra_{events}") } }),
            );
        }
        let reply: swofty_addon::helper::Built = serde_json::from_value(serde_json::json!({
            "ops": ops,
            "fields": { "entrants.teams.team": ["_metadata_", "stat_id"],
                        EVENT: ["_metadata_", "activity", "stat_id"] },
        }))
        .expect("valid reply");
        let origin = Origin {
            addon: cx.cx.addon.into(),
            item: None,
        };
        Ok(AssetBatch {
            ops: reply
                .ops
                .into_iter()
                .map(|op| Op {
                    op,
                    origin: origin.clone(),
                })
                .collect(),
            fields: reply.fields,
            ..AssetBatch::default()
        })
    }
}

struct Fixture {
    root: PathBuf,
    store: Store,
    game: Game,
    told: Arc<Mutex<Vec<Vec<String>>>>,
}

impl Fixture {
    fn new(name: &str, asks: bool, restless: bool) -> Self {
        let root = std::env::temp_dir().join(format!("swofty-told-tracks-{name}-{}", std::process::id()));
        std::fs::remove_dir_all(&root).ok();
        let game = record_track_game(&root);
        let path = game.dir.join(GVDB);
        let mut records = Gvdb::parse(&std::fs::read(&path).unwrap())
            .unwrap()
            .records
            .to_vec();
        records.extend([
            Record::new("entrants.teams._team_instancecount_", 0, "1"),
            Record::new("entrants.teams.team_0._metadata_", 4, "mclaren_26"),
            Record::new("entrants.teams.team_0.stat_id", 0, "100"),
            Record::new(
                "schedule.activities._activity_race_weekend_instancecount_",
                0,
                "1",
            ),
            Record::new(
                "schedule.activities.activity_race_weekend_0._metadata_",
                4,
                "melbourne",
            ),
            Record::new(
                "schedule.activities.activity_race_weekend_0.track",
                4,
                "melbourne",
            ),
            Record::new("schedule.all_track_events._fixed_event_instancecount_", 0, "1"),
            Record::new(&format!("{EVENT}_0._metadata_"), 4, "rw_melbourne"),
            Record::new(&format!("{EVENT}_0.activity"), 4, "melbourne"),
            Record::new(&format!("{EVENT}_0.stat_id"), 0, "300"),
        ]);
        std::fs::write(&path, Gvdb::new(records).to_bytes()).unwrap();
        let game = Game {
            identity: Identity::detect(&game.dir, Some(1)).unwrap(),
            ..game
        };
        let told = Arc::default();
        let manifest = AddonManifest::parse(
            r#"{ "schema_version": 1, "id": "t.calendar", "name": "Calendar", "version": "1.0.0", "author": "t",
                 "compat": { "game": "f1_25" } }"#,
        )
        .unwrap();
        let store = Store::new(root.join("data")).with_builtins(vec![Builtin {
            addon: Arc::new(Calendar {
                manifest,
                asks,
                restless,
                told: Arc::clone(&told),
            }),
            locked: false,
            default_on: true,
        }]);
        Self {
            root,
            store,
            game,
            told,
        }
    }

    fn add_track(&self) {
        let src = self.root.join("src/mod.okayama");
        std::fs::create_dir_all(src.join("track")).unwrap();
        let files = [
            (
                "swofty.json",
                r#"{ "schema_version": 1, "id": "mod.okayama", "name": "Okayama", "version": "1.0.0",
                     "author": "t", "compat": { "game": "f1_25" }, "operations": { "assets": ["ops.json"] } }"#,
            ),
            (
                "ops.json",
                r#"{ "schema_version": 1, "ops": [{"op":"track.add","source":"track"}] }"#,
            ),
            (
                "track/manifest.json",
                r#"{ "track_code": "okayama", "track_name": "Okayama", "erp": "okayama.erp",
                     "activation": { "copy_from_track": "melbourne", "copy_slot": "melbourne" } }"#,
            ),
        ];
        for (rel, text) in files {
            std::fs::write(src.join(rel), text).unwrap();
        }
        let world = "eaid://environment_package/tracks/okayama/wep/okayama_common.wep";
        std::fs::write(src.join("track/okayama.erp"), archive_of("WEP", &[world], 0)).unwrap();
        self.store.install_addon(&src).unwrap();
        self.turn_track(true);
    }

    fn turn_track(&self, on: bool) {
        self.store
            .update_profile("default", |p| p.set_enabled("mod.okayama", on))
            .unwrap();
    }

    fn build(&self) -> Built {
        build(&self.store, "default", &self.game).unwrap()
    }

    /// The added tracks each call of the hook was told since the last look.
    fn told(&self) -> Vec<Vec<String>> {
        std::mem::take(&mut *self.told.lock().unwrap())
    }
}

impl Drop for Fixture {
    fn drop(&mut self) {
        std::fs::remove_dir_all(&self.root).ok();
    }
}

fn labels(built: &Built, table: &str) -> Vec<String> {
    let db = Gvdb::parse(&std::fs::read(&built.plan.data[GVDB]).unwrap()).unwrap();
    (0..8)
        .filter_map(|i| db.get_text(&format!("{table}_{i}._metadata_")))
        .collect()
}

#[test]
fn a_new_profile_s_first_build_tells_its_hooks_of_its_tracks_and_equals_the_second() {
    if loader_dir().is_some() {
        return;
    }
    let f = Fixture::new("first", true, false);
    f.add_track();
    let first = f.build();
    let okayama = vec!["okayama".to_owned()];
    assert_eq!(f.told(), [Vec::new(), okayama.clone()]);
    let rounds = ["mclaren_26", "round_okayama"];
    assert_eq!(
        labels(&first, "entrants.teams.team"),
        rounds,
        "nothing is applied twice"
    );
    assert_eq!(labels(&first, "tracks.Track"), ["melbourne", "sochi", "okayama"]);
    let database = std::fs::read(&first.plan.data[GVDB]).unwrap();

    let second = f.build();
    assert_eq!(
        f.told(),
        [okayama],
        "a build whose tracks are the last one's asks once"
    );
    assert_eq!(second.buildhash, first.buildhash);
    assert!(second.lines.iter().any(|l| l.contains("reusing it")));

    std::fs::remove_file(second.overlay.join(SAVED_FILE)).unwrap();
    let rebuilt = f.build();
    assert_eq!(std::fs::read(&rebuilt.plan.data[GVDB]).unwrap(), database);
}

#[test]
fn a_removed_track_is_not_told_to_the_hooks_of_the_build_without_it() {
    if loader_dir().is_some() {
        return;
    }
    let f = Fixture::new("removed", true, false);
    f.add_track();
    f.build();
    f.told();
    f.turn_track(false);
    let without = f.build();
    assert_eq!(f.told(), [vec!["okayama".to_owned()], Vec::new()]);
    let again = f.build();
    assert_eq!(f.told(), [Vec::<String>::new()]);
    assert_eq!(again.buildhash, without.buildhash);
    let rows = without
        .plan
        .data
        .get(GVDB)
        .map(|_| labels(&without, "entrants.teams.team"));
    assert!(rows.is_none_or(|r| r == ["mclaren_26"]));
}

#[test]
fn a_build_without_added_tracks_or_whose_hooks_never_ask_runs_them_once() {
    if loader_dir().is_some() {
        return;
    }
    let f = Fixture::new("none", true, false);
    f.build();
    assert_eq!(f.told().len(), 1);
    let f = Fixture::new("unasked", false, false);
    f.add_track();
    f.build();
    assert_eq!(f.told().len(), 1);
}

#[test]
fn a_hook_whose_answer_changes_the_tracks_every_time_runs_twice_and_the_build_says_so() {
    if loader_dir().is_some() {
        return;
    }
    let f = Fixture::new("restless", true, true);
    let built = f.build();
    assert_eq!(f.told().len(), 2);
    assert_eq!(labels(&built, EVENT), ["rw_melbourne", "rw_extra_2"]);
    let said = built
        .lines
        .iter()
        .filter(|l| l.starts_with("hooks: the build's tracks changed again"));
    assert_eq!(said.count(), 1, "{:?}", built.lines);
}
