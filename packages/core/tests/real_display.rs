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
        .and_then(Val::as_short_name)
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
        pictures: None,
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
        pictures: None,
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
        let nulls = all.iter().filter(|n| type_of(n) == "eNull").count();
        assert!(nulls >= 99, "{nulls} boxes found, the stock screen has 99");
        for n in &all {
            if type_of(n) == "eNull" && name_of(n) != "bg_1" && !name_of(n).starts_with("tcd_") {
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
        let stock_template = Pkg::parse(&read_fragment0(&stock_path, TEMPLATE)).unwrap();
        let stock_lcd = stock_template
            .root
            .as_obj()
            .and_then(|o| o.get("Templates"))
            .and_then(Node::as_arr)
            .and_then(|a| a.items.first())
            .expect("the stock LCD group");
        let before = hidden_texts(stock_lcd);
        assert!(
            hidden >= before + 10,
            "{hidden} texts hidden, {before} of them by the game"
        );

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

        // The game puts the clip's rotation on the bar, so it has to be the one that faces the camera.
        let clip = read_all(
            &out_path,
            "eaid://ui_package/art/osd/components/steering_lcd_display/lcd_display.idf/tcd_b5?context=animation",
        );
        let turned: Vec<f32> = clip[1][64..80]
            .chunks_exact(4)
            .map(|b| f32::from_le_bytes([b[0], b[1], b[2], b[3]]))
            .collect();
        let half = std::f32::consts::FRAC_1_SQRT_2;
        assert!(
            (turned[0].abs() - half).abs() < 1e-3
                && (turned[3].abs() - half).abs() < 1e-3
                && turned[0].signum() == turned[3].signum(),
            "the bar is turned {turned:?}"
        );

        let pic_head = read_all(
            &out_path,
            "eaid://ui_package/art/osd/textures/steering_lcd_display/cd_lcd_picture.tif.image",
        );
        let header = Surface::parse_header(&pic_head[0]).unwrap();
        assert_eq!((header.1, header.2), (1192, 676));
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
        pictures: None,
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

/// A 1024 x 576 PNG of one colour, the picture of a page in the version 2 tests.
fn solid_png(rgba: [u8; 4]) -> Vec<u8> {
    let data: Vec<u8> = (0..1024 * 576).flat_map(|_| rgba).collect();
    let mut out = Vec::new();
    {
        let mut enc = png::Encoder::new(&mut out, 1024, 576);
        enc.set_color(png::ColorType::Rgba);
        enc.set_depth(png::BitDepth::Eight);
        enc.write_header().unwrap().write_image_data(&data).unwrap();
    }
    out
}

/// The archives of one version 2 build, read back from the written files.
struct Written {
    scene: Pkg,
    template: Pkg,
    warnings: Vec<String>,
    out: PathBuf,
}

/// Builds a version 2 layout with its named pictures against the game's stock archives, writes the archives and
/// reads the scene and template back from them. Or the build's refusal.
fn build_v2(game: &Path, tag: &str, layout: &str, pictures: &[(&str, [u8; 4])]) -> Result<Written, String> {
    let dir = std::env::temp_dir().join(format!("swofty-display-v2-{tag}-{}", std::process::id()));
    std::fs::remove_dir_all(&dir).ok();
    std::fs::create_dir_all(&dir).unwrap();
    let origin = Origin {
        addon: "test.pages".into(),
        item: None,
    };
    let mut files: BTreeMap<String, Vec<u8>> = BTreeMap::new();
    files.insert("display/layout.json".into(), layout.as_bytes().to_vec());
    let mut named = BTreeMap::new();
    for (name, rgba) in pictures {
        files.insert(format!("display/{name}"), solid_png(*rgba));
        named.insert((*name).to_owned(), Source::addon(format!("display/{name}")));
    }
    let input = Input {
        origin,
        layout: Source::addon("display/layout.json"),
        picture: None,
        pictures: Some(named),
    };
    let load = |_: &Origin, s: &Source| -> swofty_core::Result<Vec<u8>> {
        Ok(files.get(&s.path).cloned().expect("a test file"))
    };
    let base = |rel: &str| game.join(rel);
    let cache_root = dir.join("cache");
    let cache = |_: &str| cache_root.clone();
    let (ops, warnings) = display::ops(&[input], &load, &base, &cache).map_err(|e| e.to_string())?;
    let mut b = ErpBuild::new(&base);
    for op in &ops {
        let AssetOp::Erp(e) = &op.op else { continue };
        b.apply(e, &|s: &Source| Ok(s.resolve(&cache_root)?))
            .map_err(|e| e.to_string())?;
    }
    let out = dir.join("out");
    b.write(&out).map_err(|e| e.to_string())?;
    let erp = out.join(ERPS[0]);
    Ok(Written {
        scene: Pkg::parse(&read_fragment0(&erp, SCENE)).unwrap(),
        template: Pkg::parse(&read_fragment0(&erp, TEMPLATE)).unwrap(),
        warnings,
        out: dir,
    })
}

fn as_bool(v: &Val) -> Option<bool> {
    match &v.value {
        swofty_formats::pkg::Value::Raw(b) if v.ty == *b"bool" => Some(*b.first()? != 0),
        _ => None,
    }
}

/// The props object of a template node: a node is an array whose first item holds its props.
fn props_of(n: &Node) -> Option<&swofty_formats::pkg::Obj> {
    n.as_arr()?.items.first()?.as_obj()
}

fn widget_name(n: &Node) -> String {
    props_of(n)
        .and_then(|o| o.get("name"))
        .and_then(Node::as_val)
        .and_then(Val::as_str)
        .unwrap_or_default()
        .to_owned()
}

/// A template node's children: the second item of the node array.
fn widget_children(n: &Node) -> Vec<&Node> {
    n.as_arr()
        .and_then(|a| a.items.get(1))
        .and_then(Node::as_arr)
        .map(|a| a.items.iter().filter(|c| c.as_arr().is_some()).collect())
        .unwrap_or_default()
}

fn widget_walk<'a>(n: &'a Node, out: &mut Vec<&'a Node>) {
    out.push(n);
    for c in widget_children(n) {
        widget_walk(c, out);
    }
}

/// A widget's `visible` binding: its default and its leaf.
fn visible_of(w: &Node) -> Option<(bool, Option<String>)> {
    let o = props_of(w)?.get("visible")?.as_obj()?;
    let default = as_bool(o.get("value")?.as_val()?)?;
    let db = o
        .get("dbentry")
        .and_then(Node::as_val)
        .and_then(Val::as_str)
        .map(str::to_owned);
    Some((default, db))
}

/// A widget's text leaf, when it has a text binding.
fn text_leaf_of(w: &Node) -> Option<String> {
    let o = props_of(w)?.get("text")?.as_obj()?;
    o.get("dbentry")
        .and_then(Node::as_val)
        .and_then(Val::as_str)
        .map(str::to_owned)
}

/// The scene names each widget attaches to with their node ids, from the layout groups of the node.
fn attached_of(w: &Node) -> Vec<(String, u32)> {
    let Some(groups) = w.as_arr().and_then(|a| a.items.get(4)).and_then(Node::as_arr) else {
        return Vec::new();
    };
    groups
        .items
        .iter()
        .filter_map(|g| g.as_arr())
        .flat_map(|g| g.items.iter())
        .filter_map(|b| {
            let o = b.as_obj()?;
            let name = o.get("debugName")?.as_val()?.as_str()?.to_owned();
            let id = o.get("nodeId")?.as_val()?.as_u32()?;
            Some((name, id))
        })
        .collect()
}

fn lcd_group(template: &Pkg) -> &Node {
    template
        .root
        .as_obj()
        .and_then(|o| o.get("Templates"))
        .and_then(Node::as_arr)
        .and_then(|a| a.items.first())
        .expect("the LCD template")
}

fn find_widget<'a>(nodes: &[&'a Node], name: &str) -> &'a Node {
    nodes
        .iter()
        .copied()
        .find(|n| widget_name(n) == name)
        .unwrap_or_else(|| panic!("no widget {name}"))
}

