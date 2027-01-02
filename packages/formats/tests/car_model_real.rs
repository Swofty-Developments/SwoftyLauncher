//! Swaps and removes parts of stock F1 25 cars and of the built cars in /mnt/work/F1/clean-room. Ignored by default.
//! Set SWOFTY_F1_ASSETS to the game's `2025_asset_groups` folder and run one case at a time, for example
//! `cargo test -p swofty-formats --test car_model_real case_rear_2025_onto_acfl19 -- --ignored --nocapture`.
//! With SWOFTY_CAR_OUT set, each result is written there, named by case, while more than 60,500 MiB is free on /.

use std::collections::HashSet;
use std::path::{Path, PathBuf};
use std::process::Command;
use std::time::Instant;

use swofty_formats::car_model::{
    CarFile, CarModel, Finish, Found, INDEX_LIMIT, Part, Report, Slot, WheelModel, compact, fit_wheel,
    index_counts, refresh_parts, remove, select, swap,
};
use swofty_formats::erp::Erp;

const BUILT: &str = "/mnt/work/F1/clean-room";
const OUT_FLOOR_MIB: u64 = 60_500;
const GUARD: [Slot; 3] = [Slot::Wheels, Slot::Brakes, Slot::Suspension];

/// A triangle in world space on an integer grid, with its corners sorted so that equal triangles have equal keys.
type Key = [[i64; 3]; 3];

fn assets() -> Option<PathBuf> {
    std::env::var_os("SWOFTY_F1_ASSETS").map(PathBuf::from)
}

fn load(path: &Path) -> Erp {
    let bytes = std::fs::read(path).unwrap_or_else(|e| panic!("{}: {e}", path.display()));
    Erp::parse(&bytes).unwrap_or_else(|e| panic!("{}: {e}", path.display()))
}

fn built(name: &str) -> PathBuf {
    Path::new(BUILT).join(name)
}

fn key(tri: [[f64; 3]; 3]) -> Key {
    let mut k = tri.map(|p| p.map(|x| (x * 1e4).round() as i64));
    k.sort_unstable();
    k
}

/// The world point the axle of a slot is measured from: the front axle for the front wing, the rear for the rear wing.
fn axle(model: &CarModel, slot: Slot) -> [f64; 3] {
    let (a, b) = match slot {
        Slot::FrontWing => ("wheel_fl", "wheel_fr"),
        _ => ("wheel_bl", "wheel_br"),
    };
    let point = |name: &str| {
        let bone = model.bone_named(name).expect("wheel bone");
        model.world_point(bone, [0.0; 3]).unwrap()
    };
    let (p, q) = (point(a), point(b));
    [(p[0] + q[0]) / 2.0, (p[1] + q[1]) / 2.0, (p[2] + q[2]) / 2.0]
}

/// Every non-degenerate triangle of `level`, with the names of its bones and its world corners.
fn corners_of(model: &CarModel, level: usize) -> Vec<([String; 3], [[f64; 3]; 3])> {
    let mut out = Vec::new();
    for r in 0..model.lods[level].records.len() {
        let verts = model.record_vertices(level, r).unwrap();
        for c in model.triangles(level, r).unwrap() {
            if c[0] == c[1] || c[1] == c[2] || c[0] == c[2] {
                continue;
            }
            let names = c.map(|v| {
                model
                    .bone_name(verts[v as usize].bone as usize)
                    .unwrap()
                    .to_string()
            });
            let world = c.map(|v| {
                let vert = verts[v as usize];
                model.world_point(vert.bone as usize, vert.pos).unwrap()
            });
            out.push((names, world));
        }
    }
    out
}

/// Whether a point lies in the region a wing takes: ahead of the front axle, or behind the rear one and above the
/// floor line. The region is measured from the axle the way the crate measures it.
fn in_region(slot: Slot, axle: [f64; 3], p: [f64; 3]) -> bool {
    match slot {
        Slot::FrontWing => p[2] >= axle[2] + 0.15,
        _ => p[2] <= axle[2] - 0.35 && p[1] >= 0.25,
    }
}

/// Keys of the chassis triangles that lie wholly in the region of `slot` on `level`.
fn chassis_in_region(model: &CarModel, level: usize, slot: Slot) -> HashSet<Key> {
    let a = axle(model, slot);
    corners_of(model, level)
        .into_iter()
        .filter(|(names, world)| {
            names.iter().all(|n| Slot::Chassis.takes(n)) && world.iter().all(|&p| in_region(slot, a, p))
        })
        .map(|(_, world)| key(world))
        .collect()
}

