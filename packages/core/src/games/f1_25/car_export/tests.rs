use std::path::PathBuf;

use swofty_formats::erp::{Fragment, Resource};
use swofty_formats::texture::{Codec, SideFile, SideLevel};

use super::archive::Loaded;
use super::model::{Placing, material, split};
use super::sheets::{SHEETS, picture, write_png};
use super::stamp::{FORMAT, Stamp};
use super::teams::Car;
use super::wing;

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("car-export-{name}-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&dir);
    std::fs::create_dir_all(&dir).unwrap();
    dir
}

fn resource(name: &str, kind: &str, frags: Vec<Vec<u8>>) -> Resource {
    let mut k = [0u8; 16];
    k[..kind.len()].copy_from_slice(kind.as_bytes());
    Resource {
        name: name.to_owned(),
        kind: k,
        unk: Vec::new(),
        fragments: frags
            .into_iter()
            .map(|raw| Fragment::new(*b"DATA", raw.len() as u64, 0, 0, raw))
            .collect(),
        hash: [0; 16],
    }
}

#[test]
fn material_names_follow_the_editor() {
    assert_eq!(material("swofty_fe_paint_01"), "body");
    assert_eq!(material("swofty_fe_paint_02"), "generic");
    assert_eq!(material("swofty_fe_sw_rim_3"), "wheel");
    assert_eq!(material("swofty_fe_sw_carbon_1"), "carbon_tile_1");
    assert_eq!(material("swofty_fe_light"), "rear light");
    assert_eq!(material("swofty_fe_glass"), "generic");
    assert_eq!(material("swofty_fe_other_thing"), "generic");
    assert_eq!(material("body_mat"), "body_mat");
}

#[test]
fn placing_maps_points_and_normalises_directions() {
    let place = Placing {
        origin: [1.0, 2.0, 3.0],
        axes: [[0.0, 2.0, 0.0], [-1.0, 0.0, 0.0], [0.0, 0.0, 1.0]],
    };
    assert_eq!(place.point([1.0, 0.0, 0.0]), [1.0, 4.0, 3.0]);
    assert_eq!(place.point([0.0, 1.0, 2.0]), [0.0, 2.0, 5.0]);
    let n = place.direction([0.0, 3.0, 0.0]);
    assert!(
        (n[0] + 1.0).abs() < 1e-6 && n[1].abs() < 1e-6 && n[2].abs() < 1e-6,
        "{n:?}"
    );
}

#[test]
fn split_groups_triangles_by_the_bone_of_their_first_vertex() {
    let bones = [0u16, 1, 0, 1, 1, 1];
    let tris = [[0, 1, 2], [3, 4, 5], [2, 1, 0], [5, 3, 4]];
    let shares = split(&tris, |v| bones[v as usize]);
    assert_eq!(shares.len(), 2);
    assert_eq!(shares[0].bone, 0);
    assert_eq!(shares[0].verts, vec![0, 1, 2]);
    assert_eq!(shares[0].idx, vec![0, 1, 2, 2, 1, 0]);
    assert_eq!(shares[1].bone, 1);
    assert_eq!(shares[1].verts, vec![3, 4, 5]);
    assert_eq!(shares[1].idx, vec![0, 1, 2, 2, 0, 1]);
}

#[test]
fn sheets_take_their_surfaces_and_skip_the_wheel_decal() {
    let by = |key: &str| SHEETS.iter().find(|s| s.key == key).unwrap();
    assert!(by("paint_d").takes("swofty_x_paint_01_d.tif.image"));
    assert!(!by("paint_d").takes("swofty_x_paint_02_n.tif.image"));
    assert!(by("decal_da").takes("ferrari_decal_da.tif.image"));
    assert!(!by("decal_da").takes("ferrari_wheel_decal_da.tif.image"));
    assert!(by("wheel_d").takes("ferrari_wheel_d.tif.image"));
    assert!(!by("wheel_d").takes("ferrari_steering_wheel_d.tif.image"));
    assert!(by("details_s").takes("ferrari_details_s.tif.image"));
}

#[test]
fn a_loose_mip_level_is_taken_at_its_larger_size() {
    let root = scratch("mips");
    std::fs::write(root.join("level.mipmaps"), vec![0u8; 8192]).unwrap();
    let side = SideFile {
        path: "level.mipmaps".to_owned(),
        levels: vec![SideLevel {
            compression: 0,
            offset: 0,
            packed: 8192,
            size: 8192,
        }],
    };
    let wrong = SideFile {
        path: side.path.clone(),
        levels: vec![SideLevel {
            compression: 0,
            offset: 0,
            packed: 4,
            size: 4,
        }],
    };
    assert!(super::sheets::find_level(&wrong, &root, Codec::Bc1, 64, 64).is_none());
    let (w, h, raw) = super::sheets::find_level(&side, &root, Codec::Bc1, 64, 64).expect("the level");
    assert_eq!((w, h, raw.len()), (128, 128, 8192));
}

