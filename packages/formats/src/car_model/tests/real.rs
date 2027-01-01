use std::path::PathBuf;

use super::*;
use crate::erp::Erp;

fn assets() -> Option<PathBuf> {
    std::env::var_os("SWOFTY_F1_ASSETS").map(PathBuf::from)
}

/// Every texcoord 1 element of every stream of `path`, decoded and encoded again, must give the same bytes.
fn texcoord_one_round_trips(path: &std::path::Path) -> usize {
    let bytes = std::fs::read(path).unwrap_or_else(|e| panic!("{}: {e}", path.display()));
    let erp = Erp::parse(&bytes).unwrap_or_else(|e| panic!("{}: {e}", path.display()));
    let model = CarModel::read(&erp).unwrap_or_else(|e| panic!("{}: {e}", path.display()));
    let mut checked = 0;
    for lod in &model.lods {
        for rec in &lod.records {
            for &k in &rec.streams {
                let decl = lod.decl[k];
                if decl[2] != codec::TEXCOORD || decl[3] != 1 {
                    continue;
                }
                let buf = &model.buffers[&lod.refs[k]];
                let stride = buf.head[1] as usize;
                for chunk in buf.data.chunks_exact(stride) {
                    let mut v = Vertex::default();
                    codec::decode(&mut v, decl[2], decl[3], stride, chunk).unwrap();
                    let mut out = Vec::new();
                    codec::encode(&mut out, decl[2], decl[3], stride, &v).unwrap();
                    assert_eq!(
                        out,
                        chunk,
                        "{}: texcoord 1 element {checked} changed",
                        path.display()
                    );
                    checked += 1;
                }
            }
        }
    }
    checked
}

#[test]
#[ignore]
fn texcoord_one_round_trips_on_the_real_2025_fom_car() {
    let Some(root) = assets() else {
        eprintln!("SWOFTY_F1_ASSETS is not set; skipping");
        return;
    };
    let path = root.join("f1_2025_vehicle_package/teams/common_fom.erp");
    let n = texcoord_one_round_trips(&path);
    println!("common_fom.erp: {n} texcoord 1 elements round trip byte for byte");
    assert!(n > 0);
}

#[test]
#[ignore]
fn texcoord_one_round_trips_on_a_stock_unorm_team_car() {
    let Some(root) = assets() else {
        eprintln!("SWOFTY_F1_ASSETS is not set; skipping");
        return;
    };
    let path = root.join("f1_2025_vehicle_package/teams/mclaren/wep/mclaren.erp");
    let n = texcoord_one_round_trips(&path);
    println!("mclaren.erp: {n} texcoord 1 elements round trip byte for byte");
    assert!(n > 0);
}