/// For each level, how many chassis triangles the original car had wholly in the region that are still there.
fn residual(before: &CarModel, after: &CarModel, slot: Slot) -> Vec<usize> {
    (0..before.lods.len())
        .map(|level| {
            let original = chassis_in_region(before, level, slot);
            chassis_in_region(after, level, slot)
                .intersection(&original)
                .count()
        })
        .collect()
}

/// The triangles whose bones are all wheels, brakes or suspension, per level and sorted.
fn guard_keys(model: &CarModel) -> Vec<(usize, Key)> {
    let mut out = Vec::new();
    for level in 0..model.lods.len() {
        for (names, world) in corners_of(model, level) {
            if names.iter().all(|n| GUARD.iter().any(|s| s.takes(n))) {
                out.push((level, key(world)));
            }
        }
    }
    out.sort_unstable();
    out
}

/// Reads the archive back and checks that every vertex and index is usable.
fn check_model(label: &str, bytes: &[u8]) -> CarModel {
    let erp = Erp::parse(bytes).unwrap();
    let model = CarModel::read(&erp).unwrap();
    model.check_rays().unwrap_or_else(|e| panic!("{label}: {e}"));
    for (level, lod) in model.lods.iter().enumerate() {
        for r in 0..lod.records.len() {
            let verts = model.record_vertices(level, r).unwrap();
            for v in &verts {
                assert!(
                    v.pos.iter().all(|x| x.is_finite()),
                    "{label}: NaN position on level {level}"
                );
                assert!(
                    v.normal.iter().all(|x| x.is_finite()),
                    "{label}: NaN normal on level {level}"
                );
                assert!(
                    v.uv.iter().all(|x| x.is_finite()),
                    "{label}: NaN uv on level {level}"
                );
                assert!(
                    (v.bone as usize) < model.bones.len(),
                    "{label}: bone {} out of range",
                    v.bone
                );
            }
            for tri in model.triangles(level, r).unwrap() {
                assert!(
                    tri.iter().all(|&v| (v as usize) < verts.len()),
                    "{label}: index out of range"
                );
            }
        }
    }
    model
}

/// For each edge of a triangle: its 3D length and its UV span, the larger of the xy and zw spans.
fn uv_per_metre(
    model: &CarModel,
    verts: &[swofty_formats::car_model::Vertex],
    c: [u32; 3],
) -> Vec<(f64, f64)> {
    (0..3)
        .map(|e| {
            let (a, b) = (verts[c[e] as usize], verts[c[(e + 1) % 3] as usize]);
            let pa = model.world_point(a.bone as usize, a.pos).unwrap();
            let pb = model.world_point(b.bone as usize, b.pos).unwrap();
            let d3 = (0..3).map(|k| (pa[k] - pb[k]).powi(2)).sum::<f64>().sqrt();
            let du = ((a.uv[0] - b.uv[0]).powi(2) + (a.uv[1] - b.uv[1]).powi(2)).sqrt();
            let dz = ((a.uv[2] - b.uv[2]).powi(2) + (a.uv[3] - b.uv[3]).powi(2)).sqrt();
            (d3, f64::from(du.max(dz)))
        })
        .collect()
}

/// Median UV units per metre over the body's edges, taken as the density of the paint.
fn body_density(model: &CarModel) -> f64 {
    let Some(body) = model.lods[0].records.iter().position(|r| r.name == "body") else {
        return 1.0;
    };
    let verts = model.record_vertices(0, body).unwrap();
    let mut ratios: Vec<f64> = model
        .triangles(0, body)
        .unwrap()
        .iter()
        .flat_map(|&c| uv_per_metre(model, &verts, c))
        .filter(|&(d3, uv)| d3 > 1e-6 && uv > 1e-9)
        .map(|(d3, uv)| uv / d3)
        .collect();
    if ratios.is_empty() {
        return 1.0;
    }
    ratios.sort_by(f64::total_cmp);
    ratios[ratios.len() / 2]
}

/// The world keys of the painted triangles of level 0.
fn painted_keys(model: &CarModel) -> HashSet<Key> {
    let Some(body) = model.lods[0].records.iter().position(|r| r.name == "body") else {
        return HashSet::new();
    };
    let verts = model.record_vertices(0, body).unwrap();
    model
        .triangles(0, body)
        .unwrap()
        .iter()
        .map(|c| {
            key(c.map(|v| {
                let vert = verts[v as usize];
                model.world_point(vert.bone as usize, vert.pos).unwrap()
            }))
        })
        .collect()
}