#[test]
fn a_bc1_surface_decodes_to_a_png_of_its_header_size() {
    let root = scratch("png");
    let mut head = vec![0u8; 32];
    head[8..12].copy_from_slice(&54u32.to_le_bytes());
    head[12..16].copy_from_slice(&4u32.to_le_bytes());
    head[16..20].copy_from_slice(&4u32.to_le_bytes());
    let block = vec![0xff, 0xff, 0, 0, 0, 0, 0, 0];
    let surface = resource("p.image", "GfxSurfaceRes", vec![head, block]);
    let image = picture(&surface, &root).unwrap().expect("a picture");
    assert_eq!((image.width, image.height), (4, 4));
    assert!(
        image.rgba.chunks(4).all(|p| p == [255, 255, 255, 255]),
        "{:?}",
        &image.rgba[..8]
    );
    let out = root.join("p.png");
    write_png(&out, &image).unwrap();
    let decoder = png::Decoder::new(std::io::BufReader::new(std::fs::File::open(&out).unwrap()));
    let mut reader = decoder.read_info().unwrap();
    let mut buf = vec![0; reader.output_buffer_size().unwrap()];
    let info = reader.next_frame(&mut buf).unwrap();
    assert_eq!((info.width, info.height), (4, 4));
    assert_eq!(&buf[..4], &[255, 255, 255, 255]);
}

#[test]
fn the_wing_needs_all_three_values() {
    let text = b"junk\0DRSRotationAngleRadians\0value\03.857\0DRSRotationJointAngleRatio\0value\01.57\0DRSOpenCloseSpeed\0value\05.0\0";
    let archive = Loaded {
        resources: vec![resource("car.vtf", "VTF", vec![text.to_vec()])],
    };
    let w = wing::of(&archive).expect("all three");
    assert_eq!((w.angle, w.ratio, w.speed), (3.857, 1.57, 5.0));
    let short = b"DRSRotationAngleRadians\0value\01.0\0";
    let archive = Loaded {
        resources: vec![resource("car.vtf", "VTF", vec![short.to_vec()])],
    };
    assert!(wing::of(&archive).is_none());
    let none = Loaded {
        resources: vec![resource("car.x", "Other", vec![text.to_vec()])],
    };
    assert!(wing::of(&none).is_none());
}

#[test]
fn the_stamp_keeps_folders_for_the_same_game_and_format_only() {
    let out = scratch("stamp");
    assert!(Stamp::read(&out, "game-1").done.is_empty());
    let stamp = Stamp {
        format: FORMAT,
        game: "game-1".into(),
        done: vec!["ferrari26".into()],
    };
    stamp.write(&out).unwrap();
    assert_eq!(Stamp::read(&out, "game-1"), stamp);
    assert!(Stamp::read(&out, "game-2").done.is_empty());
    std::fs::write(
        out.join("stamp.json"),
        br#"{"format":0,"game":"game-1","done":["x"]}"#,
    )
    .unwrap();
    assert!(Stamp::read(&out, "game-1").done.is_empty());
}

#[test]
fn a_car_id_is_its_team_and_season() {
    let car = Car {
        season: 2026,
        team: "gm_cadillac".into(),
        erp: PathBuf::from("x"),
    };
    assert_eq!(car.id(), "gm_cadillac26");
    let old = Car {
        season: 2025,
        team: "williams".into(),
        erp: PathBuf::from("x"),
    };
    assert_eq!(old.id(), "williams25");
}

/// A TrueType table directory with the given (tag, offset, length) tables, padded to `len` bytes.
fn sfnt_bytes(tables: &[(&[u8; 4], u32, u32)], len: usize) -> Vec<u8> {
    let mut f = vec![0, 1, 0, 0];
    f.extend_from_slice(&(tables.len() as u16).to_be_bytes());
    f.extend_from_slice(&[0; 6]);
    for (tag, offset, size) in tables {
        f.extend_from_slice(*tag);
        f.extend_from_slice(&0u32.to_be_bytes());
        f.extend_from_slice(&offset.to_be_bytes());
        f.extend_from_slice(&size.to_be_bytes());
    }
    f.resize(len, 0);
    f
}

