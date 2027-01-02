use std::path::{Path, PathBuf};

use sha2::{Digest, Sha256};
use swofty_addon::asset::{Origin, Source};

use super::*;

const LAYOUT_V1: &str = r##"{"back":"#06070a","elements":[
    {"kind":"box","x":372,"y":116,"w":280,"h":300,"colour":"#14171f","round":12},
    {"kind":"value","value":"gear","x":372,"y":126,"w":280,"h":280,"colour":"#f4f6fa"},
    {"kind":"value","value":"speed","x":40,"y":60,"w":200,"h":40,"colour":"#f4f6fa","align":"left"},
    {"kind":"value","value":"laps","x":760,"y":60,"w":200,"h":40,"colour":"#f4f6fa"},
    {"kind":"bar","value":"battery","x":40,"y":508,"w":944,"h":32,"colour":"#f4c542"}
]}"##;

const GOLDEN_V1: &str = "e5125fefd7a60b20dc82dc853bd6b97ef8ac8b2191aad36a93c0eacdef5ae6c2";

fn png(rgba: [u8; 4]) -> Vec<u8> {
    let mut out = Vec::new();
    {
        let mut enc = png::Encoder::new(&mut out, 1024, 576);
        enc.set_color(png::ColorType::Rgba);
        enc.set_depth(png::BitDepth::Eight);
        let mut w = enc.write_header().unwrap();
        let data: Vec<u8> = (0..1024 * 576).flat_map(|_| rgba).collect();
        w.write_image_data(&data).unwrap();
    }
    out
}

fn origin() -> Origin {
    Origin {
        addon: "display-test".to_owned(),
        item: None,
    }
}

fn digest_of(game: &Path, cache: &Path, layout: &str, picture: Option<Vec<u8>>) -> (String, Vec<String>) {
    let origin = origin();
    let inputs = [Input {
        origin: origin.clone(),
        layout: Source::addon("layout.json"),
        pictures: None,
        picture: picture.as_ref().map(|_| Source::addon("picture.png")),
    }];
    let load = |_: &Origin, s: &Source| -> Result<Vec<u8>> {
        match s.path.as_str() {
            "layout.json" => Ok(layout.as_bytes().to_vec()),
            "picture.png" => Ok(picture.clone().unwrap_or_default()),
            other => Err(Error::Other(format!("unknown source {other}"))),
        }
    };
    let base = |rel: &str| game.join(rel);
    let cache_of = |_: &str| cache.to_path_buf();
    let (ops, warnings) = ops(&inputs, &load, &base, &cache_of).unwrap();
    let mut hash = Sha256::new();
    hash.update(format!("{ops:?}").as_bytes());
    hash.update(format!("{warnings:?}").as_bytes());
    let dir = cache.join(CACHE);
    let mut names: Vec<String> = std::fs::read_dir(&dir)
        .unwrap()
        .map(|e| e.unwrap().file_name().to_string_lossy().into_owned())
        .collect();
    names.sort();
    for name in &names {
        hash.update(name.as_bytes());
        hash.update(std::fs::read(dir.join(name)).unwrap());
    }
    let digest = hash.finalize().iter().map(|b| format!("{b:02x}")).collect();
    (digest, warnings)
}

#[test]
#[ignore]
fn version_one_writes_the_same_bytes() {
    let Ok(game) = std::env::var("SWOFTY_REAL_GAME") else {
        panic!("set SWOFTY_REAL_GAME to the F1 25 folder");
    };
    let cache = std::env::temp_dir().join(format!("display-v1-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&cache);
    let (digest, _) = digest_of(
        &PathBuf::from(game),
        &cache,
        LAYOUT_V1,
        Some(png([6, 7, 10, 255])),
    );
    let _ = std::fs::remove_dir_all(&cache);
    assert_eq!(digest, GOLDEN_V1, "version 1 output changed; digest is {digest}");
}