/// Painted triangles of level 0 whose longest UV edge exceeds four times the density, among those `keep` accepts,
/// and how many painted triangles `keep` accepts.
fn stretched(model: &CarModel, density: f64, keep: &dyn Fn(&Key) -> bool) -> (usize, usize) {
    let Some(body) = model.lods[0].records.iter().position(|r| r.name == "body") else {
        return (0, 0);
    };
    let (mut bad, mut total) = (0, 0);
    let verts = model.record_vertices(0, body).unwrap();
    for c in model.triangles(0, body).unwrap() {
        let world = c.map(|v| {
            let vert = verts[v as usize];
            model.world_point(vert.bone as usize, vert.pos).unwrap()
        });
        if !keep(&key(world)) {
            continue;
        }
        total += 1;
        if uv_per_metre(model, &verts, c)
            .iter()
            .any(|&(d3, uv)| d3 > 1e-6 && uv > 4.0 * density * d3)
        {
            bad += 1;
        }
    }
    (bad, total)
}

/// Prints how many painted triangles have a UV edge over four times the density, before the swap and after it, and
/// among the ones the swap added.
fn print_paint(name: &str, before: &CarModel, after: &CarModel) {
    let density = body_density(before);
    let before_paint = painted_keys(before);
    let (b0, t0) = stretched(before, density, &|_| true);
    let (b1, t1) = stretched(after, density, &|k| !before_paint.contains(k));
    let (ba, ta) = stretched(after, density, &|_| true);
    println!(
        "{name}: painted triangles with a stretched UV edge: new from the swap {b1} of {t1} ({:.3}%), all after {ba} of {ta} ({:.3}%), before {b0} of {t0} ({:.3}%)",
        pct(b1, t1),
        pct(ba, ta),
        pct(b0, t0)
    );
}

fn pct(bad: usize, total: usize) -> f64 {
    if total == 0 {
        0.0
    } else {
        100.0 * bad as f64 / total as f64
    }
}

fn free_mib() -> u64 {
    let out = Command::new("df")
        .args(["-BM", "--output=avail", "/"])
        .output()
        .unwrap();
    String::from_utf8_lossy(&out.stdout)
        .lines()
        .last()
        .unwrap_or("0")
        .trim()
        .trim_end_matches('M')
        .parse()
        .unwrap_or(0)
}

fn write_out(name: &str, bytes: &[u8]) {
    let Some(dir) = std::env::var_os("SWOFTY_CAR_OUT") else {
        return;
    };
    let free = free_mib();
    if free <= OUT_FLOOR_MIB {
        println!("  not written: {free} MiB free on /, needs more than {OUT_FLOOR_MIB}");
        return;
    }
    let path = Path::new(&dir).join(format!("{name}.erp"));
    std::fs::write(&path, bytes).unwrap();
    println!("  written {}", path.display());
}

fn print_report(name: &str, report: &Report) {
    for lr in &report.lods {
        println!(
            "  {} level {} from {}: target {:?}, source {:?}, removed {}, added {}, new records {}",
            lr.slot.name(),
            lr.level,
            lr.source_level,
            lr.target_found,
            lr.source_found,
            lr.removed,
            lr.added,
            lr.records
        );
    }
    println!("  {name}: emptied levels {:?}", report.emptied);
    println!("  {name}: notes {:?}", report.notes);
    println!("  {name}: skipped source records {:?}", report.skipped);
    println!(
        "  {name}: part models that now differ {:?}",
        report.part_models_differ
    );
}

/// The checks every case makes on the written car: the region holds none of the original chassis, and the wheels,
/// brakes and suspension are as they were.
fn finish_case(name: &str, target: &mut Erp, before: &CarModel, slots: &[Slot], report: &Report) {
    print_report(name, report);
    let bytes = target.to_bytes().unwrap();
    let after = check_model(name, &bytes);
    assert_eq!(
        guard_keys(&after),
        guard_keys(before),
        "{name}: wheels, brakes or suspension changed"
    );
    let mut left_total = 0;
    for &slot in slots {
        let left = residual(before, &after, slot);
        let rule_on = select(before, 0, slot).unwrap().found != Found::Bones;
        println!(
            "  {name}: {} chassis triangles left in the region per level {left:?}, chassis rule {}",
            slot.name(),
            if rule_on { "on" } else { "off" }
        );
        left_total += left.iter().sum::<usize>();
        if rule_on {
            assert!(
                left.iter().all(|&n| n == 0),
                "{name}: {} chassis triangles of the original car remain in the {} region",
                left.iter().sum::<usize>(),
                slot.name()
            );
        }
    }
    let removed: usize = report.lods.iter().map(|l| l.removed).sum();
    let added: usize = report.lods.iter().map(|l| l.added).sum();
    println!("{name}: removed {removed}, added {added}, left in region {left_total}");
    print_paint(name, before, &after);
    write_out(name, &bytes);
}

