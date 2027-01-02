//! The steering wheel LCD op on copies of the two stock archives that hold the LCD. The game folder is read only;
//! the written archives go to a temporary folder. Runs when `F1_25_DIR` names a game folder (or a folder of copies
//! with the same layout).

use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

use swofty_core::asset::{AssetOp, Origin, Root, Source};
use swofty_core::erp::ErpBuild;
use swofty_core::games::f1_25::display::{self, ERPS, Input};
use swofty_formats::erp::ErpFile;
use swofty_formats::hash::djb2;
use swofty_formats::pkg::{Node, Pkg, Val};
use swofty_formats::surface::Surface;

const SCENE: &str = "eaid://ui_package/art/osd/components/steering_lcd_display/lcd_display.idf";
const TEMPLATE: &str = "eaid://ui_package/templates/race_assets_f1.ui";
const ACST: &str = "eaid://ui_package/art/osd/components/steering_lcd_display/lcd_display.idf?context=animstringtable&file=0";
const COMP: &str = "eaid://ui_package/art/osd/components/steering_lcd_display/";

const LAYOUT: &str = r##"{"back":"#06070a","elements":[
    {"kind":"box","x":372,"y":116,"w":280,"h":300,"colour":"#14171f","round":12},
    {"kind":"value","value":"gear","x":372,"y":126,"w":280,"h":280,"colour":"#f4f6fa","align":"center"},
    {"kind":"value","value":"speed","x":372,"y":24,"w":280,"h":78,"colour":"#f4f6fa"},
    {"kind":"value","value":"laps","x":40,"y":200,"w":200,"h":40,"colour":"#f4f6fa"},
    {"kind":"value","value":"bias","x":40,"y":260,"w":200,"h":40},
    {"kind":"bar","value":"battery","x":40,"y":508,"w":944,"h":32,"colour":"#f4c542"}
],"extra":1}"##;

fn game() -> Option<PathBuf> {
    match std::env::var_os("F1_25_DIR") {
        Some(d) => Some(PathBuf::from(d)),
        None => {
            eprintln!("F1_25_DIR is not set; skipping");
            None
        }
    }
}

fn picture() -> Vec<u8> {
    let (w, h) = (1024u32, 576u32);
    let mut rgba = vec![0u8; (w * h * 4) as usize];
    for (i, p) in rgba.chunks_exact_mut(4).enumerate() {
        let (x, y) = ((i as u32) % w, (i as u32) / w);
        let inside = (372..652).contains(&x) && (116..416).contains(&y);
        let c = if inside {
            [0x14, 0x17, 0x1f]
        } else {
            [0x06, 0x07, 0x0a]
        };
        p.copy_from_slice(&[c[0], c[1], c[2], 255]);
    }
    let mut out = Vec::new();
    {
        let mut enc = png::Encoder::new(&mut out, w, h);
        enc.set_color(png::ColorType::Rgba);
        enc.set_depth(png::BitDepth::Eight);
        enc.write_header().unwrap().write_image_data(&rgba).unwrap();
    }
    out
}

fn names(n: &Node, out: &mut Vec<String>) {
    if let Some(name) = n
        .as_obj()
        .and_then(|o| o.get("name"))
        .and_then(Node::as_val)
        .and_then(Val::as_str)
    {
        out.push(name.to_owned());
    }
    if let Some(Node::Arr(a)) = n.as_obj().and_then(|o| o.get("children")) {
        for c in a.items.iter().filter(|c| c.as_obj().is_some()) {
            names(c, out);
        }
    }
}

fn scene_of(p: &Pkg) -> &Node {
    p.root
        .as_obj()
        .and_then(|o| o.get("scenelist"))
        .and_then(Node::as_arr)
        .and_then(|a| a.items.first())
        .and_then(Node::as_obj)
        .and_then(|o| o.get("scene"))
        .expect("a scene")
}

fn read_fragment0(path: &Path, resource: &str) -> Vec<u8> {
    let file = ErpFile::open(path).unwrap();
    let res = file.erp.find(resource).unwrap();
    let loaded = file.load(res).unwrap();
    loaded.fragments[0].data().unwrap().to_vec()
}