#[test]
fn a_font_is_the_table_directory_that_fits_its_data() {
    let len = 12 + 4 * 16 + 8;
    let tables = [
        (b"cmap", 0, 0),
        (b"glyf", 0, 0),
        (b"head", 0, 0),
        (b"name", 76, 8),
    ];
    let font = sfnt_bytes(&tables, len);
    let mut data = vec![0xAA; 3];
    data.extend_from_slice(&(len as u32).to_le_bytes());
    let at = data.len();
    data.extend_from_slice(&font);
    let found = super::fonts::sfnt(&data).expect("the font");
    assert_eq!(found, &font[..]);
    assert_eq!(data[at..at + 4], found[..4]);
    let broken: Vec<_> = tables
        .iter()
        .enumerate()
        .map(|(i, t)| if i == 3 { (t.0, 1000, t.2) } else { *t })
        .collect();
    let mut bad = vec![0xAA; 3];
    bad.extend_from_slice(&(len as u32).to_le_bytes());
    bad.extend_from_slice(&sfnt_bytes(&broken, len));
    assert!(super::fonts::sfnt(&bad).is_none());
    assert!(super::fonts::sfnt(&[0; 20]).is_none());
}

#[test]
fn a_failed_folder_is_reported_and_the_rest_go_on() {
    use super::run::{Event, stock};
    let root = scratch("failed-folder");
    let game = root.join("game");
    std::fs::create_dir_all(&game).expect("a game folder");
    std::fs::write(game.join("F1_25.exe"), b"not the game").expect("an exe");
    let out = root.join("out");
    let mut events = Vec::new();
    stock(&game, &out, |e| events.push(e)).expect("the run itself does not fail");
    let failed: Vec<String> = events
        .iter()
        .filter_map(|e| match e {
            Event::Failed { id, .. } => Some(id.clone()),
            _ => None,
        })
        .collect();
    for id in ["fonts", "tyres25", "driver/suit", "driver/crew", "kits/myteam"] {
        assert!(
            failed.iter().any(|f| f == id),
            "{id} not reported as failed: {failed:?}"
        );
    }
    assert!(
        events.iter().all(|e| !matches!(e, Event::Ready { .. })),
        "nothing should be ready from an empty game"
    );
    assert_eq!(
        events.last(),
        Some(&Event::Finished { failed: failed.len() }),
        "the run ends with the count of failures"
    );
    assert!(!out.join("fonts").exists(), "a failed folder is not left behind");
    assert!(!out.join("driver").join("suit").exists());
    let _ = std::fs::remove_dir_all(&root);
}

#[test]
fn a_team_folder_is_a_season_and_a_key_that_is_not_feeder_series() {
    use super::kits::{Team, parse_team as parse_team_name};
    assert_eq!(
        parse_team_name("2026-ferrari"),
        Some(Team {
            dir: "2026-ferrari".into(),
            key: "ferrari".into(),
            season: 2026
        })
    );
    assert_eq!(parse_team_name("2025-f2-prema"), None);
    assert_eq!(parse_team_name("2024-ferrari"), None);
    assert_eq!(parse_team_name("2025-Ferrari"), None);
    assert_eq!(parse_team_name("2025-"), None);
    assert_eq!(
        parse_team_name("2025-ferrarimonza").map(|t| t.folder()),
        Some("ferrarimonza25".to_owned())
    );
}

#[test]
fn a_resource_name_is_its_base_without_folder_query_or_suffix() {
    use super::index::base;
    assert_eq!(
        base("eaid://character_package/team_livery/2026-ferrari/textures/2026-ferrari_boots_d.tif.image"),
        "2026-ferrari_boots_d"
    );
    assert_eq!(base("x/y_visor_d.tif.image?lod=1"), "y_visor_d");
}

/// The whole stock export of the game at `SWOFTY_F1_GAME`, into `SWOFTY_CAR_OUT` or a scratch folder. Runs only when
/// both are set, as the repo's other real-game tests do.
#[test]
#[ignore]
fn stock_export_of_the_real_game() {
    let Some(game) = std::env::var_os("SWOFTY_F1_GAME") else {
        eprintln!("SWOFTY_F1_GAME is not set; skipping");
        return;
    };
    let out = std::env::var_os("SWOFTY_CAR_OUT")
        .map(PathBuf::from)
        .unwrap_or_else(|| scratch("real"));
    let mut ready = Vec::new();
    let mut failed = Vec::new();
    super::stock(std::path::Path::new(&game), &out, |event| match event {
        super::Event::Ready { id, .. } => ready.push(id),
        super::Event::Failed { id, error } => failed.push(format!("{id}: {error}")),
        super::Event::Finished { .. } => {}
    })
    .unwrap();
    assert!(failed.is_empty(), "{failed:?}");
    for id in ["fonts", "tyres25", "ferrari26", "ferrari25"] {
        assert!(ready.iter().any(|r| r == id), "{id} is not ready: {ready:?}");
        assert!(out.join(id).is_dir(), "{id} is not in {}", out.display());
    }
}