fn run_swap(name: &str, target_path: &Path, source_path: &Path, slots: &[Slot], finish: Finish) {
    let mut target = load(target_path);
    let before = CarModel::read(&target).unwrap();
    let source = load(source_path);
    let parts: Vec<Part> = slots
        .iter()
        .map(|&s| Part {
            finish,
            ..Part::new(s)
        })
        .collect();
    let t0 = Instant::now();
    let report = swap(&mut target, &source, &parts).unwrap();
    println!("{name}: swap took {:?}", t0.elapsed());
    finish_case(name, &mut target, &before, slots, &report);
}

fn run_remove(name: &str, target_path: &Path, slots: &[Slot]) {
    let mut target = load(target_path);
    let before = CarModel::read(&target).unwrap();
    let t0 = Instant::now();
    let report = remove(&mut target, slots).unwrap();
    println!("{name}: remove took {:?}", t0.elapsed());
    finish_case(name, &mut target, &before, slots, &report);
}

/// Stock 2025 McLaren wings onto the 2025 Ferrari, and the 2026 McLaren rear wing onto it. Both are stock cars, so
/// the slot's world box of the target must sit where the source's does after the axle offset.
#[test]
#[ignore]
fn swaps_wings_between_stock_cars() {
    let Some(root) = assets() else {
        eprintln!("SWOFTY_F1_ASSETS is not set; skipping");
        return;
    };
    let mclaren25 = root.join("f1_2025_vehicle_package/teams/mclaren/wep/mclaren.erp");
    let mclaren26 = root.join("f1_2026_vehicle_package/teams/mclaren/wep/mclaren.erp");
    let ferrari25 = root.join("f1_2025_vehicle_package/teams/ferrari/wep/ferrari.erp");
    let cases: [(&str, &Path, Vec<Slot>); 2] = [
        (
            "2025 McLaren front and rear wing onto 2025 Ferrari",
            &mclaren25,
            vec![Slot::FrontWing, Slot::RearWing],
        ),
        (
            "2026 McLaren rear wing onto 2025 Ferrari",
            &mclaren26,
            vec![Slot::RearWing],
        ),
    ];
    for (label, source_path, slots) in cases {
        let source = load(source_path);
        let source_model = CarModel::read(&source).unwrap();
        let mut target = load(&ferrari25);
        let before = CarModel::read(&target).unwrap();
        let before_guard = guard_keys(&before);
        let parts: Vec<Part> = slots.iter().map(|&s| Part::new(s)).collect();
        let t0 = Instant::now();
        let report = swap(&mut target, &source, &parts).unwrap();
        println!("{label}: swap took {:?}", t0.elapsed());
        print_report(label, &report);
        let bytes = target.to_bytes().unwrap();
        let after = check_model(label, &bytes);
        assert_eq!(
            guard_keys(&after),
            before_guard,
            "{label}: wheels, brakes or suspension changed"
        );
        print_paint(label, &before, &after);
        for slot in &slots {
            let got = world_tris(&after, *slot);
            let want = world_tris(&source_model, *slot);
            assert!(
                !got.is_empty(),
                "{label}: no {} triangles after the swap",
                slot.name()
            );
            let (glo, ghi) = bbox(&got);
            let (wlo, whi) = bbox(&want);
            let gc: [f64; 3] = std::array::from_fn(|k| (glo[k] + ghi[k]) / 2.0);
            let wc: [f64; 3] = std::array::from_fn(|k| (wlo[k] + whi[k]) / 2.0);
            let ga = axle(&after, *slot);
            let wa = axle(&source_model, *slot);
            for k in 0..3 {
                let expect = wc[k] + (ga[k] - wa[k]);
                assert!(
                    (gc[k] - expect).abs() < 0.35,
                    "{label}: {} centre off by {} on axis {k}",
                    slot.name(),
                    gc[k] - expect
                );
            }
            println!(
                "  {} centre {gc:?}, source centre {wc:?} moved by the axle offset",
                slot.name()
            );
        }
    }
}