fn read_all(path: &Path, resource: &str) -> Vec<Vec<u8>> {
    let file = ErpFile::open(path).unwrap();
    let res = file.erp.find(resource).unwrap();
    let loaded = file.load(res).unwrap();
    loaded
        .fragments
        .iter()
        .map(|f| f.data().unwrap().to_vec())
        .collect()
}

fn hidden_texts(n: &Node) -> usize {
    let Some(arr) = n.as_arr() else { return 0 };
    let mut count = 0;
    let Some(props) = arr.items.first().and_then(Node::as_obj) else {
        return 0;
    };
    let ty = props
        .get("type")
        .and_then(Node::as_val)
        .and_then(Val::as_u32)
        .map(|t| t.to_le_bytes());
    if ty == Some(*b"UILB") {
        let hidden = props
            .get("visible")
            .and_then(Node::as_obj)
            .and_then(|o| o.get("value"))
            .and_then(Node::as_val)
            .is_some_and(|v| v.value == Val::bool(false).value);
        if hidden {
            count += 1;
        }
    }
    if let Some(kids) = arr.items.get(1).and_then(Node::as_arr) {
        for k in &kids.items {
            count += hidden_texts(k);
        }
    }
    count
}

fn children_of(n: &Node) -> Vec<&Node> {
    n.as_obj()
        .and_then(|o| o.get("children"))
        .and_then(Node::as_arr)
        .map(|a| a.items.iter().filter(|c| c.as_obj().is_some()).collect())
        .unwrap_or_default()
}

fn walk<'a>(n: &'a Node, out: &mut Vec<&'a Node>) {
    out.push(n);
    for c in children_of(n) {
        walk(c, out);
    }
}

fn name_of(n: &Node) -> String {
    n.as_obj()
        .and_then(|o| o.get("name"))
        .and_then(Node::as_val)
        .and_then(Val::as_str)
        .unwrap_or_default()
        .to_owned()
}

fn type_of(n: &Node) -> String {
    n.as_obj()
        .and_then(|o| o.get("typeName"))
        .and_then(Node::as_val)
        .and_then(Val::as_str)
        .unwrap_or_default()
        .to_owned()
}