fn scene_children(scene: &Pkg) -> Vec<&Node> {
    children_of(scene_of(scene))
}

fn scene_name_set(scene: &Pkg) -> Vec<String> {
    let mut all = Vec::new();
    walk(scene_of(scene), &mut all);
    all.iter().map(|n| name_of(n)).collect()
}

/// The version 2 widgets (named `cd_*`) attach only to scene elements, with the djb2 of their names as node ids. The stock
/// template's own widgets are left out: one of them attaches to `pit_light_2`, which the stock scene does not hold.
fn check_bindings(w: &Written) {
    let scene = scene_name_set(&w.scene);
    let mut all = Vec::new();
    for top in widget_children(lcd_group(&w.template)) {
        if widget_name(top).starts_with("cd_") {
            widget_walk(top, &mut all);
        }
    }
    for widget in &all {
        for (name, id) in attached_of(widget) {
            assert!(scene.contains(&name), "{name} is attached but not in the scene");
            assert_eq!(id, djb2(&name), "{name} has the wrong node id");
        }
    }
    assert!(!all.is_empty(), "no version 2 widgets in the template");
}

fn page_layout(gear: &str, picture: &str) -> String {
    format!(
        r#"{{"picture":"{picture}","elements":[
            {{"kind":"value","value":"{gear}","x":372,"y":126,"w":280,"h":280}},
            {{"kind":"value","value":"bias","x":40,"y":200,"w":200,"h":40}},
            {{"kind":"bar","value":"battery","x":40,"y":508,"w":944,"h":32}}]}}"#
    )
}