/// The world triangles that `slot` takes on level 0.
fn world_tris(model: &CarModel, slot: Slot) -> Vec<[[f64; 3]; 3]> {
    let sel = select(model, 0, slot).unwrap();
    sel.tris
        .iter()
        .map(|t| {
            let verts = model.record_vertices(0, t.record).unwrap();
            t.corners.map(|v| {
                let vert = verts[v as usize];
                model.world_point(vert.bone as usize, vert.pos).unwrap()
            })
        })
        .collect()
}

fn bbox(tris: &[[[f64; 3]; 3]]) -> ([f64; 3], [f64; 3]) {
    let mut lo = [f64::MAX; 3];
    let mut hi = [f64::MIN; 3];
    for p in tris.iter().flatten() {
        for (k, &v) in p.iter().enumerate() {
            lo[k] = lo[k].min(v);
            hi[k] = hi[k].max(v);
        }
    }
    (lo, hi)
}

fn stock(name: &str) -> Option<PathBuf> {
    assets().map(|root| root.join(name))
}

const MCLAREN25: &str = "f1_2025_vehicle_package/teams/mclaren/wep/mclaren.erp";

#[test]
#[ignore]
fn case_rear_2025_onto_acfl19() {
    let (Some(src), Some(_)) = (stock(MCLAREN25), assets()) else {
        eprintln!("SWOFTY_F1_ASSETS is not set; skipping");
        return;
    };
    run_swap(
        "rear-2025-onto-acfl19",
        &built("acfl19/ferrari/out/redbull.erp"),
        &src,
        &[Slot::RearWing],
        Finish::Own,
    );
}

#[test]
#[ignore]
fn case_rear_2025_onto_acfl24() {
    let (Some(src), Some(_)) = (stock(MCLAREN25), assets()) else {
        eprintln!("SWOFTY_F1_ASSETS is not set; skipping");
        return;
    };
    run_swap(
        "rear-2025-onto-acfl24",
        &built("acfl24/ferrari/out/redbull.erp"),
        &src,
        &[Slot::RearWing],
        Finish::Own,
    );
}

#[test]
#[ignore]
fn case_front_2025_onto_acfl24() {
    let (Some(src), Some(_)) = (stock(MCLAREN25), assets()) else {
        eprintln!("SWOFTY_F1_ASSETS is not set; skipping");
        return;
    };
    run_swap(
        "front-2025-onto-acfl24",
        &built("acfl24/ferrari/out/redbull.erp"),
        &src,
        &[Slot::FrontWing],
        Finish::Own,
    );
}

#[test]
#[ignore]
fn case_front_2025_onto_acfl19() {
    let (Some(src), Some(_)) = (stock(MCLAREN25), assets()) else {
        eprintln!("SWOFTY_F1_ASSETS is not set; skipping");
        return;
    };
    run_swap(
        "front-2025-onto-acfl19",
        &built("acfl19/ferrari/out/redbull.erp"),
        &src,
        &[Slot::FrontWing],
        Finish::Own,
    );
}

#[test]
#[ignore]
fn case_acfl19_rear_onto_stock_2025() {
    let (Some(target), Some(_)) = (stock(MCLAREN25), assets()) else {
        eprintln!("SWOFTY_F1_ASSETS is not set; skipping");
        return;
    };
    run_swap(
        "acfl19-rear-onto-stock-2025",
        &target,
        &built("acfl19/ferrari/out/redbull.erp"),
        &[Slot::RearWing],
        Finish::Livery,
    );
}

#[test]
#[ignore]
fn case_acfl24_front_onto_stock_2025() {
    let (Some(target), Some(_)) = (stock(MCLAREN25), assets()) else {
        eprintln!("SWOFTY_F1_ASSETS is not set; skipping");
        return;
    };
    run_swap(
        "acfl24-front-onto-stock-2025",
        &target,
        &built("acfl24/ferrari/out/redbull.erp"),
        &[Slot::FrontWing],
        Finish::Livery,
    );
}

#[test]
#[ignore]
fn case_remove_rear_stock_2025() {
    let Some(target) = stock(MCLAREN25) else {
        eprintln!("SWOFTY_F1_ASSETS is not set; skipping");
        return;
    };
    run_remove("remove-rear-stock-2025", &target, &[Slot::RearWing]);
}

#[test]
#[ignore]
fn case_remove_rear_acfl19() {
    run_remove(
        "remove-rear-acfl19",
        &built("acfl19/ferrari/out/redbull.erp"),
        &[Slot::RearWing],
    );
}

