use std::cell::{Cell, RefCell};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicUsize, Ordering};

use swofty_formats::car_model::{CarFile, ModelPart, Part, Slot};
use swofty_formats::erp::{Erp, Fragment, HEADER_LEN, MAGIC, Resource, ZSTD, compress, kind};

use super::*;
use crate::asset::{AssetOp, Op, Origin};
use crate::erp::ErpBuild;
use crate::ops::CarOp;

const MCLAREN: &str = "2025_asset_groups/f1_2025_vehicle_package/teams/mclaren/wep/mclaren.erp";
const FERRARI: &str = "2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/wep/ferrari.erp";

fn kind_of(name: &str) -> [u8; 16] {
    kind(name).unwrap()
}

fn archive(resources: &[(&str, &str, &[u8])]) -> Vec<u8> {
    let mut header = [0u8; HEADER_LEN];
    header[..4].copy_from_slice(MAGIC);
    header[4..8].copy_from_slice(&4u32.to_le_bytes());
    let resources = resources
        .iter()
        .map(|(name, kind, body)| {
            let mut res = Resource {
                name: (*name).into(),
                kind: kind_of(kind),
                unk: vec![0; 6],
                fragments: vec![Fragment::new(
                    *b"temp",
                    body.len() as u64,
                    0,
                    ZSTD,
                    compress(body).unwrap(),
                )],
                hash: [0; 16],
            };
            res.hash = res.content_hash().unwrap();
            res
        })
        .collect();
    Erp {
        header,
        version: 4,
        resources,
    }
    .to_bytes()
    .unwrap()
}

/// A car with a mesh `body` (GfxMeshRes) and a handling file (VTF) that a car op may not write.
fn car(body: &[u8]) -> Vec<u8> {
    archive(&[("body", "GfxMeshRes", body), ("handling", "VTF", b"handling")])
}

struct Fake {
    calls: Cell<usize>,
    log: RefCell<Vec<String>>,
    refused: Vec<Slot>,
    notes: Vec<String>,
}

impl Fake {
    fn new(refused: Vec<Slot>) -> Self {
        Self {
            calls: Cell::new(0),
            log: RefCell::new(Vec::new()),
            refused,
            notes: Vec::new(),
        }
    }

    fn noting(notes: &[&str]) -> Self {
        let mut fake = Self::new(Vec::new());
        fake.notes = notes.iter().map(|n| (*n).to_owned()).collect();
        fake
    }
}

fn mesh_names(car: &dyn CarFile) -> Vec<String> {
    car.names()
        .into_iter()
        .filter(|n| car.kind(n).as_deref() == Some("GfxMeshRes"))
        .collect()
}

impl CarSwap for Fake {
    fn swap(
        &self,
        target: &mut dyn CarFile,
        source: &dyn CarFile,
        part: &Part,
    ) -> swofty_formats::Result<Vec<String>> {
        self.calls.set(self.calls.get() + 1);
        if self.refused.contains(&part.slot) {
            return Err(swofty_formats::Error::Format(
                "the slot is joined to the body".into(),
            ));
        }
        self.log.borrow_mut().push(format!("swap {:?}", part.slot));
        let from = mesh_names(source).remove(0);
        let data = source.fragment(&from, 0)?;
        for name in mesh_names(&*target) {
            target.set_fragment(&name, 0, data.clone())?;
        }
        Ok(self.notes.clone())
    }

    fn remove(&self, target: &mut dyn CarFile, slot: Slot) -> swofty_formats::Result<Vec<String>> {
        self.calls.set(self.calls.get() + 1);
        self.log.borrow_mut().push(format!("remove {slot:?}"));
        for name in mesh_names(&*target) {
            target.set_fragment(&name, 0, b"removed".to_vec())?;
        }
        Ok(Vec::new())
    }
}

struct Dir(PathBuf);

impl Dir {
    fn new(tag: &str) -> Self {
        static NEXT: AtomicUsize = AtomicUsize::new(0);
        let n = NEXT.fetch_add(1, Ordering::Relaxed);
        let p = std::env::temp_dir().join(format!("car-ops-{tag}-{}-{n}", std::process::id()));
        std::fs::remove_dir_all(&p).ok();
        std::fs::create_dir_all(&p).unwrap();
        Self(p)
    }

    fn put(&self, rel: &str, data: &[u8]) -> PathBuf {
        let path = self.0.join(rel);
        std::fs::create_dir_all(path.parent().unwrap()).unwrap();
        std::fs::write(&path, data).unwrap();
        path
    }
}

impl Drop for Dir {
    fn drop(&mut self) {
        std::fs::remove_dir_all(&self.0).ok();
    }
}

fn origin(addon: &str) -> Origin {
    Origin {
        addon: addon.into(),
        item: None,
    }
}

fn op(addon: &str, json: &str) -> Op {
    Op {
        op: serde_json::from_str::<crate::asset::AssetOp>(json).unwrap(),
        origin: origin(addon),
    }
}