#[test]
fn the_lcd_op_writes_both_archives_and_leaves_the_rest_alone() {
    let Some(game) = game() else {
        return;
    };
    let dir = std::env::temp_dir().join(format!("swofty-real-display-{}", std::process::id()));
    std::fs::remove_dir_all(&dir).ok();
    std::fs::create_dir_all(&dir).unwrap();
    let origin = Origin {
        addon: "test.display".into(),
        item: Some("display".into()),
    };
    let layout_src = Source::addon("display/layout.json");
    let picture_src = Source::addon("display/picture.png");
    let mut addon_files: BTreeMap<String, Vec<u8>> = BTreeMap::new();
    addon_files.insert("display/layout.json".into(), LAYOUT.as_bytes().to_vec());
    addon_files.insert("display/picture.png".into(), picture());
    addon_files.insert(
        "second/layout.json".into(),
        LAYOUT.replace("#06070a", "#101010").into_bytes(),
    );
    let load = |_: &Origin, s: &Source| -> swofty_core::Result<Vec<u8>> {
        Ok(addon_files.get(&s.path).cloned().expect("a test file"))
    };
    let base = |rel: &str| game.join(rel);
    let cache_root = dir.join("cache");
    let cache = |_: &str| cache_root.clone();
    let inputs = vec![Input {
        origin: origin.clone(),
        layout: layout_src,
        picture: Some(picture_src),
    }];
    let (ops, warnings) = display::ops(&inputs, &load, &base, &cache).unwrap();
    assert!(warnings.iter().any(|w| w.contains("bias")), "{warnings:?}");
    assert!(warnings.iter().any(|w| w.contains("extra")), "{warnings:?}");
    let second = Input {
        origin: Origin {
            addon: "test.second".into(),
            item: None,
        },
        layout: Source::addon("second/layout.json"),
        picture: None,
    };
    let (later, later_warnings) = display::ops(&[inputs[0].clone(), second], &load, &base, &cache).unwrap();
    assert!(
        later_warnings
            .iter()
            .any(|w| w.starts_with("test.display:") && w.contains("replaced")),
        "{later_warnings:?}"
    );
    assert!(!later.is_empty() && later.iter().all(|op| op.origin.addon == "test.second"));

    let mut b = ErpBuild::new(&base);
    for op in &ops {
        let AssetOp::Erp(e) = &op.op else { continue };
        b.apply(e, &|s: &Source| {
            assert_eq!(s.root, Root::Cache);
            Ok(s.resolve(&cache_root)?)
        })
        .unwrap();
    }
    let out = dir.join("out");
    let written = b.write(&out).unwrap();
    for erp in ERPS {
        let rel = erp;
        assert!(written.iter().any(|w| w == rel), "{rel} not written: {written:?}");
    }

    for erp in ERPS {
        let stock_path = game.join(erp);
        let out_path = out.join(erp);
        let stock_scene = Pkg::parse(&read_fragment0(&stock_path, SCENE)).unwrap();
        let grown = Pkg::parse(&read_fragment0(&out_path, SCENE)).unwrap();
        let mut stock_names = Vec::new();
        names(scene_of(&stock_scene), &mut stock_names);
        assert_eq!(stock_names.len(), 133, "the stock LCD has 133 nodes");
        let mut new_names = Vec::new();
        names(scene_of(&grown), &mut new_names);
        assert!(
            stock_names.iter().all(|n| new_names.contains(n)),
            "a stock node went"
        );
        assert_eq!(
            new_names.len(),
            133 + 1 + 4 + 1,
            "stock plus the group, four texts and one bar"
        );

        let mut all = Vec::new();
        walk(scene_of(&grown), &mut all);
        let root_children = children_of(scene_of(&grown)).len();
        assert!(root_children <= 64, "scene root holds {root_children} children");
        let group = all.iter().find(|n| name_of(n) == "cd_root").expect("the group");
        assert_eq!(
            children_of(group).len(),
            5,
            "gear, speed, the two laps texts and the bar"
        );
        for c in children_of(group) {
            let want = djb2(format!("cd_root.{}", name_of(c)));
            let got = c
                .as_obj()
                .and_then(|o| o.get("elementId"))
                .and_then(Node::as_val)
                .and_then(Val::as_u32)
                .unwrap();
            assert_eq!(got, want, "elementId of {}", name_of(c));
        }
        let lookup = grown
            .root
            .as_obj()
            .and_then(|o| o.get("scenelist"))
            .and_then(Node::as_arr)
            .and_then(|a| a.items.first())
            .and_then(Node::as_obj)
            .and_then(|o| o.get("nodeidlookup"))
            .and_then(Node::as_arr)
            .expect("nodeidlookup");
        let ids: Vec<u32> = lookup.items.iter().filter_map(|v| v.as_val()?.as_u32()).collect();
        for nm in &new_names {
            assert!(ids.contains(&djb2(nm)), "nodeidlookup misses {nm}");
        }
        for n in &all {
            if type_of(n) == "eNull" && name_of(n) != "bg_1" {
                let geoms = n.as_obj().and_then(|o| o.get("geoms")).and_then(Node::as_arr);
                assert!(
                    geoms.is_none_or(|g| g.items.is_empty()),
                    "{} keeps geometry",
                    name_of(n)
                );
            }
        }
        let bg = all.iter().find(|n| name_of(n) == "bg_1").unwrap();
        let mat = bg
            .as_obj()
            .and_then(|o| o.get("geoms"))
            .and_then(Node::as_arr)
            .and_then(|a| a.items.first())
            .and_then(Node::as_obj)
            .and_then(|o| o.get("materialid"))
            .and_then(Node::as_val)
            .and_then(Val::as_str)
            .unwrap();
        assert_eq!(mat, format!("{COMP}cd_lcd_picture.emb?context=default"));

        let tp = Pkg::parse(&read_fragment0(&out_path, TEMPLATE)).unwrap();
        let lcd = tp
            .root
            .as_obj()
            .and_then(|o| o.get("Templates"))
            .and_then(Node::as_arr)
            .and_then(|a| a.items.first())
            .expect("the LCD group");
        let group_name = lcd
            .as_arr()
            .and_then(|a| a.items.first())
            .and_then(Node::as_obj)
            .and_then(|o| o.get("name"))
            .and_then(Node::as_val)
            .and_then(Val::as_str);
        assert_eq!(group_name, Some("lcd_modern"));
        let kids = lcd
            .as_arr()
            .and_then(|a| a.items.get(1))
            .and_then(Node::as_arr)
            .unwrap();
        assert!(
            kids.items.len() <= 64,
            "lcd_modern holds {} children",
            kids.items.len()
        );
        let hidden = hidden_texts(lcd);
        assert!(hidden >= 10, "{hidden} stock texts hidden");

        let acst = Pkg::parse(&read_fragment0(&out_path, ACST)).unwrap();
        let strings: Vec<String> = acst
            .root
            .as_obj()
            .and_then(|o| o.get("strings"))
            .and_then(Node::as_arr)
            .unwrap()
            .items
            .iter()
            .filter_map(|v| v.as_val()?.as_str().map(str::to_owned))
            .collect();
        assert!(
            strings.contains(&"tcd_b5".to_owned()),
            "the string table names the bar"
        );

        let pic_head = read_all(
            &out_path,
            "eaid://ui_package/art/osd/textures/steering_lcd_display/cd_lcd_picture.tif.image",
        );
        let header = Surface::parse_header(&pic_head[0]).unwrap();
        assert_eq!((header.1, header.2), (1024, 576));
        assert_eq!(header.0, 70, "BC7 sRGB");

        let stock_file = ErpFile::open(&stock_path).unwrap();
        let written_file = ErpFile::open(&out_path).unwrap();
        let changed = [SCENE, TEMPLATE, ACST];
        for r in &stock_file.erp.resources {
            if changed.contains(&r.name.as_str()) {
                continue;
            }
            let w = written_file.erp.find(&r.name).unwrap();
            assert_eq!(w.hash, r.hash, "{} changed", r.name);
        }
    }
    std::fs::remove_dir_all(&dir).ok();
}