/// Prints how the record spheres and the model box are stored on a stock car and on a built one, for the rule in
/// `geometry.sphere` of the clean-room build: the centre is the middle of the box of the record's bone-local
/// positions, and the radius is the farthest of them from it.
#[test]
#[ignore]
fn sphere_and_box_rules_on_stock_and_built() {
    let Some(stock_path) = stock(MCLAREN25) else {
        eprintln!("SWOFTY_F1_ASSETS is not set; skipping");
        return;
    };
    for (label, erp) in [
        ("stock 2025 McLaren", load(&stock_path)),
        (
            "built acfl24 Ferrari",
            load(&built("acfl24/ferrari/out/redbull.erp")),
        ),
    ] {
        let model = CarModel::read(&erp).unwrap();
        let mut shown = 0;
        let (mut all_lo, mut all_hi) = ([f32::MAX; 3], [f32::MIN; 3]);
        for r in 0..model.lods[0].records.len() {
            let verts = model.record_vertices(0, r).unwrap();
            let used: Vec<[f32; 3]> = model
                .triangles(0, r)
                .unwrap()
                .iter()
                .flatten()
                .map(|&v| verts[v as usize].pos)
                .collect();
            for p in &used {
                for k in 0..3 {
                    all_lo[k] = all_lo[k].min(p[k]);
                    all_hi[k] = all_hi[k].max(p[k]);
                }
            }
            if used.is_empty() || shown >= 3 {
                continue;
            }
            shown += 1;
            let rec = &model.lods[0].records[r];
            let mut lo = used[0];
            let mut hi = used[0];
            for p in &used {
                for k in 0..3 {
                    lo[k] = lo[k].min(p[k]);
                    hi[k] = hi[k].max(p[k]);
                }
            }
            let mid: [f32; 3] = std::array::from_fn(|k| (lo[k] + hi[k]) / 2.0);
            let far = used
                .iter()
                .map(|p| (0..3).map(|k| (p[k] - mid[k]).powi(2)).sum::<f32>().sqrt())
                .fold(0.0f32, f32::max);
            let stored = rec.sphere;
            let far_stored = used
                .iter()
                .map(|p| (0..3).map(|k| (p[k] - stored[k]).powi(2)).sum::<f32>().sqrt())
                .fold(0.0f32, f32::max);
            println!(
                "{label}: record {} ({}): stored sphere {:?}, box-midpoint centre {mid:?} radius {far:.4}; farthest from stored centre {far_stored:.4}",
                r, rec.name, stored
            );
        }
        let (sphere, lo, hi) = model.model_bounds().unwrap();
        println!("{label}: model sphere {sphere:?}, model box {lo:?} to {hi:?}");
        println!("{label}: min and max over the used level 0 positions {all_lo:?} to {all_hi:?}");
    }
}

fn team_car(file: &str) -> PathBuf {
    assets()
        .expect("SWOFTY_F1_ASSETS")
        .join("f1_2025_vehicle_package/teams")
        .join(file)
}

#[test]
#[ignore]
fn case_rear_2025_onto_common_fom() {
    let Some(_) = assets() else {
        eprintln!("SWOFTY_F1_ASSETS is not set; skipping");
        return;
    };
    run_swap(
        "rear-2025-onto-common-fom",
        &team_car("common_fom.erp"),
        &stock(MCLAREN25).unwrap(),
        &[Slot::RearWing],
        Finish::Livery,
    );
}