#[test]
fn version_two_with_one_screen_reads_back_with_its_page_bound() {
    let Some(game) = game() else { return };
    let layout = format!(
        r#"{{"version":2,"screens":[{}]}}"#,
        page_layout("gear", "page-0.png")
    );
    let w = build_v2(&game, "one", &layout, &[("page-0.png", [6, 7, 10, 255])]).unwrap();
    assert!(w.warnings.is_empty(), "{:?}", w.warnings);
    let lcd = widget_children(lcd_group(&w.template));
    assert_eq!(lcd.len(), 16, "the 15 stock children and the page");
    let page = find_widget(&lcd, "cd_p00");
    assert_eq!(
        visible_of(page),
        Some((true, Some("#view_model_data.hud_cardes_p00".to_owned())))
    );
    let mut under = Vec::new();
    widget_walk(page, &mut under);
    let leaves: Vec<Option<String>> = under.iter().map(|n| text_leaf_of(n)).collect();
    assert!(leaves.contains(&Some("#view_model_data.hud_cardes_v_bias".to_owned())));
    assert!(leaves.contains(&Some("current_gear".to_owned())));
    assert!(
        lcd.iter()
            .all(|n| widget_name(n) != "cd_alert" && widget_name(n) != "cd_setting")
    );
    let root = find_elem(&scene_children(&w.scene), "cd_root");
    let pages: Vec<String> = children_of(root).iter().map(|n| name_of(n)).collect();
    assert_eq!(pages, ["cd_p00"]);
    check_bindings(&w);
    let _ = std::fs::remove_dir_all(&w.out);
}

fn find_elem<'a>(nodes: &[&'a Node], name: &str) -> &'a Node {
    nodes
        .iter()
        .copied()
        .find(|n| name_of(n) == name)
        .unwrap_or_else(|| panic!("no scene element {name}"))
}

#[test]
fn version_two_with_five_screens_and_every_variant_reads_back() {
    let Some(game) = game() else { return };
    let screen = |n: usize| {
        format!(
            r##"{{"picture":"page-{n}.png","elements":[
                {{"kind":"value","value":"gear","x":372,"y":126,"w":280,"h":280}},
                {{"kind":"bar","value":"battery","x":40,"y":508,"w":944,"h":32}}],
               "safety":{{"picture":"safety-{n}.png","elements":[{{"kind":"value","value":"speed","x":40,"y":60,"w":200,"h":40}}]}},
               "red":{{"back":"#200000","elements":[{{"kind":"value","value":"laps","x":760,"y":60,"w":200,"h":40}}]}}}}"##
        )
    };
    let list: Vec<String> = (0..5).map(screen).collect();
    let layout = format!(
        r#"{{"version":2,"screens":[{}],"alert":{{"x":300,"y":200,"w":424,"h":120}},"setting":{{"x":300,"y":340,"w":424,"h":90}}}}"#,
        list.join(",")
    );
    let mut pics: Vec<(String, [u8; 4])> = Vec::new();
    for n in 0..5 {
        pics.push((format!("page-{n}.png"), [6, 7, 10, 255]));
        pics.push((format!("safety-{n}.png"), [20, 20, 30, 255]));
    }
    let named: Vec<(&str, [u8; 4])> = pics.iter().map(|(n, c)| (n.as_str(), *c)).collect();
    let w = build_v2(&game, "five", &layout, &named).unwrap();
    let no_picture = w.warnings.iter().filter(|x| x.contains("no picture")).count();
    assert_eq!(
        no_picture, 5,
        "the five red pages have no picture: {:?}",
        w.warnings
    );

    let lcd = widget_children(lcd_group(&w.template));
    assert_eq!(lcd.len(), 15 + 15 + 2);
    for k in 0..15 {
        let page = find_widget(&lcd, &format!("cd_p{k:02}"));
        let leaf = format!("#view_model_data.hud_cardes_p{k:02}");
        assert_eq!(visible_of(page), Some((k == 0, Some(leaf))), "page {k}");
    }
    let alert = find_widget(&lcd, "cd_alert");
    assert_eq!(
        visible_of(alert),
        Some((false, Some("#view_model_data.hud_cardes_a_on".to_owned())))
    );
    let slots = widget_children(alert);
    assert_eq!(slots.len(), 8);
    for (k, slot) in slots.iter().enumerate() {
        assert_eq!(widget_name(slot), format!("cd_ak{k}"));
        let leaf = format!("#view_model_data.hud_cardes_a_k{k}");
        assert_eq!(visible_of(slot), Some((false, Some(leaf))));
    }
    let mut alert_leaves = Vec::new();
    widget_walk(alert, &mut alert_leaves);
    let alert_leaves: Vec<Option<String>> = alert_leaves.iter().map(|n| text_leaf_of(n)).collect();
    assert!(alert_leaves.contains(&Some("#view_model_data.hud_cardes_a_title".to_owned())));
    assert!(alert_leaves.contains(&Some("#view_model_data.hud_cardes_a_text".to_owned())));

    let setting = find_widget(&lcd, "cd_setting");
    assert_eq!(
        visible_of(setting),
        Some((false, Some("#view_model_data.hud_cardes_s_on".to_owned())))
    );
    let mut setting_leaves = Vec::new();
    widget_walk(setting, &mut setting_leaves);
    let setting_leaves: Vec<Option<String>> = setting_leaves.iter().map(|n| text_leaf_of(n)).collect();
    assert!(setting_leaves.contains(&Some("#view_model_data.hud_cardes_s_title".to_owned())));
    assert!(setting_leaves.contains(&Some("#view_model_data.hud_cardes_s_text".to_owned())));

    let root = find_elem(&scene_children(&w.scene), "cd_root");
    let names: Vec<String> = children_of(root).iter().map(|n| name_of(n)).collect();
    assert_eq!(names.len(), 17);
    assert_eq!(names[15..], ["cd_alert", "cd_setting"]);
    check_bindings(&w);
    let _ = std::fs::remove_dir_all(&w.out);
}