#[test]
fn both_archives_hold_the_same_stock_screen() {
    let Some(game) = game() else { return };
    for resource in [SCENE, TEMPLATE, ACST] {
        let [a, b] = ERPS.map(|erp| read_all(&game.join(erp), resource));
        assert!(a == b, "{resource} differs between the two archives");
    }
}

/// The ops of a layout and a picture, or why it is refused.
fn ops_of(game: &Path, tag: &str, layout: &[u8], picture: &[u8]) -> Result<usize, String> {
    let dir = std::env::temp_dir().join(format!("swofty-display-{tag}-{}", std::process::id()));
    let input = Input {
        origin: Origin {
            addon: "test.display".into(),
            item: None,
        },
        layout: Source::addon("layout"),
        picture: Some(Source::addon("picture")),
    };
    let load = |_: &Origin, s: &Source| match s.path.as_str() {
        "layout" => Ok(layout.to_vec()),
        _ => Ok(picture.to_vec()),
    };
    let made = display::ops(&[input], &load, &|rel: &str| game.join(rel), &|_: &str| {
        dir.clone()
    });
    std::fs::remove_dir_all(&dir).ok();
    made.map(|(ops, _)| ops.len()).map_err(|e| e.to_string())
}

#[test]
fn the_most_live_values_an_editor_screen_holds_are_built() {
    let Some(game) = game() else { return };
    let layout = |n: usize| {
        let gear = r#"{"kind":"value","value":"gear","x":0,"y":0,"w":40,"h":40}"#;
        format!(r#"{{"elements":[{}]}}"#, vec![gear; n].join(","))
    };
    let most = (1..=64)
        .rev()
        .find(|&n| ops_of(&game, "most", layout(n).as_bytes(), &picture()).is_ok());
    println!("a screen holds {most:?} live values");
    assert!(most >= Some(40), "{most:?}");
}

/// What the editor made, `display.json` and `display.png` in the folder `SWOFTY_DISPLAY_DIR`.
#[test]
fn an_exported_screen_is_built() {
    let (Some(game), Some(dir)) = (game(), std::env::var_os("SWOFTY_DISPLAY_DIR")) else {
        return;
    };
    let read = |name: &str| std::fs::read(Path::new(&dir).join(name)).unwrap();
    let ops = ops_of(&game, "exported", &read("display.json"), &read("display.png"));
    assert!(ops.as_ref().is_ok_and(|n| *n > 8), "{ops:?}");
}
