use std::collections::{BTreeMap, BTreeSet};
use std::path::PathBuf;

use super::*;
use crate::games::f1_manager_24::build::addons::{Folder, Source};

fn want(addon: &str, declared: Option<u32>) -> Wanted {
    Wanted {
        key: format!("{addon}/t"),
        addon: addon.to_owned(),
        declared,
    }
}

fn given(wanted: &[Wanted], held: &[u32], seeding: bool) -> BTreeMap<String, u32> {
    let mut kept = BTreeMap::new();
    assign(&mut kept, wanted, &held.iter().copied().collect(), seeding);
    kept
}

struct Root(PathBuf);

impl Root {
    fn new(tag: &str) -> Self {
        let dir = crate::games::f1_manager_24::saves::tests::temp(&format!("track-ids-{tag}"));
        std::fs::create_dir_all(&dir).unwrap();
        Self(dir)
    }

    fn addon(&self, id: &str, declared: Option<u32>) -> OnAddon {
        let dir = self.0.join(GAME_DIR).join("addons").join(id);
        std::fs::create_dir_all(dir.join("registry")).unwrap();
        let mut data = json!({ "slot": "new", "base": "bahrain", "name": id });
        if let Some(d) = declared {
            data["id"] = json!(d);
        }
        let file = json!({ "records": [{ "registry": "track", "key": "t", "data": data }] });
        std::fs::write(dir.join("registry/track.json"), file.to_string()).unwrap();
        OnAddon {
            id: id.to_owned(),
            name: id.to_owned(),
            version: "1.0.0".into(),
            author: String::new(),
            kinds: Vec::new(),
            entry: None,
            option_list: Vec::new(),
            saved: Default::default(),
            dir,
            native: Vec::new(),
            paks: Vec::new(),
            career_look: None,
            custom_team: false,
            requires: Vec::new(),
        }
    }

    fn give(&self, on: &[OnAddon]) -> Given {
        give(&self.0, on, on, &Picks::default(), &Schemas::built_in(), None)
    }
}

impl Drop for Root {
    fn drop(&mut self) {
        std::fs::remove_dir_all(&self.0).ok();
    }
}

#[test]
fn declared_ids_are_kept_and_a_clash_gives_another() {
    let got = given(
        &[
            want("a.one", Some(60)),
            want("b.two", Some(60)),
            want("c.three", None),
        ],
        &[],
        false,
    );
    assert_eq!(got["a.one/t"], 60);
    assert_eq!(got["b.two/t"], 45);
    assert_eq!(got["c.three/t"], 46);
}

#[test]
fn a_published_addons_id_is_its_own() {
    let got = given(
        &[want("a.one", Some(36)), want("pajko.f1m-jerez", None)],
        &[36],
        false,
    );
    assert_eq!(got["a.one/t"], 45);
    assert_eq!(got["pajko.f1m-jerez/t"], 36);
    let had = given(&[want("a.one", Some(36))], &[], true);
    assert_eq!(had["a.one/t"], 36, "as it was before the store");
}

#[test]
fn a_declared_id_a_save_holds_is_still_the_tracks() {
    let got = given(&[want("a.one", Some(60)), want("b.two", None)], &[45, 60], false);
    assert_eq!(got["a.one/t"], 60, "installing it again repairs the career");
    assert_eq!(got["b.two/t"], 46, "the launcher never picks an id a save holds");
}

#[test]
fn no_id_left_leaves_the_track_out() {
    let held: BTreeSet<u32> = (27..=LAST_ID).collect();
    let mut kept = BTreeMap::new();
    let full = assign(&mut kept, &[want("a.one", None)], &held, false);
    assert!(kept.is_empty());
    assert!(full.contains("a.one/t"));
}

#[test]
fn ids_stay_over_builds_and_after_uninstall() {
    let root = Root::new("stable");
    let (a, b) = (root.addon("a.one", Some(60)), root.addon("b.two", Some(60)));
    let first = root.give(&[a.clone(), b.clone()]);
    assert_eq!(first.ids["b.two/t"], 60, "the later addon had it before");
    assert_eq!(first.ids["a.one/t"], 45);
    assert_eq!(root.give(&[b.clone(), a.clone()]).ids, first.ids);
    assert_eq!(root.give(std::slice::from_ref(&a)).ids["a.one/t"], 45);
    let c = root.addon("c.three", Some(60));
    assert_eq!(
        root.give(&[c]).ids["c.three/t"],
        46,
        "b.two is uninstalled, not forgotten"
    );
}

#[test]
fn a_store_that_cant_be_read_is_made_again() {
    let root = Root::new("damaged");
    let a = root.addon("a.one", Some(60));
    std::fs::write(root.0.join(GAME_DIR).join(FILE), "not json").unwrap();
    let got = root.give(std::slice::from_ref(&a));
    assert_eq!(got.ids["a.one/t"], 60);
    assert!(!got.warnings.is_empty());
    assert_eq!(Known::read(&root.0).store["a.one/t"], 60);
}

#[test]
fn lent_ids_are_used_until_taken_back_and_never_kept() {
    let root = Root::new("lend");
    let on = [root.addon("a.one", None), root.addon("b.two", None)];
    let own = root.give(&on).ids;
    let lent = BTreeMap::from([("a.one/t".to_owned(), 45), ("b.two/t".to_owned(), 46)]);
    let swapped: BTreeMap<String, u32> = lent.iter().map(|(k, &v)| (k.clone(), u32::from(v))).collect();
    assert_ne!(own, swapped);
    lend(&root.0, &lent).unwrap();
    assert_eq!(root.give(&on).ids, swapped);
    assert_eq!(Known::read(&root.0).id_of("a.one/t", "a.one", None), Some(45));
    assert_eq!(Known::read(&root.0).store, own);
    take_back(&root.0).unwrap();
    take_back(&root.0).unwrap();
    assert_eq!(root.give(&on).ids, own);
}

#[test]
fn switched_off_a_track_has_only_the_id_it_declares() {
    let wanted = [
        want("a.one", Some(31)),
        want("b.two", Some(31)),
        want("c.three", None),
        want("d.four", Some(60)),
        want("e.five", Some(5)),
    ];
    let got = declared_only(&wanted);
    let ids = BTreeMap::from([("a.one/t".to_owned(), 31), ("d.four/t".to_owned(), 60)]);
    assert_eq!(got.ids, ids);
    let left = ["b.two/t", "c.three/t", "e.five/t"].map(str::to_owned);
    assert_eq!(got.full, BTreeSet::from(left));
}

#[test]
fn settling_gives_ids_before_any_build() {
    let root = Root::new("settle");
    for id in ["a.one", "b.two"] {
        let addon = root.addon(id, Some(31));
        let manifest =
            json!({ "id": id, "name": id, "version": "1.0.0", "compat": { "game": "f1_manager_24" } });
        std::fs::write(addon.dir.join("swofty.json"), manifest.to_string()).unwrap();
    }
    Folder::new(&root.0).track_ids(&Schemas::built_in());
    let known = Known::read(&root.0).store;
    let ids: BTreeSet<u32> = known.values().copied().collect();
    assert_eq!((known.len(), ids.len()), (2, 2), "{known:?}");
}