#[test]
fn a_version_two_layout_too_large_is_refused_in_words() {
    let Some(game) = game() else { return };
    let many: String = (0..64)
        .map(|_| r#"{"kind":"value","value":"gear","x":0,"y":0,"w":40,"h":40}"#)
        .collect::<Vec<_>>()
        .join(",");
    let layout = format!(
        r#"{{"version":2,"screens":[{{"elements":[]}},{{"elements":[],"safety":{{"elements":[{many}]}}}}]}}"#
    );
    let err = build_v2(&game, "big", &layout, &[]).err().unwrap();
    assert!(
        err.contains("screen 1 (safety)") && err.contains("at most 63"),
        "{err}"
    );
}

#[test]
fn a_version_two_page_naming_a_missing_picture_is_refused() {
    let Some(game) = game() else { return };
    let layout = format!(
        r#"{{"version":2,"screens":[{}]}}"#,
        page_layout("gear", "page-0.png")
    );
    let err = build_v2(&game, "missing", &layout, &[]).err().unwrap();
    assert!(err.contains("page-0.png") && err.contains("screen 0"), "{err}");
}

/// The editor's own export: `display.json` and its `display-N.png` pictures in the folder `SWOFTY_NIGHT_DIR`. It builds
/// with no warning about an unknown key, and every warning it does give is printed.
#[test]
fn the_editors_version_two_export_builds_without_unknown_keys() {
    let (Some(game), Some(dir)) = (game(), std::env::var_os("SWOFTY_NIGHT_DIR")) else {
        return;
    };
    let dir = PathBuf::from(dir);
    let mut named = BTreeMap::new();
    for entry in std::fs::read_dir(&dir).unwrap() {
        let name = entry.unwrap().file_name().into_string().unwrap();
        if name.starts_with("display-") && name.ends_with(".png") {
            named.insert(name.clone(), Source::addon(name));
        }
    }
    let input = Input {
        origin: Origin {
            addon: "test.night".into(),
            item: None,
        },
        layout: Source::addon("display.json"),
        picture: None,
        pictures: Some(named),
    };
    let load = |_: &Origin, s: &Source| -> swofty_core::Result<Vec<u8>> {
        Ok(std::fs::read(dir.join(&s.path)).unwrap())
    };
    let base = |rel: &str| game.join(rel);
    let cache_root = std::env::temp_dir().join(format!("swofty-night-{}", std::process::id()));
    let cache = |_: &str| cache_root.clone();
    let (ops, warnings) = display::ops(&[input], &load, &base, &cache).unwrap();
    for w in &warnings {
        println!("warning: {w}");
    }
    std::fs::remove_dir_all(&cache_root).ok();
    assert!(!ops.is_empty());
    assert!(!warnings.iter().any(|w| w.contains("unknown")), "{warnings:?}");
}