fn part_from(car: &str, slot: &str, archive: &str) -> String {
    format!(r#"{{"op":"car.part","car":"{car}","slot":"{slot}","from":{{"archive":"{archive}"}}}}"#)
}

fn mesh_of(erps: &mut ErpBuild, rel: &str) -> Vec<u8> {
    let view = erps.edit_car(rel, "view", &mut |_| Ok(())).unwrap();
    view.fragment("body", 0).unwrap()
}

/// Runs [`apply`] over `ops` with the game's archives in `game`, the cache in `cache`, and `swap`.
fn run(
    game: &Dir,
    cache: &Path,
    ops: &[Op],
    swap: &dyn CarSwap,
    winner: &dyn Fn(&Op) -> bool,
    warnings: &mut Vec<String>,
) -> Vec<u8> {
    let root = game.0.clone();
    let original = move |rel: &str| root.join(rel);
    let mut erps = ErpBuild::new(&original);
    let name = |o: &Origin| o.addon.clone();
    let archives = |rel: &str| game.0.join(rel);
    let source = |_: &Op, s: &crate::asset::Source| Ok(game.0.join(&s.path));
    let specials = |_: &str| Vec::new();
    let job = Job {
        name: &name,
        archives: &archives,
        source: &source,
        specials: &specials,
        cache,
        swap,
    };
    apply(&mut erps, ops, winner, &job, warnings).unwrap();
    mesh_of(&mut erps, MCLAREN)
}

fn all(_: &Op) -> bool {
    true
}

#[test]
fn a_car_is_refused_unless_it_is_a_wep_archive() {
    let game = Dir::new("not-car");
    let original = |rel: &str| game.0.join(rel);
    let mut erps = ErpBuild::new(&original);
    assert!(
        erps.edit_car(
            "2025_asset_groups/f1_2025_vehicle_package/teams/common.erp",
            "a",
            &mut |_| Ok(())
        )
        .is_err()
    );
}

#[test]
fn a_write_to_a_handling_file_or_a_kind_outside_the_list_is_refused() {
    let game = Dir::new("guard");
    let path = game.put(MCLAREN, &car(b"mesh"));
    let mut view = CarResources::open(&path).unwrap();
    assert!(view.set_fragment("handling", 0, b"x".to_vec()).is_err());
    assert_eq!(view.fragment("handling", 0).unwrap(), b"handling".to_vec());
    assert!(view.set_fragment("body", 0, b"new".to_vec()).is_ok());
    assert_eq!(view.fragment("body", 0).unwrap(), b"new".to_vec());
}

#[test]
fn a_part_from_another_car_goes_in_and_the_winners_alone_apply() {
    let game = Dir::new("winners");
    game.put(MCLAREN, &car(b"mclaren"));
    game.put(FERRARI, &car(b"ferrari"));
    let ops = vec![
        op("a", &part_from(MCLAREN, "rear-wing", FERRARI)),
        op("b", &part_from(MCLAREN, "rear-wing", FERRARI)),
    ];
    let fake = Fake::new(Vec::new());
    let mut warnings = Vec::new();
    let cache = game.0.join("cache");
    let winner = |o: &Op| o.origin.addon == "b";
    let body = run(&game, &cache, &ops, &fake, &winner, &mut warnings);
    assert_eq!(body, b"ferrari".to_vec());
    assert_eq!(fake.calls.get(), 1);
    assert!(warnings.is_empty(), "{warnings:?}");
}

#[test]
fn removes_come_before_parts_and_parts_before_textures() {
    let game = Dir::new("order");
    game.put(MCLAREN, &car(b"mclaren"));
    game.put(FERRARI, &car(b"ferrari"));
    let ops = vec![
        op("a", &part_from(MCLAREN, "rear-wing", FERRARI)),
        op(
            "a",
            &format!(r#"{{"op":"car.remove","car":"{MCLAREN}","slot":"halo"}}"#),
        ),
    ];
    let fake = Fake::new(Vec::new());
    let mut warnings = Vec::new();
    let cache = game.0.join("cache");
    run(&game, &cache, &ops, &fake, &all, &mut warnings);
    assert_eq!(*fake.log.borrow(), ["remove Halo", "swap RearWing"]);
}

#[test]
fn a_refused_slot_is_a_warning_that_names_the_add_on_car_and_slot() {
    let game = Dir::new("refused");
    game.put(MCLAREN, &car(b"mclaren"));
    game.put(FERRARI, &car(b"ferrari"));
    let ops = vec![
        op("addon.x", &part_from(MCLAREN, "halo", FERRARI)),
        op("addon.x", &part_from(MCLAREN, "rear-wing", FERRARI)),
    ];
    let fake = Fake::new(vec![Slot::Halo]);
    let mut warnings = Vec::new();
    let cache = game.0.join("cache");
    let body = run(&game, &cache, &ops, &fake, &all, &mut warnings);
    assert_eq!(body, b"ferrari".to_vec());
    assert!(
        warnings
            .iter()
            .any(|w| w.contains("addon.x") && w.contains(MCLAREN) && w.contains("slot halo")),
        "{warnings:?}"
    );
}

#[test]
fn a_missing_from_archive_is_a_warning_and_the_build_goes_on() {
    let game = Dir::new("missing");
    game.put(MCLAREN, &car(b"mclaren"));
    let ops = vec![op(
        "addon.x",
        &part_from(
            MCLAREN,
            "rear-wing",
            "2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/wep/gone.erp",
        ),
    )];
    let fake = Fake::new(Vec::new());
    let mut warnings = Vec::new();
    let cache = game.0.join("cache");
    let body = run(&game, &cache, &ops, &fake, &all, &mut warnings);
    assert_eq!(body, b"mclaren".to_vec());
    assert!(warnings.iter().any(|w| w.contains("gone.erp")), "{warnings:?}");
}

#[test]
fn an_own_finish_is_refused_with_a_warning_and_the_slot_stays_stock() {
    let game = Dir::new("own");
    game.put(MCLAREN, &car(b"mclaren"));
    game.put(FERRARI, &car(b"ferrari"));
    let ops = vec![op(
        "addon.x",
        &format!(
            r#"{{"op":"car.part","car":"{MCLAREN}","slot":"rear-wing","from":{{"archive":"{FERRARI}"}},"finish":"own"}}"#
        ),
    )];
    let fake = Fake::new(Vec::new());
    let mut warnings = Vec::new();
    let cache = game.0.join("cache");
    let body = run(&game, &cache, &ops, &fake, &all, &mut warnings);
    assert_eq!(body, b"mclaren".to_vec());
    assert!(
        warnings
            .iter()
            .any(|w| w.contains("its own materials aren't supported yet")),
        "{warnings:?}"
    );
    assert_eq!(fake.calls.get(), 0);
}

#[test]
fn a_part_taken_from_a_car_that_takes_from_it_gives_the_same_result_in_either_order() {
    let game = Dir::new("cross");
    game.put(MCLAREN, &car(b"mclaren"));
    game.put(FERRARI, &car(b"ferrari"));
    let first = vec![
        op("a", &part_from(MCLAREN, "rear-wing", FERRARI)),
        op("a", &part_from(FERRARI, "rear-wing", MCLAREN)),
    ];
    let second: Vec<Op> = first.iter().rev().cloned().collect();
    let mut out = Vec::new();
    for ops in [first, second] {
        let fake = Fake::new(Vec::new());
        let mut warnings = Vec::new();
        let cache = game.0.join(format!("cache-{}", out.len()));
        let root = game.0.clone();
        let original = move |rel: &str| root.join(rel);
        let mut erps = ErpBuild::new(&original);
        let name = |o: &Origin| o.addon.clone();
        let archives = |rel: &str| game.0.join(rel);
        let source = |_: &Op, s: &crate::asset::Source| Ok(game.0.join(&s.path));
        let specials = |_: &str| Vec::new();
        let job = Job {
            name: &name,
            archives: &archives,
            source: &source,
            specials: &specials,
            cache: &cache,
            swap: &fake,
        };
        apply(&mut erps, &ops, &all, &job, &mut warnings).unwrap();
        let m = mesh_of(&mut erps, MCLAREN);
        let f = erps
            .edit_car(FERRARI, "view", &mut |_| Ok(()))
            .unwrap()
            .fragment("body", 0)
            .unwrap();
        out.push((m, f));
    }
    assert_eq!(out[0], out[1]);
    assert_eq!(out[0].0, b"ferrari".to_vec());
    assert_eq!(out[0].1, b"mclaren".to_vec());
}

#[test]
fn an_unchanged_car_is_not_composed_again_and_only_the_changed_car_is() {
    let game = Dir::new("cache");
    game.put(MCLAREN, &car(b"mclaren"));
    game.put(FERRARI, &car(b"ferrari"));
    let src = game.put("addon/src.erp", &car(b"source one"));
    let _ = src;
    let ops = vec![
        op("a", &part_from(MCLAREN, "rear-wing", FERRARI)),
        op(
            "b",
            &format!(
                r#"{{"op":"car.part","car":"{FERRARI}","slot":"nose","from":{{"source":"addon/src.erp"}}}}"#
            ),
        ),
    ];
    let cache = game.0.join("cache");
    let fake = Fake::new(Vec::new());
    let mut warnings = Vec::new();
    run(&game, &cache, &ops, &fake, &all, &mut warnings);
    assert_eq!(fake.calls.get(), 2);

    let fake = Fake::new(Vec::new());
    run(&game, &cache, &ops, &fake, &all, &mut warnings);
    assert_eq!(fake.calls.get(), 0, "an unchanged build composes nothing");

    game.put("addon/src.erp", &car(b"source two"));
    let fake = Fake::new(Vec::new());
    run(&game, &cache, &ops, &fake, &all, &mut warnings);
    assert_eq!(
        fake.calls.get(),
        1,
        "only the car whose source changed is composed again"
    );
    assert!(warnings.is_empty(), "{warnings:?}");
}

#[test]
fn a_texture_that_is_a_handling_file_is_refused() {
    let game = Dir::new("texture");
    game.put(MCLAREN, &car(b"mclaren"));
    game.put("addon/tex.erp", &archive(&[("handling", "VTF", b"evil")]));
    let ops = vec![op(
        "addon.x",
        &format!(
            r#"{{"op":"car.texture","car":"{MCLAREN}","area":"livery","resource":"handling","source":"addon/tex.erp"}}"#
        ),
    )];
    let fake = Fake::new(Vec::new());
    let mut warnings = Vec::new();
    let cache = game.0.join("cache");
    run(&game, &cache, &ops, &fake, &all, &mut warnings);
    assert!(!warnings.is_empty(), "the texture is refused with a warning");
    let view = CarResources::open(&game.0.join(MCLAREN)).unwrap();
    assert_eq!(view.fragment("handling", 0).unwrap(), b"handling".to_vec());
}

#[test]
fn a_car_with_no_car_ops_is_left_untouched() {
    let game = Dir::new("none");
    game.put(MCLAREN, &car(b"mclaren"));
    let cache = game.0.join("cache");
    let fake = Fake::new(Vec::new());
    let mut warnings = Vec::new();
    let root = game.0.clone();
    let original = move |rel: &str| root.join(rel);
    let mut erps = ErpBuild::new(&original);
    let name = |o: &Origin| o.addon.clone();
    let archives = |rel: &str| game.0.join(rel);
    let source = |_: &Op, s: &crate::asset::Source| Ok(game.0.join(&s.path));
    let specials = |_: &str| Vec::new();
    let job = Job {
        name: &name,
        archives: &archives,
        source: &source,
        specials: &specials,
        cache: &cache,
        swap: &fake,
    };
    apply(&mut erps, &[], &all, &job, &mut warnings).unwrap();
    assert_eq!(fake.calls.get(), 0);
    assert!(erps.changed().next().is_none());
}

#[test]
fn specials_are_the_archives_of_the_folder_named_after_the_car() {
    let folder = "2025_asset_groups/f1_2025_vehicle_package/teams/mclaren/wep";
    let candidates: Vec<String> = [
        format!("{folder}/mclaren.erp"),
        format!("{folder}/mclaren_special.erp"),
        format!("{folder}/mclaren_2026.erp"),
        format!("{folder}/mclarenx.erp"),
        format!("{folder}/ferrari_special.erp"),
        "2025_asset_groups/f1_2025_vehicle_package/teams/mclaren/mclaren_other.erp".to_owned(),
    ]
    .to_vec();
    assert_eq!(
        specials_of(&format!("{folder}/mclaren.erp"), &candidates),
        [
            format!("{folder}/mclaren_2026.erp"),
            format!("{folder}/mclaren_special.erp")
        ]
    );
}

#[test]
fn a_failed_part_warns_on_every_build_not_only_the_first() {
    let game = Dir::new("warn-again");
    game.put(MCLAREN, &car(b"mclaren"));
    game.put(FERRARI, &car(b"ferrari"));
    let ops = vec![op("addon.x", &part_from(MCLAREN, "halo", FERRARI))];
    let cache = game.0.join("cache");
    let fake = Fake::new(vec![Slot::Halo]);
    let mut first = Vec::new();
    run(&game, &cache, &ops, &fake, &all, &mut first);
    let mut second = Vec::new();
    run(&game, &cache, &ops, &fake, &all, &mut second);
    assert!(!first.is_empty());
    assert_eq!(second, first, "a refused slot is reported again, not cached away");
}

#[test]
fn a_cache_file_that_cannot_be_read_is_composed_again() {
    let game = Dir::new("corrupt-cache");
    game.put(MCLAREN, &car(b"mclaren"));
    game.put(FERRARI, &car(b"ferrari"));
    let ops = vec![op("addon.x", &part_from(MCLAREN, "rear-wing", FERRARI))];
    let cache = game.0.join("cache");
    let fake = Fake::new(Vec::new());
    let mut warnings = Vec::new();
    run(&game, &cache, &ops, &fake, &all, &mut warnings);
    let files: Vec<PathBuf> = std::fs::read_dir(&cache)
        .unwrap()
        .flatten()
        .map(|e| e.path())
        .collect();
    assert_eq!(files.len(), 1, "{files:?}");
    std::fs::write(&files[0], b"torn").unwrap();

    let fake = Fake::new(Vec::new());
    let body = run(&game, &cache, &ops, &fake, &all, &mut warnings);
    assert_eq!(body, b"ferrari".to_vec(), "the car is composed again");
    assert!(warnings.is_empty(), "{warnings:?}");
    assert_eq!(fake.calls.get(), 1);
}

const MIAMI: &str = "2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/wep/ferrari_miami_25.erp";
const MCLAREN_SPECIAL: &str =
    "2025_asset_groups/f1_2025_vehicle_package/teams/mclaren/wep/mclaren_special.erp";

#[test]
fn a_special_that_an_add_on_puts_whole_is_a_put_when_a_car_op_edits_its_car() {
    let root = Dir::new("special-put");
    let store = crate::store::Store::new(root.0.join("data"));
    let files = vec![op(
        "addon.s",
        &format!(r#"{{"op":"file.put","source":"special.erp","target":"{MIAMI}"}}"#),
    )];
    let cars = vec![op("addon.c", &part_from(FERRARI, "rear-wing", MCLAREN))];
    let game = root.0.join("game");
    let edits = car_edits(&game, &cars, &files);
    assert!(edits.iter().any(|e| e == MIAMI), "{edits:?}");
    let puts = super::super::puts::archive_puts(&store, &files, &[], &edits, &|_| 0).unwrap();
    assert!(puts.contains_key(MIAMI), "{:?}", puts.keys().collect::<Vec<_>>());
}

#[test]
fn a_put_special_a_car_op_edits_is_in_the_edit_set_the_handling_and_ers_steps_use() {
    let root = Dir::new("edit-set");
    let files = vec![op(
        "addon.s",
        &format!(r#"{{"op":"file.put","source":"special.erp","target":"{MIAMI}"}}"#),
    )];
    let cars = vec![op("addon.c", &part_from(FERRARI, "rear-wing", MCLAREN))];
    let edits = car_edits(&root.0.join("game"), &cars, &files);
    let edited = super::super::puts::edited_archives_with(&[], &edits);
    assert!(edited.contains(MIAMI), "{edited:?}");
    assert!(edited.contains(FERRARI), "the car itself is edited: {edited:?}");
}

#[test]
fn a_put_common_erp_is_a_put_when_a_common_fom_car_op_edits_its_copy() {
    let root = Dir::new("common-put");
    let store = crate::store::Store::new(root.0.join("data"));
    let files = vec![op(
        "addon.s",
        &format!(r#"{{"op":"file.put","source":"common.erp","target":"{COMMON}"}}"#),
    )];
    let cars = vec![op("addon.c", &part_from(COMMON_FOM, "rear-wing", MCLAREN))];
    let edits = car_edits(&root.0.join("game"), &cars, &files);
    assert!(edits.iter().any(|e| e == COMMON), "{edits:?}");
    let puts = super::super::puts::archive_puts(&store, &files, &[], &edits, &|_| 0).unwrap();
    assert!(puts.contains_key(COMMON), "{:?}", puts.keys().collect::<Vec<_>>());
}

#[test]
fn a_special_with_no_car_model_of_its_own_is_skipped_without_a_warning() {
    let game = Dir::new("specials");
    game.put(MCLAREN, &car(b"mclaren"));
    game.put(
        MCLAREN_SPECIAL,
        &archive(&[
            ("body", "GfxMeshRes", b"special"),
            ("tex", "GfxSurfaceRes", b"livery only"),
        ]),
    );
    game.put(FERRARI, &car(b"ferrari"));
    let ops = vec![op("a", &part_from(MCLAREN, "rear-wing", FERRARI))];
    let root = game.0.clone();
    let original = move |rel: &str| root.join(rel);
    let mut erps = ErpBuild::new(&original);
    let fake = Fake::new(Vec::new());
    let name = |o: &Origin| o.addon.clone();
    let archives = |rel: &str| game.0.join(rel);
    let source = |_: &Op, s: &crate::asset::Source| Ok(game.0.join(&s.path));
    let specials = |rel: &str| {
        if rel == MCLAREN {
            vec![MCLAREN_SPECIAL.to_owned()]
        } else {
            Vec::new()
        }
    };
    let cache = game.0.join("cache");
    let job = Job {
        name: &name,
        archives: &archives,
        source: &source,
        specials: &specials,
        cache: &cache,
        swap: &fake,
    };
    let mut warnings = Vec::new();
    apply(&mut erps, &ops, &all, &job, &mut warnings).unwrap();
    assert!(warnings.is_empty(), "{warnings:?}");
    assert_eq!(fake.calls.get(), 1, "only the car is swapped");
    let mut frag = |rel: &str, name: &str| {
        erps.edit_car(rel, "v", &mut |_| Ok(()))
            .unwrap()
            .fragment(name, 0)
            .unwrap()
    };
    assert_eq!(frag(MCLAREN_SPECIAL, "body"), b"special".to_vec());
}

#[test]
fn a_result_that_cannot_be_kept_is_used_with_one_warning() {
    let game = Dir::new("cache-blocked");
    game.put(MCLAREN, &car(b"mclaren"));
    game.put(FERRARI, &car(b"ferrari"));
    let ops = vec![op("addon.x", &part_from(MCLAREN, "rear-wing", FERRARI))];
    let cache = game.0.join("cache");
    game.put("cache", b"a file, not a folder");
    let fake = Fake::new(Vec::new());
    let mut warnings = Vec::new();
    let body = run(&game, &cache, &ops, &fake, &all, &mut warnings);
    assert_eq!(body, b"ferrari".to_vec(), "the swap is kept");
    assert_eq!(warnings.len(), 1, "{warnings:?}");
    assert!(
        warnings[0].contains("could not be kept for next time"),
        "{warnings:?}"
    );
    assert!(!warnings[0].contains("stays stock"), "{warnings:?}");
}

#[test]
fn a_car_op_spells_its_car_and_archive_as_the_game_folder_does() {
    let game = Dir::new("spelling");
    let real = "2025_asset_groups/F1_2025_Vehicle_Package/Teams/McLaren/WEP/McLaren.erp";
    game.put(real, &car(b"mclaren"));
    assert_eq!(game_spelling(&game.0, &MCLAREN.to_ascii_uppercase()), real);
    assert_eq!(game_spelling(&game.0, "x/y.erp"), "x/y.erp");
    let mut ops = vec![op(
        "a",
        &part_from(
            &MCLAREN.to_ascii_uppercase(),
            "halo",
            &FERRARI.to_ascii_uppercase(),
        ),
    )];
    spell_cars(&game.0, &mut ops);
    let AssetOp::Car(CarOp::Part { car, from, .. }) = &ops[0].op else {
        panic!("not a part: {:?}", ops[0].op);
    };
    assert_eq!(car, real);
    assert_eq!(
        from.archive.as_deref(),
        Some("2025_asset_groups/F1_2025_Vehicle_Package/Teams/FERRARI/WEP/FERRARI.ERP"),
        "the folders the game has take its spelling, the missing file stays as written"
    );
}

const COMMON: &str = "2025_asset_groups/f1_2025_vehicle_package/teams/common.erp";
const COMMON_FOM: &str = "2025_asset_groups/f1_2025_vehicle_package/teams/common_fom.erp";
const FOM_MODEL: &str = "eaid://f1_2025_vehicle_package/teams/fom_car/idf/fom_car.idf?render";

/// Runs `ops` over a game with `game`'s archives, then hands the built archives to `check`.
fn with_built(game: &Dir, ops: &[Op], check: impl FnOnce(&mut ErpBuild, &[String])) {
    let cache = game.0.join("cache");
    let fake = Fake::new(Vec::new());
    let root = game.0.clone();
    let original = move |rel: &str| root.join(rel);
    let mut erps = ErpBuild::new(&original);
    let name = |o: &Origin| o.addon.clone();
    let archives = |rel: &str| game.0.join(rel);
    let source = |_: &Op, s: &crate::asset::Source| Ok(game.0.join(&s.path));
    let specials = |_: &str| Vec::new();
    let job = Job {
        name: &name,
        archives: &archives,
        source: &source,
        specials: &specials,
        cache: &cache,
        swap: &fake,
    };
    let mut warnings = Vec::new();
    apply(&mut erps, ops, &all, &job, &mut warnings).unwrap();
    check(&mut erps, &warnings);
}

fn fom_game(common_holds_model: bool) -> Dir {
    let game = Dir::new(if common_holds_model {
        "fom-copy"
    } else {
        "fom-none"
    });
    game.put(MCLAREN, &car(b"mclaren"));
    game.put(FERRARI, &car(b"ferrari"));
    game.put(
        COMMON_FOM,
        &archive(&[
            ("body", "GfxMeshRes", b"fom"),
            (FOM_MODEL, "GfxMeshRes", b"fom"),
            ("tex", "GfxSurfaceRes", b"fom tex"),
            ("absent", "GfxSurfaceRes", b"only here"),
            ("handling", "VTF", b"handling"),
        ]),
    );
    let common = if common_holds_model {
        archive(&[
            (FOM_MODEL, "GfxMeshRes", b"copy"),
            ("tex", "GfxSurfaceRes", b"stock"),
        ])
    } else {
        archive(&[("other", "GfxMeshRes", b"other")])
    };
    game.put(COMMON, &common);
    game.put(
        "addon/tex.erp",
        &archive(&[
            ("tex", "GfxSurfaceRes", b"new texture"),
            ("absent", "GfxSurfaceRes", b"absent"),
        ]),
    );
    game
}

#[test]
fn a_car_op_on_common_fom_also_changes_the_copy_in_common_erp_where_the_model_is() {
    let game = fom_game(true);
    let ops = vec![
        op("a", &part_from(COMMON_FOM, "rear-wing", MCLAREN)),
        op(
            "a",
            &format!(
                r#"{{"op":"car.texture","car":"{COMMON_FOM}","area":"livery","resource":"tex","source":"addon/tex.erp"}}"#
            ),
        ),
        op(
            "a",
            &format!(
                r#"{{"op":"car.texture","car":"{COMMON_FOM}","area":"livery","resource":"absent","source":"addon/tex.erp"}}"#
            ),
        ),
    ];
    with_built(&game, &ops, |erps, warnings| {
        assert!(warnings.is_empty(), "{warnings:?}");
        let copy = erps.edit_car(COMMON, "view", &mut |_| Ok(())).unwrap();
        assert_eq!(copy.fragment(FOM_MODEL, 0).unwrap(), b"mclaren".to_vec());
        assert_eq!(copy.fragment("tex", 0).unwrap(), b"new texture".to_vec());
        assert!(
            copy.kind("absent").is_none(),
            "a texture the copy lacks is not added"
        );
        let own = erps.edit_car(COMMON_FOM, "view", &mut |_| Ok(())).unwrap();
        assert_eq!(own.fragment("body", 0).unwrap(), b"mclaren".to_vec());
        let changed: Vec<&str> = erps.changed().collect();
        assert!(changed.contains(&COMMON), "{changed:?}");
        assert!(changed.contains(&COMMON_FOM), "{changed:?}");
    });
}

#[test]
fn common_erp_is_not_written_when_it_holds_no_car_model() {
    let game = fom_game(false);
    let ops = vec![op("a", &part_from(COMMON_FOM, "rear-wing", MCLAREN))];
    with_built(&game, &ops, |erps, warnings| {
        assert!(warnings.is_empty(), "{warnings:?}");
        let changed: Vec<&str> = erps.changed().collect();
        assert_eq!(changed, [COMMON_FOM], "common.erp is left alone");
    });
}

#[test]
fn a_wep_car_with_no_model_warns_and_names_common_fom() {
    let game = fom_game(true);
    let ops = vec![op("a", &part_from(MCLAREN, "rear-wing", FERRARI))];
    with_built(&game, &ops, |erps, warnings| {
        assert_eq!(warnings.len(), 1, "{warnings:?}");
        assert!(
            warnings[0].contains("has no car model; the model is in")
                && warnings[0].contains("teams/common_fom.erp"),
            "{warnings:?}"
        );
        assert_eq!(
            mesh_of(erps, MCLAREN),
            b"mclaren".to_vec(),
            "the wep car stays stock"
        );
    });
}

#[test]
fn a_noted_swap_is_reused_and_warns_on_every_build() {
    let game = Dir::new("noted-reuse");
    game.put(MCLAREN, &car(b"mclaren"));
    game.put(FERRARI, &car(b"ferrari"));
    let ops = vec![op("addon.x", &part_from(MCLAREN, "rear-wing", FERRARI))];
    let cache = game.0.join("cache");
    let first_swap = Fake::noting(&["rear-wing is over its triangle budget"]);
    let mut first = Vec::new();
    let body = run(&game, &cache, &ops, &first_swap, &all, &mut first);
    assert_eq!(first_swap.calls.get(), 1);
    assert!(
        first.iter().any(|w| w.contains("over its triangle budget")),
        "{first:?}"
    );

    let second_swap = Fake::noting(&["rear-wing is over its triangle budget"]);
    let mut second = Vec::new();
    let reused = run(&game, &cache, &ops, &second_swap, &all, &mut second);
    assert_eq!(second_swap.calls.get(), 0, "the swap is not done again");
    assert_eq!(second, first, "the cached build warns the same way");
    assert_eq!(reused, body);
}

#[test]
fn a_failed_part_is_composed_again_on_the_second_build() {
    let game = Dir::new("failed-recompose");
    game.put(MCLAREN, &car(b"mclaren"));
    game.put(FERRARI, &car(b"ferrari"));
    let ops = vec![op("addon.x", &part_from(MCLAREN, "halo", FERRARI))];
    let cache = game.0.join("cache");
    let first_swap = Fake::new(vec![Slot::Halo]);
    let mut first = Vec::new();
    run(&game, &cache, &ops, &first_swap, &all, &mut first);
    let second_swap = Fake::new(vec![Slot::Halo]);
    let mut second = Vec::new();
    run(&game, &cache, &ops, &second_swap, &all, &mut second);
    assert_eq!(second_swap.calls.get(), 1, "a failed operation is not cached");
    assert_eq!(second, first);
}

#[test]
fn a_cached_file_with_a_broken_notes_section_is_built_again() {
    let game = Dir::new("broken-notes");
    game.put(MCLAREN, &car(b"mclaren"));
    game.put(FERRARI, &car(b"ferrari"));
    let ops = vec![op("addon.x", &part_from(MCLAREN, "rear-wing", FERRARI))];
    let cache = game.0.join("cache");
    let note = ["rear-wing is over its triangle budget"];
    let mut first = Vec::new();
    run(&game, &cache, &ops, &Fake::noting(&note), &all, &mut first);
    let file = std::fs::read_dir(&cache)
        .unwrap()
        .flatten()
        .next()
        .unwrap()
        .path();
    let mut broken = 5u64.to_le_bytes().to_vec();
    broken.extend_from_slice(b"nope!");
    broken.extend_from_slice(b"rest of the archive");
    std::fs::write(&file, broken).unwrap();

    let swap = Fake::noting(&note);
    let mut second = Vec::new();
    run(&game, &cache, &ops, &swap, &all, &mut second);
    assert_eq!(swap.calls.get(), 1, "the broken file is a miss");
    assert_eq!(second, first);
}

const REAL_MCLAREN: &str = "2025_asset_groups/f1_2025_vehicle_package/teams/mclaren/wep/mclaren.erp";
const REAL_FERRARI: &str = "2025_asset_groups/f1_2025_vehicle_package/teams/ferrari/wep/ferrari.erp";
const REAL_MYTEAM: &str =
    "2025_asset_groups/f1_2025_vehicle_package/teams/myteam_ferrari/wep/myteam_ferrari.erp";
const REAL_COMMON: &str = "2025_asset_groups/f1_2025_vehicle_package/teams/common.erp";
const REAL_COMMON_FOM: &str = "2025_asset_groups/f1_2025_vehicle_package/teams/common_fom.erp";

/// The stock F1 25 install folder, from `SWOFTY_REAL_GAME`. The real tests only read it.
fn real_game() -> PathBuf {
    PathBuf::from(std::env::var_os("SWOFTY_REAL_GAME").expect("set SWOFTY_REAL_GAME to the F1 25 folder"))
}

fn changed_cars(erps: &ErpBuild) -> Vec<String> {
    erps.changed().map(str::to_owned).collect()
}

/// Applies `ops` over the stock game with the car model library, and hands the changed archives and the warnings to
/// `check`. Nothing is written to the game folder.
fn with_stock(ops: &[Op], check: impl FnOnce(&mut ErpBuild, &[String])) {
    let game = real_game();
    let scratch = Dir::new("real-cache");
    let cache = scratch.0.join("cache");
    let root = game.clone();
    let original = move |rel: &str| root.join(rel);
    let mut erps = ErpBuild::new(&original);
    let name = |o: &Origin| o.addon.clone();
    let archives = |rel: &str| game.join(rel);
    let source = |_: &Op, s: &crate::asset::Source| Ok(game.join(&s.path));
    let specials = |rel: &str| on_disk_specials(&game, rel);
    let job = Job {
        name: &name,
        archives: &archives,
        source: &source,
        specials: &specials,
        cache: &cache,
        swap: &CarModelSwap,
    };
    let mut warnings = Vec::new();
    apply(&mut erps, ops, &all, &job, &mut warnings).unwrap();
    check(&mut erps, &warnings);
}

#[test]
#[ignore = "reads the stock F1 25 folder in SWOFTY_REAL_GAME"]
fn a_part_on_a_stock_2025_car_is_swapped_and_only_that_car_and_its_specials_are_written() {
    let ops = vec![op(
        "addon.real",
        &part_from(REAL_MCLAREN, "rear-wing", REAL_FERRARI),
    )];
    with_stock(&ops, |erps, warnings| {
        assert!(
            !warnings.iter().any(|w| w.contains("stays stock")),
            "the rear wing was not taken: {warnings:?}"
        );
        assert!(!changed_cars(erps).is_empty());
        assert!(
            changed_cars(erps)
                .iter()
                .all(|c| c.contains("/teams/mclaren/wep/mclaren")),
            "only the car and its specials changed: {:?}",
            changed_cars(erps)
        );
    });
}

#[test]
#[ignore = "reads the stock F1 25 folder in SWOFTY_REAL_GAME"]
fn a_part_on_the_2025_my_team_shared_model_changes_common_fom_and_the_copy_in_common_erp() {
    let ops = vec![
        op(
            "addon.real",
            &part_from(REAL_COMMON_FOM, "rear-wing", REAL_FERRARI),
        ),
        op("addon.real", &part_from(REAL_MYTEAM, "rear-wing", REAL_FERRARI)),
    ];
    with_stock(&ops, |erps, warnings| {
        assert!(
            warnings
                .iter()
                .any(|w| w.contains("has no car model") && w.contains("common_fom.erp")),
            "the My Team wep has no model and names common_fom.erp: {warnings:?}"
        );
        assert!(
            !warnings
                .iter()
                .any(|w| w.contains("stays stock") && w.contains("common_fom.erp: ")),
            "the shared model part was not taken: {warnings:?}"
        );
        let changed: Vec<String> = erps.changed().map(str::to_owned).collect();
        assert!(changed.iter().any(|c| c == REAL_COMMON_FOM), "{changed:?}");
        let copy_holds = erps.holds(REAL_COMMON, FOM_MODEL);
        assert_eq!(
            changed.iter().any(|c| c == REAL_COMMON),
            copy_holds,
            "common.erp is written exactly when it holds the copy of the model: {changed:?}"
        );
    });
}

#[test]
#[ignore = "reads the stock F1 25 folder in SWOFTY_REAL_GAME"]
fn a_build_with_no_car_op_changes_no_stock_archive() {
    with_stock(&[], |erps, warnings| {
        assert!(warnings.is_empty(), "{warnings:?}");
        assert!(erps.changed().next().is_none(), "no archive is written");
    });
}

#[test]
#[ignore = "reads the stock F1 25 folder in SWOFTY_REAL_GAME"]
fn a_part_on_a_stock_car_also_changes_its_stock_special_that_has_a_model() {
    let ops = vec![op(
        "addon.real",
        &part_from(REAL_MCLAREN, "rear-wing", REAL_FERRARI),
    )];
    with_stock(&ops, |erps, warnings| {
        let special =
            "2025_asset_groups/f1_2025_vehicle_package/teams/mclaren/wep/mclaren_silverstone_25.erp";
        let changed: Vec<String> = erps.changed().map(str::to_owned).collect();
        assert!(changed.iter().any(|c| c == special), "{changed:?} {warnings:?}");
    });
}

/// A team archive with the proxy resource the car model library finds a model by, a mesh and a texture.
fn proxied(body: &[u8], tex: &[u8]) -> Vec<u8> {
    archive(&[
        ("/teams/mclaren/idf/mclaren.idf?render", "ModelProxyRes", b"proxy"),
        ("body", "GfxMeshRes", body),
        ("tex", "GfxSurfaceRes", tex),
        ("handling", "VTF", b"handling"),
    ])
}

/// Applies `ops` over a game whose MCLAREN car has the special MCLAREN_SPECIAL, with `swap`, then hands the built
/// archives and the warnings to `check`.
fn with_special(game: &Dir, ops: &[Op], swap: &dyn CarSwap, check: impl FnOnce(&mut ErpBuild, &[String])) {
    let cache = game.0.join("cache");
    let root = game.0.clone();
    let original = move |rel: &str| root.join(rel);
    let mut erps = ErpBuild::new(&original);
    let name = |o: &Origin| o.addon.clone();
    let archives = |rel: &str| game.0.join(rel);
    let source = |_: &Op, s: &crate::asset::Source| Ok(game.0.join(&s.path));
    let specials = |rel: &str| {
        if rel == MCLAREN {
            vec![MCLAREN_SPECIAL.to_owned()]
        } else {
            Vec::new()
        }
    };
    let job = Job {
        name: &name,
        archives: &archives,
        source: &source,
        specials: &specials,
        cache: &cache,
        swap,
    };
    let mut warnings = Vec::new();
    apply(&mut erps, ops, &all, &job, &mut warnings).unwrap();
    check(&mut erps, &warnings);
}

/// A swap that fails on a car with a `damaged` resource, as a model the library cannot read does, and works on the rest.
struct DamagedModel;

impl CarSwap for DamagedModel {
    fn swap(
        &self,
        target: &mut dyn CarFile,
        _: &dyn CarFile,
        _: &Part,
    ) -> swofty_formats::Result<Vec<String>> {
        if target.names().iter().any(|n| n == "damaged") {
            return Err(swofty_formats::Error::Format("the model is damaged".into()));
        }
        Ok(Vec::new())
    }

    fn remove(&self, target: &mut dyn CarFile, _: Slot) -> swofty_formats::Result<Vec<String>> {
        if target.names().iter().any(|n| n == "damaged") {
            return Err(swofty_formats::Error::Format("the model is damaged".into()));
        }
        Ok(Vec::new())
    }
}

#[test]
fn a_texture_never_reaches_a_special() {
    let game = Dir::new("special-texture");
    game.put(MCLAREN, &proxied(b"mclaren", b"stock"));
    game.put(MCLAREN_SPECIAL, &proxied(b"special", b"stock"));
    game.put(
        "addon/tex.erp",
        &archive(&[("tex", "GfxSurfaceRes", b"new texture")]),
    );
    let ops = vec![op(
        "a",
        &format!(
            r#"{{"op":"car.texture","car":"{MCLAREN}","area":"livery","resource":"tex","source":"addon/tex.erp"}}"#
        ),
    )];
    let fake = Fake::new(Vec::new());
    with_special(&game, &ops, &fake, |erps, warnings| {
        assert!(warnings.is_empty(), "{warnings:?}");
        let car = erps.edit_car(MCLAREN, "v", &mut |_| Ok(())).unwrap();
        assert_eq!(car.fragment("tex", 0).unwrap(), b"new texture".to_vec());
        let special = erps.edit_car(MCLAREN_SPECIAL, "v", &mut |_| Ok(())).unwrap();
        assert_eq!(special.fragment("tex", 0).unwrap(), b"stock".to_vec());
        let changed: Vec<&str> = erps.changed().collect();
        assert!(!changed.contains(&MCLAREN_SPECIAL), "{changed:?}");
    });
}

#[test]
fn a_part_reaches_a_special_with_a_model() {
    let game = Dir::new("special-part");
    game.put(MCLAREN, &proxied(b"mclaren", b"stock"));
    game.put(MCLAREN_SPECIAL, &proxied(b"special", b"stock"));
    game.put(FERRARI, &car(b"ferrari"));
    let ops = vec![op("a", &part_from(MCLAREN, "rear-wing", FERRARI))];
    let fake = Fake::new(Vec::new());
    with_special(&game, &ops, &fake, |erps, warnings| {
        assert!(warnings.is_empty(), "{warnings:?}");
        assert_eq!(fake.calls.get(), 2, "the car and its special are swapped");
        let special = erps.edit_car(MCLAREN_SPECIAL, "v", &mut |_| Ok(())).unwrap();
        assert_eq!(special.fragment("body", 0).unwrap(), b"ferrari".to_vec());
    });
}

#[test]
fn a_special_whose_model_is_damaged_warns_and_is_not_cached() {
    let game = Dir::new("special-damaged");
    game.put(MCLAREN, &proxied(b"mclaren", b"stock"));
    game.put(
        MCLAREN_SPECIAL,
        &archive(&[
            ("/teams/mclaren/idf/mclaren.idf?render", "ModelProxyRes", b"proxy"),
            ("body", "GfxMeshRes", b"special"),
            ("damaged", "GfxSurfaceRes", b"x"),
        ]),
    );
    game.put(FERRARI, &car(b"ferrari"));
    let ops = vec![op("a", &part_from(MCLAREN, "rear-wing", FERRARI))];
    let mut first = Vec::new();
    with_special(&game, &ops, &DamagedModel, |_, warnings| {
        first = warnings.to_vec()
    });
    assert_eq!(first.len(), 1, "{first:?}");
    assert!(
        first[0].contains(MCLAREN_SPECIAL) && first[0].contains("stays stock"),
        "{first:?}"
    );
    let mut second = Vec::new();
    with_special(&game, &ops, &DamagedModel, |_, warnings| {
        second = warnings.to_vec()
    });
    assert_eq!(
        second, first,
        "the damaged special is tried and warned about again"
    );
}

/// A layout file that puts every triangle of the car's painted body in a cell of its own, and a sheet to go with it.
fn cell_layout(car: &CarResources) -> Vec<u8> {
    let model = CarModel::read(car).unwrap();
    let mut tris = Vec::new();
    for (record, r) in model.lods[0].records.iter().enumerate() {
        if r.name != "body" {
            continue;
        }
        let verts = model.record_vertices(0, record).unwrap();
        for t in model.triangles(0, record).unwrap() {
            tris.push(t.map(|v| {
                let v = &verts[v as usize];
                model.world_point(v.bone as usize, v.pos).unwrap()
            }));
        }
    }
    let side = (tris.len() as f32).sqrt().ceil();
    let mut out = b"SWPL".to_vec();
    out.extend(1u32.to_le_bytes());
    out.extend((tris.len() as u32).to_le_bytes());
    for (i, p) in tris.iter().enumerate() {
        let (x, y) = (i as f32 % side, (i as f32 / side).floor());
        let uv = [[x, y], [x + 0.8, y], [x, y + 0.8]].map(|c| c.map(|v| v / side));
        let numbers = p
            .iter()
            .flatten()
            .map(|v| *v as f32)
            .chain(uv.into_iter().flatten());
        out.extend(numbers.flat_map(f32::to_le_bytes));
    }
    out
}

#[test]
#[ignore = "reads the stock F1 25 folder in SWOFTY_REAL_GAME"]
fn paint_gives_a_stock_cars_body_its_own_sheet() {
    const CADILLAC: &str = "2025_asset_groups/f1_2026_vehicle_package/teams/gm_cadillac/wep/gm_cadillac.erp";
    let tmp = Dir::new("real-paint");
    let stock = CarResources::open(&real_game().join(CADILLAC)).unwrap();
    std::fs::write(tmp.0.join("layout.bin"), cell_layout(&stock)).unwrap();
    let mut png = Vec::new();
    let mut enc = png::Encoder::new(&mut png, 64, 64);
    enc.set_color(png::ColorType::Rgba);
    enc.write_header()
        .unwrap()
        .write_image_data(&[200, 30, 90, 255].repeat(64 * 64))
        .unwrap();
    std::fs::write(tmp.0.join("colour.png"), png).unwrap();
    let at = |name: &str| tmp.0.join(name).to_str().unwrap().to_owned();
    let paint = op(
        "a.b",
        &format!(
            r#"{{"op":"car.paint","car":"{CADILLAC}","layout":"{}","colour":"{}"}}"#,
            at("layout.bin"),
            at("colour.png")
        ),
    );
    with_stock(&[paint], |erps, warnings| {
        assert!(warnings.is_empty(), "{warnings:?}");
        assert_eq!(changed_cars(erps), [CADILLAC]);
        let car = erps.edit_car(CADILLAC, "check", &mut |_| Ok(())).unwrap();
        let named = |end: &str| {
            let name = car.names().into_iter().find(|n| n.ends_with(end)).unwrap();
            swofty_formats::texture::decode(car.resource(&name).unwrap()).unwrap()
        };
        for sheet in ["gm_cadillac_paint_d.tif.image", "gm_cadillac_paint_c.tif.image"] {
            let image = named(sheet);
            assert_eq!((image.width, image.height), (64, 64));
            assert!((image.rgba[0] as i32 - 200).abs() < 4, "{:?}", &image.rgba[..4]);
        }
        let decal = named("gm_cadillac_decal_da.tif.image");
        let model = CarModel::read(&car).unwrap();
        let before = CarModel::read(&stock).unwrap();
        for (level, lod) in model.lods.iter().enumerate() {
            let count = |m: &CarModel| -> usize {
                let of = |(i, r): (usize, &swofty_formats::car_model::Record)| match r.name.as_str() {
                    "body" => m
                        .triangles(level, i)
                        .unwrap()
                        .iter()
                        .filter(|[a, b, c]| a != b && b != c && a != c)
                        .count(),
                    _ => 0,
                };
                m.lods[level].records.iter().enumerate().map(of).sum()
            };
            assert_eq!(count(&model), count(&before), "level {level}");
            for (record, r) in lod.records.iter().enumerate().filter(|(_, r)| r.name == "body") {
                let verts = model.record_vertices(level, record).unwrap();
                let shown = model.triangles(level, record).unwrap();
                let shown = shown.iter().filter(|[a, b, c]| a != b && b != c && a != c);
                for v in shown.flatten().map(|&v| verts[v as usize]) {
                    let (x, y) = (
                        (v.uv[2] * decal.width as f32) as u32,
                        (v.uv[3] * decal.height as f32) as u32,
                    );
                    let alpha = decal.rgba[((y * decal.width + x) * 4 + 3) as usize];
                    assert_eq!(alpha, 0, "level {level} {} shows a sponsor", r.name);
                }
            }
        }
    });
}

/// The sample wheel of `SWOFTY_WHEEL_DIR`, a folder with the editor's `wheel.bin`, `wheel-colour.png` and
/// `wheel-surface.png`.
fn sample_wheel() -> PathBuf {
    std::env::var_os("SWOFTY_WHEEL_DIR")
        .map(PathBuf::from)
        .expect("SWOFTY_WHEEL_DIR")
}

fn lamps() -> [String; 15] {
    std::array::from_fn(|i| ["#00ff00", "#ff0000", "#0000ff"][i / 5].to_owned())
}

#[test]
#[ignore = "needs a game copy and an exported wheel"]
fn a_wheel_from_the_editor_goes_on_every_stock_car_with_its_own_lights() {
    let (game, dir) = (real_game(), sample_wheel());
    let read = |name: &str| std::fs::read(dir.join(name)).unwrap();
    let (model, colour, surface) = (
        read("wheel.bin"),
        read("wheel-colour.png"),
        read("wheel-surface.png"),
    );
    let lights = lamps();
    let mut cars = Vec::new();
    for year in ["2025", "2026"] {
        let teams = game.join(format!("2025_asset_groups/f1_{year}_vehicle_package/teams"));
        for team in std::fs::read_dir(&teams).unwrap() {
            let team = team.unwrap().file_name().into_string().unwrap();
            let car = teams.join(format!("{team}/wep/{team}.erp"));
            if car.is_file() {
                cars.push((car, format!("{team}{year}"), teams.join("common.erp")));
            }
        }
    }
    let (next, done) = (AtomicUsize::new(0), AtomicUsize::new(0));
    let materials = std::sync::Mutex::new(std::collections::BTreeSet::new());
    std::thread::scope(|s| {
        for _ in 0..6 {
            s.spawn(|| {
                while let Some((path, name, common)) = cars.get(next.fetch_add(1, Ordering::Relaxed)) {
                    let stock = CarResources::open(path).unwrap();
                    if !CarModel::is_in(&stock) {
                        continue;
                    }
                    let mut car = stock.clone();
                    let made = wheel::Made {
                        car: name,
                        model: &model,
                        colour: &colour,
                        surface: &surface,
                        lights: Some(&lights),
                    };
                    wheel::apply(&mut car, &made, std::slice::from_ref(common))
                        .unwrap_or_else(|e| panic!("{name}: {e}"));
                    let added: Vec<String> = car
                        .names()
                        .into_iter()
                        .filter(|n| stock.kind(n).is_none())
                        .collect();
                    assert_eq!(added.len(), 3, "{name}: {added:?}");
                    let material = added.iter().find(|n| n.ends_with(".material")).unwrap();
                    let holds = |car: &CarResources, name: &str, text: &str| {
                        let bytes = car.fragment(name, 0).unwrap();
                        bytes.windows(text.len()).any(|w| w == text.as_bytes())
                    };
                    let bound = |car: &CarResources, text: &str| {
                        let binds = car.names().into_iter();
                        binds
                            .filter(|n| car.kind(n).as_deref() == Some("GfxMatBindRes"))
                            .filter(|n| holds(car, n, text))
                            .count()
                    };
                    assert!(bound(&car, material) > 0, "{name}: nothing wears {material}");
                    assert_eq!(bound(&car, "/vehicle_revs_type"), 0, "{name}");
                    let image = added.iter().find(|n| n.ends_with(".image")).unwrap();
                    assert!(
                        holds(&car, material, image.strip_suffix(".image").unwrap()),
                        "{name}"
                    );
                    let lit = swofty_formats::texture::decode(car.resource(image).unwrap()).unwrap();
                    let most = |lamp: u32| -> Vec<u8> {
                        let w = lit.width / 15;
                        let row = lit.height / 2 * lit.width + lamp * w + w / 2;
                        lit.rgba[row as usize * 4..][..3].to_vec()
                    };
                    for (lamp, main) in [(1, 1), (7, 0), (13, 2)] {
                        let px = most(lamp);
                        assert!(
                            (0..3).all(|k| k == main || px[main] > px[k]),
                            "{name}: lamp {lamp} {px:?}"
                        );
                    }
                    let mut again = stock.clone();
                    again.put_changed(&car.changed_archive().unwrap()).unwrap();
                    assert_eq!(again.names(), car.names(), "{name}");
                    println!("{name}: {} bindings, {material}", bound(&car, material));
                    assert!(
                        materials.lock().unwrap().insert(material.clone()),
                        "{name}: {material} is taken"
                    );
                    done.fetch_add(1, Ordering::Relaxed);
                }
            });
        }
    });
    assert!(done.into_inner() >= 25);
}

#[test]
#[ignore = "needs a game copy and an exported wheel"]
fn the_build_puts_a_wheel_from_the_editor_on_a_car() {
    const HAAS: &str = "2025_asset_groups/f1_2026_vehicle_package/teams/haas/wep/haas.erp";
    let at = |name: &str| sample_wheel().join(name).to_str().unwrap().to_owned();
    let wheel = op(
        "a.b",
        &serde_json::json!({
            "op": "car.wheel", "car": HAAS, "model": at("wheel.bin"), "colour": at("wheel-colour.png"),
            "surface": at("wheel-surface.png"), "lights": lamps()
        })
        .to_string(),
    );
    with_stock(&[wheel], |erps, warnings| {
        assert!(warnings.is_empty(), "{warnings:?}");
        let changed = changed_cars(erps);
        assert!(changed.contains(&HAAS.to_owned()), "{changed:?}");
        assert!(
            changed.iter().all(|c| c.contains("/teams/haas/wep/")),
            "{changed:?}"
        );
        let car = erps.edit_car(HAAS, "check", &mut |_| Ok(())).unwrap();
        let material = car
            .names()
            .into_iter()
            .filter(|n| n.contains("_revs_type") && n.ends_with(".material"));
        assert_eq!(material.count(), 2);
        let model = CarModel::read(&car).unwrap();
        model.check_rays().unwrap();
        let on = car_model::select(&model, 0, Slot::SteeringWheel).unwrap();
        assert!(on.tris.len() > 15_000, "{}", on.tris.len());
        if let Some(out) = std::env::var_os("SWOFTY_CAR_OUT") {
            let whole: Vec<_> = car
                .names()
                .iter()
                .map(|n| car.resource(n).unwrap().clone())
                .collect();
            let path = real_game().join(HAAS);
            let mut erp = Erp::parse(&std::fs::read(path).unwrap()).unwrap();
            erp.resources = whole;
            std::fs::write(out, erp.to_bytes().unwrap()).unwrap();
        }
    });
}

#[test]
fn the_last_shape_on_a_car_is_the_one_that_is_taken() {
    let game = Dir::new("shape-winner");
    game.put(MCLAREN, &car(b"mclaren"));
    let shape = |addon: &str| {
        op(
            addon,
            &format!(r#"{{"op":"car.shape","car":"{MCLAREN}","recipe":"shape/recipe.json"}}"#),
        )
    };
    let ops = vec![shape("a"), shape("b")];
    let fake = Fake::new(Vec::new());
    let mut warnings = Vec::new();
    let cache = game.0.join("cache");
    let winner = |o: &Op| o.origin.addon == "b";
    run(&game, &cache, &ops, &fake, &winner, &mut warnings);
    assert_eq!(warnings.len(), 1, "{warnings:?}");
    assert!(warnings[0].starts_with("b:"), "{warnings:?}");
    assert!(warnings[0].contains("no car model"), "{warnings:?}");
}

/// Every non-degenerate triangle of `model` on `level`, as rounded world corners, counted by value.
fn tri_counts(model: &CarModel, level: usize, skip: &[(usize, usize)]) -> BTreeMap<String, usize> {
    let mut out = BTreeMap::new();
    for (record, _) in model.lods[level].records.iter().enumerate() {
        let verts = model.record_vertices(level, record).unwrap();
        for (index, t) in model.triangles(level, record).unwrap().into_iter().enumerate() {
            if skip.contains(&(record, index)) || t[0] == t[1] || t[1] == t[2] || t[0] == t[2] {
                continue;
            }
            let key = t
                .map(|c| {
                    let v = &verts[c as usize];
                    let p = model.world_point(v.bone as usize, v.pos).unwrap();
                    format!("{:.4},{:.4},{:.4}", p[0], p[1], p[2])
                })
                .join(" ");
            *out.entry(key).or_default() += 1;
        }
    }
    out
}

#[test]
#[ignore = "reads the stock F1 25 folder in SWOFTY_REAL_GAME"]
fn a_recipe_from_the_data_folder_reshapes_its_slot_on_every_level_and_nothing_else() {
    let tmp = Dir::new("real-shape");
    let recipe = tmp.put(
        "recipe.json",
        br#"{"version":1,"steps":[{"tool":"place","slot":"front-wing","pivot":[0,0,0],"move":[0,0.02,0.05],"turn":[0,0,0],"scale":[1,1,1]},
            {"tool":"taper","slot":"rear-wing","axis":0,"pivot":[0,0,0],"length":0.5,"strength":0.3}]}"#,
    );
    let shape = op(
        "a.b",
        &format!(
            r#"{{"op":"car.shape","car":"{REAL_MCLAREN}","recipe":"{}"}}"#,
            recipe.to_str().unwrap()
        ),
    );
    let stock = CarResources::open(&real_game().join(REAL_MCLAREN)).unwrap();
    let before = CarModel::read(&stock).unwrap();
    with_stock(&[shape], |erps, warnings| {
        assert!(warnings.is_empty(), "{warnings:?}");
        assert_eq!(changed_cars(erps), [REAL_MCLAREN]);
        let car = erps.edit_car(REAL_MCLAREN, "check", &mut |_| Ok(())).unwrap();
        let after = CarModel::read(&car).unwrap();
        for level in 0..before.lods.len() {
            let front = car_model::select(&before, level, Slot::FrontWing).unwrap();
            let rear = car_model::select(&before, level, Slot::RearWing).unwrap();
            let moved: Vec<(usize, usize)> = front
                .tris
                .iter()
                .chain(&rear.tris)
                .map(|t| (t.record, t.index))
                .collect();
            let kept = tri_counts(&before, level, &moved);
            let now = tri_counts(&after, level, &[]);
            assert_ne!(
                now,
                tri_counts(&before, level, &[]),
                "level {level} did not change"
            );
            for (tri, n) in &kept {
                assert!(
                    now.get(tri).is_some_and(|m| m >= n),
                    "level {level}: {tri} is not kept"
                );
            }
            let total = |m: &BTreeMap<String, usize>| m.values().sum::<usize>();
            assert_eq!(total(&now) - total(&kept), moved.len(), "level {level}");
        }
    });
}

#[test]
fn a_model_on_a_car_with_no_model_is_a_warning_that_names_the_add_on() {
    let game = Dir::new("model-no-model");
    game.put(MCLAREN, &car(b"mclaren"));
    let model = op(
        "addon.m",
        &format!(r#"{{"op":"car.model","car":"{MCLAREN}","slot":"camera-wing","model":"model/m.bin"}}"#),
    );
    let fake = Fake::new(Vec::new());
    let mut warnings = Vec::new();
    let cache = game.0.join("cache");
    run(&game, &cache, &[model], &fake, &all, &mut warnings);
    assert_eq!(warnings.len(), 1, "{warnings:?}");
    assert!(warnings[0].starts_with("addon.m:"), "{warnings:?}");
    assert!(warnings[0].contains("no car model"), "{warnings:?}");
}

#[test]
fn a_model_shares_its_slot_with_the_part_and_remove_that_it_replaces() {
    let car_op = |json: String| match serde_json::from_str::<AssetOp>(&json).unwrap() {
        AssetOp::Car(c) => c,
        other => panic!("not a car op: {other:?}"),
    };
    let model = car_op(format!(
        r#"{{"op":"car.model","car":"{MCLAREN}","slot":"camera-wing","model":"m.bin"}}"#
    ));
    let part = car_op(part_from(MCLAREN, "camera-wing", FERRARI));
    let remove = car_op(format!(
        r#"{{"op":"car.remove","car":"{MCLAREN}","slot":"camera-wing"}}"#
    ));
    let shape = car_op(format!(
        r#"{{"op":"car.shape","car":"{MCLAREN}","recipe":"r.json"}}"#
    ));
    assert_eq!(
        crate::planner::car_target(&model),
        crate::planner::car_target(&part)
    );
    assert_eq!(
        crate::planner::car_target(&model),
        crate::planner::car_target(&remove)
    );
    assert_ne!(
        crate::planner::car_target(&model),
        crate::planner::car_target(&shape)
    );
}

const REAL_MERCEDES: &str = "2025_asset_groups/f1_2026_vehicle_package/teams/mercedes/wep/mercedes.erp";

/// The slots a `car.model` or `car.shape` leaves alone when it is on the camera-wing.
const OTHER_SLOTS: [&str; 14] = [
    "nose",
    "front-wing",
    "sidepods",
    "engine-cover",
    "floor",
    "diffuser",
    "rear-wing",
    "halo",
    "mirrors",
    "wheels",
    "brakes",
    "suspension",
    "chassis",
    "steering-wheel",
];

#[test]
#[ignore = "reads the stock F1 25 folder in SWOFTY_REAL_GAME and the editor's night002 data in SWOFTY_NIGHT_DATA"]
fn a_model_with_paint_and_a_shape_on_the_2026_mercedes_camera_wing_is_on_every_level() {
    let data = PathBuf::from(std::env::var_os("SWOFTY_NIGHT_DATA").expect("SWOFTY_NIGHT_DATA"));
    let made = data.join("game/night002.654bad2065392047");
    let design: serde_json::Value =
        serde_json::from_slice(&std::fs::read(data.join("designs/night002.json")).unwrap()).unwrap();
    let scratch = Dir::new("real-night");
    let steps = serde_json::json!({ "version": 1, "steps": design["project"]["shape"] });
    let recipe = scratch.put("recipe.json", &serde_json::to_vec(&steps).unwrap());
    let src = |p: PathBuf| format!(r#"{{"root":"data","path":"{}"}}"#, p.to_str().unwrap());
    let model_file = made.join("model-camera-wing.bin");
    let model = ModelPart::parse(&std::fs::read(&model_file).unwrap()).unwrap();
    assert_eq!(model.tris.len(), 14);
    let model_op = op(
        "a.b",
        &format!(
            r#"{{"op":"car.model","car":"{REAL_MERCEDES}","slot":"camera-wing","model":{}}}"#,
            src(model_file)
        ),
    );
    let paint_op = op(
        "a.b",
        &format!(
            r#"{{"op":"car.paint","car":"{REAL_MERCEDES}","layout":{},"colour":{},"surface":{}}}"#,
            src(made.join("layout.bin")),
            src(made.join("colour.png")),
            src(made.join("surface.png"))
        ),
    );
    let shape_op = op(
        "a.b",
        &format!(
            r#"{{"op":"car.shape","car":"{REAL_MERCEDES}","recipe":{}}}"#,
            src(recipe)
        ),
    );
    let stock = CarResources::open(&real_game().join(REAL_MERCEDES)).unwrap();
    let before = CarModel::read(&stock).unwrap();
    with_stock(&[model_op, paint_op, shape_op], |erps, warnings| {
        assert!(warnings.is_empty(), "{warnings:?}");
        assert_eq!(changed_cars(erps), [REAL_MERCEDES]);
        let car = erps.edit_car(REAL_MERCEDES, "check", &mut |_| Ok(())).unwrap();
        let after = CarModel::read(&car).unwrap();
        assert_eq!(after.lods.len(), before.lods.len());
        let total = |m: &CarModel, level: usize| -> usize {
            (0..m.lods[level].records.len())
                .map(|r| {
                    m.triangles(level, r)
                        .unwrap()
                        .iter()
                        .filter(|t| t[0] != t[1] && t[1] != t[2] && t[0] != t[2])
                        .count()
                })
                .sum()
        };
        for level in 0..before.lods.len() {
            assert_eq!(
                car_model::select(&after, level, Slot::CameraWing)
                    .unwrap()
                    .tris
                    .len(),
                model.tris.len(),
                "level {level}: the camera-wing slot does not select the model's triangles"
            );
            let stock_wing = car_model::select(&before, level, Slot::CameraWing)
                .unwrap()
                .tris
                .len();
            assert_eq!(
                total(&after, level),
                total(&before, level) - stock_wing + model.tris.len(),
                "level {level}: the model's triangles are not all on the level"
            );
            for slot in OTHER_SLOTS {
                let slot: Slot = slot.parse().unwrap();
                assert_eq!(
                    car_model::select(&after, level, slot).unwrap().tris.len(),
                    car_model::select(&before, level, slot).unwrap().tris.len(),
                    "level {level}: the count of {slot:?} changed"
                );
            }
            for rec in 0..after.lods[level].records.len() {
                let verts = after.record_vertices(level, rec).unwrap();
                for t in after.triangles(level, rec).unwrap() {
                    assert!(
                        t.iter().all(|&c| (c as usize) < verts.len()),
                        "level {level}: index out of range"
                    );
                }
            }
        }
    });
}