/// The driver's hands follow the steering wheel: after the swap each hand must sit in the target's steering wheel
/// frame where the source's hand sits in the source's, in both the model and the render copy.
#[test]
#[ignore]
fn case_steering_wheel_2025_mclaren_onto_ferrari() {
    let Some(root) = assets() else {
        eprintln!("SWOFTY_F1_ASSETS is not set; skipping");
        return;
    };
    let source_path = root.join("f1_2025_vehicle_package/teams/mclaren/wep/mclaren.erp");
    let target_path = root.join("f1_2025_vehicle_package/teams/ferrari/wep/ferrari.erp");
    let source = load(&source_path);
    let donor = CarModel::read(&source).unwrap();
    let mut target = load(&target_path);
    let part = Part::new(Slot::SteeringWheel);
    let report = swap(&mut target, &source, &[part]).unwrap();
    print_report("steering-wheel", &report);
    let bytes = target.to_bytes().unwrap();
    let after = check_model("steering-wheel", &bytes);
    assert!(
        !report.notes.iter().any(|n| n.contains("stay where they were")),
        "a hand was not moved: {:?}",
        report.notes
    );
    let steer_src = donor
        .nodes
        .iter()
        .position(|n| n.name == "steering_wheel")
        .unwrap();
    let steer_dst = after
        .nodes
        .iter()
        .position(|n| n.name == "steering_wheel")
        .unwrap();
    let render_bytes = Erp::parse(&bytes).unwrap();
    let render = render_bytes
        .fragment(&format!("{}?render", after.stem), 0)
        .unwrap();
    for hand in ["d_lhand_dummy", "d_rhand_dummy"] {
        let hs = donor.nodes.iter().position(|n| n.name == hand).unwrap();
        let hd = after.nodes.iter().position(|n| n.name == hand).unwrap();
        let want = donor
            .node_local(steer_src, donor.node_world(hs, [0.0; 3]).unwrap())
            .unwrap();
        let got = after
            .node_local(steer_dst, after.node_world(hd, [0.0; 3]).unwrap())
            .unwrap();
        for k in 0..3 {
            assert!(
                (want[k] - got[k]).abs() < 1e-3,
                "{hand} sits at {got:?} in the steering wheel frame, the source has {want:?}"
            );
        }
        let t: Vec<u8> = after.nodes[hd].t.iter().flat_map(|x| x.to_le_bytes()).collect();
        assert!(
            render.windows(t.len()).any(|w| w == t.as_slice()),
            "{hand} is not in the render copy"
        );
        println!("  {hand}: {got:?} in the steering wheel frame, source {want:?}");
    }
}

#[test]
#[ignore]
fn every_stock_car_has_valid_ray_tables() {
    let Some(root) = assets() else {
        eprintln!("SWOFTY_F1_ASSETS is not set; skipping");
        return;
    };
    let teams = root.join("f1_2025_vehicle_package/teams");
    let mut files: Vec<PathBuf> = vec![teams.join("common_fom.erp")];
    for team in std::fs::read_dir(&teams).unwrap().flatten() {
        let wep = team.path().join("wep");
        if let Ok(dir) = std::fs::read_dir(&wep) {
            files.extend(
                dir.flatten()
                    .map(|e| e.path())
                    .filter(|p| p.extension().is_some_and(|x| x == "erp")),
            );
        }
    }
    files.sort();
    let mut checked = 0;
    for path in &files {
        if !path.exists() {
            continue;
        }
        let erp = load(path);
        let model = match CarModel::read(&erp) {
            Ok(model) => model,
            Err(e) if e.to_string().contains("no team") => {
                println!("{}: not a car, {e}", path.display());
                continue;
            }
            Err(e) => panic!("{}: {e}", path.display()),
        };
        model
            .check_rays()
            .unwrap_or_else(|e| panic!("{}: {e}", path.display()));
        let with_lists = model.lods.iter().filter(|l| !l.ranges.is_empty()).count();
        println!("{}: {} levels with ray tables", path.display(), with_lists);
        checked += 1;
    }
    println!("checked {checked} stock cars");
    assert!(checked > 0);
}

/// Every slot of a car from a car of its own, one after the other, as a design of many parts does it.
#[test]
#[ignore]
fn a_car_of_many_parts_stays_below_the_index_limit() {
    let Some(root) = assets() else { return };
    let teams = [
        "mclaren", "mercedes", "redbull", "williams", "haas", "sauber", "lotus",
    ];
    let wep = |t: &str| root.join(format!("f1_2026_vehicle_package/teams/{t}/wep/{t}.erp"));
    let slots = [
        Slot::Nose,
        Slot::FrontWing,
        Slot::Sidepods,
        Slot::EngineCover,
        Slot::Floor,
        Slot::Diffuser,
        Slot::RearWing,
        Slot::Halo,
        Slot::Mirrors,
        Slot::Wheels,
        Slot::Suspension,
        Slot::SteeringWheel,
    ];
    let highest = |e: &Erp| {
        let m = CarModel::read(e).unwrap();
        m.lods
            .iter()
            .flat_map(|l| &l.records)
            .map(|r| r.first)
            .max()
            .unwrap()
    };
    let fill = &|name: &str| {
        let (mut loose, mut tight) = (load(&wep(name)), load(&wep(name)));
        let stock = index_counts(&tight).unwrap();
        for (i, slot) in slots.into_iter().enumerate() {
            let source = load(&wep(teams[i % teams.len()]));
            for car in [&mut loose, &mut tight] {
                if let Err(e) = swap(car, &source, &[Part::new(slot)]) {
                    println!("{name} {slot:?}: {e}");
                }
            }
            compact(&mut tight, &stock).unwrap();
            println!(
                "{name} {slot:?}: highest draw {} as before, {} now, limit {INDEX_LIMIT}",
                highest(&loose),
                highest(&tight)
            );
        }
        let (a, b) = (CarModel::read(&loose).unwrap(), CarModel::read(&tight).unwrap());
        for l in 0..a.lods.len() {
            for r in 0..a.lods[l].records.len() {
                assert_eq!(
                    a.triangles(l, r).unwrap(),
                    b.triangles(l, r).unwrap(),
                    "level {l} record {r}"
                );
            }
        }
        assert!(highest(&tight) < INDEX_LIMIT);
        let cut = refresh_parts(&mut tight).unwrap();
        println!("{name}: {cut} part meshes cut again");
        assert!(cut > 0);
        assert_eq!(refresh_parts(&mut tight).unwrap(), 0, "{name}");
    };
    std::thread::scope(|s| {
        for name in ["ferrari", "myteam_ferrari"] {
            s.spawn(move || fill(name));
        }
    });
}

