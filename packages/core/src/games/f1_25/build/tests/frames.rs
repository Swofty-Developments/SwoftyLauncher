use swofty_formats::erp::{Erp, ErpFile, Fragment, HEADER_LEN, MAGIC, Resource, STORED, ZSTD};

use super::*;
use crate::build::frames::{fit_frames, in_track};

/// A zstd frame of one raw block with an 8 MiB window and no content size.
fn wide_frame(data: &[u8]) -> Vec<u8> {
    let block = (data.len() as u32) << 3 | 1;
    let mut raw = vec![0x28, 0xb5, 0x2f, 0xfd, 0, 0x68];
    raw.extend_from_slice(&block.to_le_bytes()[..3]);
    raw.extend_from_slice(data);
    raw
}

fn archive(fragment: Fragment) -> Vec<u8> {
    let mut header = [0u8; HEADER_LEN];
    header[..4].copy_from_slice(MAGIC);
    header[4..8].copy_from_slice(&4u32.to_le_bytes());
    let mut erp = Erp {
        header,
        version: 4,
        resources: vec![Resource {
            name: "eaid://track/mesh".into(),
            kind: [0; 16],
            unk: vec![0; 6],
            fragments: vec![fragment],
            hash: [0; 16],
        }],
    };
    erp.to_bytes().unwrap()
}

#[test]
fn wide_frames_are_packed_again_once_and_the_addon_file_stays() {
    let root = std::env::temp_dir().join(format!("swofty-frames-{}", std::process::id()));
    let addon = root.join("addon");
    std::fs::create_dir_all(&addon).unwrap();
    let data = b"track mesh ".repeat(900);
    let wide = archive(Fragment::new(
        *b"mesh",
        data.len() as u64,
        0,
        ZSTD,
        wide_frame(&data),
    ));
    let plain = archive(Fragment::new(*b"mesh", 3, 0, STORED, b"abc".to_vec()));
    let write = |name: &str, bytes: &[u8]| {
        let path = addon.join(name);
        std::fs::write(&path, bytes).unwrap();
        path
    };
    let track = write("track.erp", &wide);
    let car = write("car.erp", &plain);
    let broken = write("broken.erp", b"no archive");
    let mips = write("a.mipmaps", b"mips");
    let cache = root.join("archives");
    let build = |n: usize| {
        let mut built = Built {
            overlay: root.join(format!("build{n}")),
            ..Built::default()
        };
        built.plan.added.insert("tracks/ring.ERP".into(), track.clone());
        built
            .plan
            .added
            .insert("tracks/broken.erp".into(), broken.clone());
        built.plan.added.insert("tracks/a.mipmaps".into(), mips.clone());
        built.plan.data.insert("cars/car.erp".into(), car.clone());
        let owner = |_: &str, src: &Path| (src == track).then(|| "mod.ring".to_owned());
        fit_frames(&mut built, &cache, &owner, &|| Ok(())).unwrap();
        built
    };
    let first = build(1);
    let placed = &first.plan.added["tracks/ring.ERP"];
    assert!(placed.starts_with(&first.overlay), "{}", placed.display());
    let file = ErpFile::open(placed).unwrap();
    let res = file.load(&file.erp.resources[0]).unwrap();
    assert_eq!(res.fragments[0].data().unwrap(), data);
    assert_ne!(res.fragments[0].raw().unwrap(), wide_frame(&data));
    assert_eq!(std::fs::read(&track).unwrap(), wide);
    assert_eq!(first.plan.added["tracks/broken.erp"], broken);
    assert_eq!(first.plan.added["tracks/a.mipmaps"], mips);
    assert_eq!(first.plan.data["cars/car.erp"], car);
    let told = "frames: mod.ring: tracks/ring.ERP: 1 zstd frame(s) packed again";
    assert!(first.lines.iter().any(|l| l == told), "{:?}", first.lines);
    assert!(
        first
            .lines
            .iter()
            .any(|l| l.starts_with("frames: tracks/broken.erp: left as it is: ")),
        "{:?}",
        first.lines
    );

    let second = build(2);
    assert_eq!(first.lines, second.lines);
    let again = &second.plan.added["tracks/ring.ERP"];
    assert_eq!(std::fs::read(again).unwrap(), std::fs::read(placed).unwrap());
    #[cfg(unix)]
    {
        use std::os::unix::fs::MetadataExt;
        let ino = |p: &Path| std::fs::metadata(p).unwrap().ino();
        assert_eq!(ino(again), ino(placed), "the second build links the kept archive");
    }
    std::fs::remove_dir_all(&root).ok();
}

#[test]
fn a_cancelled_build_stops_before_the_next_archive() {
    let mut built = Built::default();
    built.plan.data.insert("a.erp".into(), "a.erp".into());
    let stop = || Err(Error::Other("stopped".into()));
    assert!(fit_frames(&mut built, Path::new("nowhere"), &|_, _| None, &stop).is_err());
}

#[test]
fn a_game_file_belongs_to_the_track_its_name_or_folder_carries() {
    assert!(in_track(
        "2025_asset_groups/tracks/sepang/wep/Sepang.erp",
        "sepang"
    ));
    assert!(in_track("a/ring.common.erp", "ring"));
    assert!(!in_track("a/ringer/wep/ringer.erp", "ring"));
}