/// The parts' own meshes of the game's cars are slices of the whole car, which is what `refresh_parts` takes them for.
#[test]
#[ignore]
fn the_game_s_own_part_meshes_are_left_as_they_are() {
    let Some(root) = assets() else { return };
    let only = std::env::var("SWOFTY_CARS").unwrap_or_default();
    for year in ["2025", "2026"] {
        let teams = root.join(format!("f1_{year}_vehicle_package/teams"));
        let mut names: Vec<String> = std::fs::read_dir(&teams)
            .unwrap()
            .map(|e| e.unwrap().file_name().into_string().unwrap())
            .filter(|t| only.is_empty() || only.split(',').any(|o| o == t))
            .collect();
        names.sort();
        let checks: Vec<_> = names
            .into_iter()
            .map(|t| (teams.join(format!("{t}/wep/{t}.erp")), format!("{t}{year}")))
            .filter(|(path, _)| path.is_file())
            .collect();
        for some in checks.chunks(6) {
            std::thread::scope(|s| {
                for (path, name) in some {
                    s.spawn(move || {
                        let mut car = load(path);
                        if CarModel::is_in(&car) {
                            let written = refresh_parts(&mut car);
                            println!("{name}: {written:?} part meshes differ");
                            assert_eq!(written.unwrap(), 0, "{name}");
                        }
                    });
                }
            });
        }
    }
}

/// A wheel from the editor (`SWOFTY_WHEEL`, a `wheel.bin`) goes on every car of the game, in the place of its own.
#[test]
#[ignore]
fn an_editors_wheel_goes_on_every_car() {
    let (Some(root), Some(file)) = (assets(), std::env::var_os("SWOFTY_WHEEL")) else {
        return;
    };
    let wheel = &WheelModel::parse(&std::fs::read(file).unwrap()).unwrap();
    let mut cars = Vec::new();
    for year in ["2025", "2026"] {
        let teams = root.join(format!("f1_{year}_vehicle_package/teams"));
        for team in std::fs::read_dir(&teams).unwrap() {
            let team = team.unwrap().file_name().into_string().unwrap();
            cars.push((
                teams.join(format!("{team}/wep/{team}.erp")),
                format!("{team}{year}"),
            ));
        }
        cars.push((teams.join("common_fom.erp"), format!("common_fom{year}")));
    }
    cars.sort();
    for some in cars.chunks(6) {
        std::thread::scope(|s| {
            for (path, name) in some.iter().filter(|(path, _)| path.is_file()) {
                s.spawn(move || {
                    let mut car = load(path);
                    if !CarModel::is_in(&car) {
                        return;
                    }
                    let tris = |car: &Erp| -> Vec<usize> {
                        let m = CarModel::read(car).unwrap();
                        (0..m.lods.len())
                            .map(|l| select(&m, l, Slot::SteeringWheel).unwrap().tris.len())
                            .collect()
                    };
                    let (before, stock) = (tris(&car), index_counts(&car).unwrap());
                    let added = fit_wheel(&mut car, wheel).unwrap_or_else(|e| panic!("{name}: {e}"));
                    compact(&mut car, &stock).unwrap();
                    let cut = refresh_parts(&mut car).unwrap();
                    let after = tris(&car);
                    println!("{name}: wheel {before:?} now {after:?}, {cut} part meshes");
                    CarModel::read(&car).unwrap().check_rays().unwrap();
                    assert_eq!(after[0], added, "{name}");
                    let drawn = |t: &[usize]| t.iter().map(|&n| n > 0).collect::<Vec<_>>();
                    assert_eq!(drawn(&after), drawn(&before), "{name}");
                });
            }
        });
    }
}
