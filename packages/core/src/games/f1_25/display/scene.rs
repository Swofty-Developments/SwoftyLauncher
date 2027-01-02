//! The LCD's scene and template: the stock scene grown with a group of live text and bar nodes over the picture,
//! and the stock template given the widgets that bind them.

use swofty_formats::pkg::{Node, Pkg, Val, Value};

use super::art::{self, ACST, COMP, MATS, SCENE, err};
use super::layout::{self, Align, Display, Element, Kind};
use crate::Result;
use crate::games::f1_25::hud::scene::guid;
use crate::games::f1_25::hud::textures::{Art, decode_png};
use crate::ui::idf;
use crate::ui::node::{self, NodeExt, ObjExt};

const TEMPLATE: &str = "eaid://ui_package/templates/race_assets_f1.ui";
const LCD_NODE: &str = "lcd_modern";
const BG_NODE: &str = "bg_1";
const BAR_NODE: &str = "ers_bar";
const TEXT_NODE: &str = "speedo_value";
const HARV_NODE: &str = "harv_anim";
const GROUP: &str = "cd_root";
const CAP_RATIO: f64 = 0.672;
const EM_OSD24: f64 = 0.2545;
const HUD_ONLY: [&str; 4] = ["rpm", "last", "best", "ers"];
const SCREEN_W: f64 = 1024.0;
const SCREEN_H: f64 = 576.0;
const SCENE_W: f64 = 6.0;
const SCENE_H: f64 = 3.4;
const SCENE_TOP: f64 = 1.7;
const SCENE_LEFT: f64 = -3.0;
const GROUP_LIMIT: usize = 64;
const MAX_PICTURE_BYTES: usize = 8 * 1024 * 1024;

/// The files the op writes and the resources it replaces or adds. Each added resource names the files it takes its
/// fragments from, in order.
#[derive(Debug, Default)]
pub struct Built {
    pub replaces: Vec<(String, String)>,
    pub adds: Vec<(String, &'static str, Vec<String>)>,
    pub files: Vec<(String, Vec<u8>)>,
}

type Matrix = [[f64; 3]; 3];

/// A live text: its scene element name, the key it shows, its tag and its geometry in the scene.
struct TextPlan {
    name: String,
    key: &'static str,
    tag: [u8; 4],
    colour: [u8; 3],
    style: &'static str,
    scale: f64,
    box_width: f64,
    x: f64,
    y: f64,
    halign: &'static str,
}

/// A live bar: its scene element name, its colour, and the node's origin and rotation and the clip's full scales.
struct BarPlan {
    name: String,
    colour: [u8; 3],
    origin: [f64; 3],
    rotation: [f64; 4],
    full: [f64; 3],
}

fn first(frags: Vec<Vec<u8>>, name: &str) -> Result<Vec<u8>> {
    frags
        .into_iter()
        .next()
        .ok_or_else(|| err(format!("{name} has no fragment")))
}

fn picture_rgba(picture: Option<&[u8]>, back: [u8; 3], warnings: &mut Vec<String>) -> Result<Vec<u8>> {
    match picture {
        Some(bytes) => {
            if bytes.len() > MAX_PICTURE_BYTES {
                return Err(err(format!("the picture is over {MAX_PICTURE_BYTES} bytes")));
            }
            let art: Art = decode_png(bytes)?;
            if art.width != 1024 || art.height != 576 {
                return Err(err(format!(
                    "the picture is {} x {}; it must be 1024 x 576",
                    art.width, art.height
                )));
            }
            Ok(art.rgba)
        }
        None => {
            warnings.push(
                "no picture: the screen is the back colour only; boxes, bar tracks and static text need a picture"
                    .to_owned(),
            );
            Ok(Art::solid(1024, 576, [back[0], back[1], back[2], 255]).rgba)
        }
    }
}

fn identity() -> Matrix {
    [[1.0, 0.0, 0.0], [0.0, 1.0, 0.0], [0.0, 0.0, 1.0]]
}

fn mat(q: [f64; 4]) -> Matrix {
    let n = (q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]).sqrt();
    if n == 0.0 {
        return identity();
    }
    let (x, y, z, w) = (q[0] / n, q[1] / n, q[2] / n, q[3] / n);
    [
        [
            1.0 - 2.0 * (y * y + z * z),
            2.0 * (x * y - z * w),
            2.0 * (x * z + y * w),
        ],
        [
            2.0 * (x * y + z * w),
            1.0 - 2.0 * (x * x + z * z),
            2.0 * (y * z - x * w),
        ],
        [
            2.0 * (x * z - y * w),
            2.0 * (y * z + x * w),
            1.0 - 2.0 * (x * x + y * y),
        ],
    ]
}

fn mul(a: Matrix, b: Matrix) -> Matrix {
    let mut out = [[0.0; 3]; 3];
    for (i, row) in out.iter_mut().enumerate() {
        for (j, cell) in row.iter_mut().enumerate() {
            *cell = (0..3).map(|k| a[i][k] * b[k][j]).sum();
        }
    }
    out
}

fn apply(m: Matrix, v: [f64; 3]) -> [f64; 3] {
    [0, 1, 2].map(|i| (0..3).map(|k| m[i][k] * v[k]).sum())
}

fn quat_of(m: Matrix) -> [f64; 4] {
    let t = m[0][0] + m[1][1] + m[2][2];
    if t > 0.0 {
        let s = (t + 1.0).sqrt() * 2.0;
        [
            (m[2][1] - m[1][2]) / s,
            (m[0][2] - m[2][0]) / s,
            (m[1][0] - m[0][1]) / s,
            0.25 * s,
        ]
    } else if m[0][0] > m[1][1] && m[0][0] > m[2][2] {
        let s = (1.0 + m[0][0] - m[1][1] - m[2][2]).sqrt() * 2.0;
        [
            0.25 * s,
            (m[0][1] + m[1][0]) / s,
            (m[0][2] + m[2][0]) / s,
            (m[2][1] - m[1][2]) / s,
        ]
    } else if m[1][1] > m[2][2] {
        let s = (1.0 + m[1][1] - m[0][0] - m[2][2]).sqrt() * 2.0;
        [
            (m[0][1] + m[1][0]) / s,
            0.25 * s,
            (m[1][2] + m[2][1]) / s,
            (m[0][2] - m[2][0]) / s,
        ]
    } else {
        let s = (1.0 + m[2][2] - m[0][0] - m[1][1]).sqrt() * 2.0;
        [
            (m[0][2] + m[2][0]) / s,
            (m[1][2] + m[2][1]) / s,
            0.25 * s,
            (m[1][0] - m[0][1]) / s,
        ]
    }
}

/// The world rotation of the element `target`: the product of the rotations from the root down to it.
fn world_rotation(n: &Node, target: &str, acc: Matrix) -> Option<Matrix> {
    let here = mul(acc, mat(idf::rotation(n).unwrap_or([0.0, 0.0, 0.0, 1.0])));
    if idf::elem_name(n) == target {
        return Some(here);
    }
    n.as_obj()
        .and_then(|o| o.get("children"))
        .and_then(Node::as_arr)?
        .items
        .iter()
        .filter(|c| c.as_obj().is_some())
        .find_map(|c| world_rotation(c, target, here))
}

fn raw_vec3(n: Option<&Node>) -> Option<[f64; 3]> {
    match &n?.as_val()?.value {
        Value::Raw(b) if b.len() >= 12 => {
            let f =
                |i: usize| f32::from_le_bytes([b[i * 4], b[i * 4 + 1], b[i * 4 + 2], b[i * 4 + 3]]) as f64;
            Some([f(0), f(1), f(2)])
        }
        _ => None,
    }
}

fn bar_extents(bar: &Node) -> Result<([f64; 3], [f64; 3])> {
    let geom = bar
        .as_obj()
        .and_then(|o| o.get("geoms"))
        .and_then(Node::as_arr)
        .and_then(|a| a.items.first())
        .and_then(Node::as_obj);
    let min = raw_vec3(geom.and_then(|g| g.get("extentsmin")));
    let max = raw_vec3(geom.and_then(|g| g.get("extentsmax")));
    match (min, max) {
        (Some(a), Some(b)) => Ok((a, b)),
        _ => Err(err("the stock bar's mesh has no extents")),
    }
}

fn each_mut(n: &mut Node, f: &mut dyn FnMut(&mut Node)) {
    f(n);
    if let Some(Node::Arr(a)) = n.as_obj_mut().and_then(|o| o.get_mut("children")) {
        for c in a.items.iter_mut().filter(|c| c.as_obj().is_some()) {
            each_mut(c, f);
        }
    }
}

fn each_widget_mut(n: &mut Node, f: &mut dyn FnMut(&mut Node)) {
    f(n);
    if let Some(Node::Arr(a)) = n.as_arr_mut().and_then(|a| a.items.get_mut(node::CHILDREN)) {
        for c in a.items.iter_mut().filter(|c| c.is_node()) {
            each_widget_mut(c, f);
        }
    }
}

fn is_type(n: &Node, ty: &str) -> bool {
    n.as_obj()
        .and_then(|o| o.get("typeName"))
        .and_then(Node::as_val)
        .and_then(Val::as_str)
        == Some(ty)
}

fn name_of(n: &Node) -> &str {
    idf::elem_name(n)
}

fn clear_list(n: &mut Node, key: &str) {
    if let Some(Node::Arr(a)) = n.as_obj_mut().and_then(|o| o.get_mut(key)) {
        a.items.clear();
    }
}

fn drop_params(n: &mut Node, names: &[&str]) {
    if let Some(Node::Arr(a)) = n.as_obj_mut().and_then(|o| o.get_mut("params")) {
        a.items.retain(|p| {
            p.as_obj()
                .and_then(|o| o.get("name"))
                .and_then(Node::as_val)
                .and_then(Val::as_str)
                .is_none_or(|nm| !names.contains(&nm))
        });
    }
}

fn set_material(n: &mut Node, material: &str) {
    if let Some(Node::Arr(a)) = n.as_obj_mut().and_then(|o| o.get_mut("geoms")) {
        if let Some(g) = a.items.first_mut().and_then(Node::as_obj_mut) {
            g.set("materialid", Node::Val(Val::str(material)));
        }
    }
}

/// The names of the elements a widget attaches to.
fn attached(n: &Node) -> Vec<String> {
    let mut out = Vec::new();
    let Ok(groups) = n.slot(node::LAYOUT) else {
        return out;
    };
    for grp in groups {
        let Some(grp) = grp.as_arr() else { continue };
        for b in &grp.items {
            if let Some(name) = b
                .as_obj()
                .and_then(|o| o.get("debugName"))
                .and_then(Node::as_val)
                .and_then(Val::as_str)
            {
                out.push(name.to_owned());
            }
        }
    }
    out
}

fn text_geometry(
    e: &Element,
    align: Align,
    x0: f64,
    w: f64,
) -> (&'static str, f64, f64, f64, f64, &'static str) {
    let big = e.h >= 110.0;
    let (style, n) = if big {
        ("OSD_80_bold", 80.0)
    } else {
        ("OSD_24_bold", 24.0)
    };
    let em_scene = (e.h * SCENE_H / SCREEN_H) / CAP_RATIO;
    let scale = em_scene / (EM_OSD24 * n / 24.0);
    let box_width = (w * SCENE_W / SCREEN_W) / scale;
    let sx = SCENE_W / SCREEN_W;
    let (halign, x) = match align {
        Align::Left => ("left", SCENE_LEFT + x0 * sx),
        Align::Right => ("right", SCENE_LEFT + (x0 + w) * sx),
        Align::Center => ("centre", SCENE_LEFT + (x0 + w / 2.0) * sx),
    };
    let y = SCENE_TOP - (e.y + e.h) * SCENE_H / SCREEN_H;
    (style, scale, box_width, x, y, halign)
}

fn text_plans(e: &Element) -> Vec<TextPlan> {
    let value = e.value.as_deref().unwrap_or_default();
    let key = layout::VALUE_KEYS
        .iter()
        .find(|(n, _)| *n == value)
        .and_then(|(_, k)| *k);
    let Some((key, tag)) = key else {
        return Vec::new();
    };
    let tag = tag_of(tag);
    if value == layout::LAPS {
        let gap = 0.15 * e.h;
        let half = e.w / 2.0 - gap;
        let lhs = text_geometry(e, Align::Right, e.x, half);
        let rhs = text_geometry(e, Align::Left, e.x + e.w / 2.0 + gap, half);
        return vec![
            plan(format!("cd_t{}a", e.index), key, tag, e.colour, lhs),
            plan(
                format!("cd_t{}b", e.index),
                layout::LAP_TOTAL,
                *b"si32",
                e.colour,
                rhs,
            ),
        ];
    }
    let g = text_geometry(e, e.align, e.x, e.w);
    vec![plan(format!("cd_t{}", e.index), key, tag, e.colour, g)]
}

fn plan(
    name: String,
    key: &'static str,
    tag: [u8; 4],
    colour: [u8; 3],
    g: (&'static str, f64, f64, f64, f64, &'static str),
) -> TextPlan {
    TextPlan {
        name,
        key,
        tag,
        colour,
        style: g.0,
        scale: g.1,
        box_width: g.2,
        x: g.3,
        y: g.4,
        halign: g.5,
    }
}

fn tag_of(tag: &str) -> [u8; 4] {
    let b = tag.as_bytes();
    [b[0], b[1], b[2], b[3]]
}

fn bar_plan(e: &Element, world: Matrix, ext: ([f64; 3], [f64; 3])) -> BarPlan {
    let sx = SCENE_W / SCREEN_W;
    let sy = SCENE_H / SCREEN_H;
    let left = SCENE_LEFT + e.x * sx;
    let bottom = SCENE_TOP - (e.y + e.h) * sy;
    let (width, height) = (e.w * sx, e.h * sy);
    let (min, max) = ext;
    let mesh_w = max[0] - min[0];
    let sx_full = width / mesh_w;
    let sz = if min[2] < 0.0 {
        height / -min[2]
    } else {
        height / (max[2] - min[2])
    };
    let corners: Vec<[f64; 3]> = [min[0], max[0]]
        .iter()
        .flat_map(|px| [min[2], max[2]].map(|pz| apply(world, [px * sx_full, 0.0, pz * sz])))
        .collect();
    let lo_x = corners.iter().map(|c| c[0]).fold(f64::INFINITY, f64::min);
    let lo_y = corners.iter().map(|c| c[1]).fold(f64::INFINITY, f64::min);
    BarPlan {
        name: format!("tcd_b{}", e.index),
        colour: e.colour,
        origin: [left - lo_x, bottom - lo_y, 0.0],
        rotation: quat_of(world),
        full: [sx_full, 1.0, sz],
    }
}

fn hidden() -> Node {
    node::bool_prop(false, None, false)
}

fn colour_prop(colour: [u8; 3]) -> Node {
    Node::Obj(swofty_formats::pkg::Obj::new(vec![(
        Val::str("value"),
        Node::Val(Val::raw(*b"rgba", [colour[0], colour[1], colour[2], 255])),
    )]))
}

fn text_widget(p: &TextPlan) -> Result<Node> {
    let mut w = node::label_node(&p.name, &p.name, p.tag, Some(p.key), "", None);
    w.props_mut()?.set("colourOverride", colour_prop(p.colour));
    node::fix_ids(&mut w, Some(LCD_NODE));
    Ok(w)
}

fn bar_widget(b: &BarPlan) -> Node {
    let mut w = node::fraction_node(&b.name, &b.name, layout::BAR_KEY);
    node::fix_ids(&mut w, Some(LCD_NODE));
    w
}

/// Builds the files and resource edits for one display. `stock` reads a stock resource's fragments by name.
pub fn build(
    display: &Display,
    picture: Option<&[u8]>,
    stock: &dyn Fn(&str) -> Result<Vec<Vec<u8>>>,
    warnings: &mut Vec<String>,
) -> Result<Built> {
    let mut out = Built::default();
    for e in display.elements.iter().filter(|e| e.kind == Kind::Value) {
        if let Some(v) = e.value.as_deref()
            && HUD_ONLY.contains(&v)
        {
            warnings.push(format!(
                "element {}: {v} reads a value the stock LCD template does not bind; it may stay empty",
                e.index
            ));
        }
    }

    let rgba = picture_rgba(picture, display.back, warnings)?;
    let tex = art::picture_textures(&rgba)?;
    let pic_material = format!("{MATS}{}.material", art::PICTURE);
    let pic_emb = format!("{COMP}{}.emb?context=default", art::PICTURE);
    let bg_stock = first(
        stock(&format!("{MATS}{}", art::BG_MATERIAL))?,
        "the picture's material",
    )?;
    out.files
        .push(("pic_head.bin".into(), tex.surface_fragments[0].clone()));
    out.files
        .push(("pic_pixels.bin".into(), tex.surface_fragments[1].clone()));
    out.files.push(("pic_view.bin".into(), tex.view_fragment.clone()));
    out.files
        .push(("pic_material.bin".into(), art::picture_material(&bg_stock)?));
    out.files
        .push(("pic_emb.bin".into(), art::binding(BG_NODE, &pic_material)));
    out.adds.push((
        tex.surface_name.clone(),
        "GfxSurfaceRes",
        vec!["pic_head.bin".into(), "pic_pixels.bin".into()],
    ));
    out.adds.push((
        tex.view_name.clone(),
        "GfxSRVResource",
        vec!["pic_view.bin".into()],
    ));
    out.adds.push((
        pic_material.clone(),
        "GfxMaterialRes",
        vec!["pic_material.bin".into()],
    ));
    out.adds
        .push((pic_emb.clone(), "GfxMatBindRes", vec!["pic_emb.bin".into()]));

    let bar_stock_mat = first(
        stock(&format!("{MATS}{}", art::BAR_MATERIAL))?,
        "the bar's material",
    )?;
    let mut colours: Vec<[u8; 3]> = Vec::new();
    for e in display.elements.iter().filter(|e| e.kind == Kind::Bar) {
        if !colours.contains(&e.colour) {
            colours.push(e.colour);
        }
    }
    for c in &colours {
        let hex = format!("{:02x}{:02x}{:02x}", c[0], c[1], c[2]);
        let mat = format!("{MATS}cd_fill_{hex}.material");
        let emb = format!("{COMP}cd_fill_{hex}.emb?context=default");
        out.files.push((
            format!("fill_{hex}.material.bin"),
            art::fill_material(&bar_stock_mat, *c)?,
        ));
        out.files
            .push((format!("fill_{hex}.emb.bin"), art::binding(BAR_NODE, &mat)));
        out.adds
            .push((mat, "GfxMaterialRes", vec![format!("fill_{hex}.material.bin")]));
        out.adds
            .push((emb, "GfxMatBindRes", vec![format!("fill_{hex}.emb.bin")]));
    }

    let mut scene = Pkg::parse(&first(stock(SCENE)?, SCENE)?)?;
    let stock_root = idf::scenes(&scene)?
        .first()
        .ok_or_else(|| err("the LCD scene has no scene"))?
        .o()?
        .at("scene")?;
    let text_src = idf::find(stock_root, TEXT_NODE).cloned();
    let bar_src = idf::find(stock_root, BAR_NODE).cloned();
    let harv = idf::find(stock_root, HARV_NODE).cloned();
    let bg = idf::find(stock_root, BG_NODE).cloned();
    let (Some(text_src), Some(bar_src), Some(harv), Some(bg)) = (text_src, bar_src, harv, bg) else {
        return Err(err("the stock LCD scene lacks a node the display builds on"));
    };
    let world =
        world_rotation(stock_root, BAR_NODE, identity()).ok_or_else(|| err("ers_bar is not in the scene"))?;
    let ext = bar_extents(&bar_src)?;

    let bars: Vec<BarPlan> = display
        .elements
        .iter()
        .filter(|e| e.kind == Kind::Bar)
        .map(|e| bar_plan(e, world, ext))
        .collect();
    let texts: Vec<TextPlan> = display
        .elements
        .iter()
        .filter(|e| e.kind == Kind::Value)
        .flat_map(text_plans)
        .collect();
    if texts.len() + bars.len() > GROUP_LIMIT {
        return Err(err(format!(
            "{} live nodes; the LCD's group holds at most {GROUP_LIMIT}",
            texts.len() + bars.len()
        )));
    }

    let mut bar_names: Vec<String> = bars.iter().map(|b| b.name.clone()).collect();
    bar_names.sort();
    let (acst, indices) = art::names_in_table(&first(stock(ACST)?, ACST)?, &bar_names)?;
    let clip_src = stock(&format!("{COMP}lcd_display.idf/{HARV_NODE}?context=animation"))?;
    let [clip_temp, clip_syst]: [Vec<u8>; 2] = clip_src
        .try_into()
        .map_err(|_| err("the stock bar clip has two fragments"))?;

    let entry = idf::scenes_mut(&mut scene)?
        .get_mut(0)
        .ok_or_else(|| err("the LCD scene has no scene"))?;
    let root = entry.o_mut()?.at_mut("scene")?;
    let mut text_names: Vec<String> = Vec::new();
    each_mut(root, &mut |n| {
        if is_type(n, "eText") {
            text_names.push(name_of(n).to_owned());
        }
    });
    each_mut(root, &mut |n| {
        if name_of(n) == BG_NODE {
            set_material(n, &pic_emb);
        } else if is_type(n, "eNull") {
            clear_list(n, "geoms");
        }
    });

    let mut group = idf::detached(&bg);
    idf::rename(&mut group, GROUP)?;
    clear_list(&mut group, "geoms");
    clear_list(&mut group, "anims");
    clear_list(&mut group, "children");
    drop_params(&mut group, &["maxExtents", "minExtents"]);
    idf::set_transform(&mut group, [0.0; 3], [0.0, 0.0, 0.0, 1.0], [1.0; 3])?;

    for t in &texts {
        let mut nd = idf::detached(&text_src);
        idf::rename(&mut nd, &t.name)?;
        clear_list(&mut nd, "anims");
        idf::set_transform(
            &mut nd,
            [t.x, t.y, 0.0],
            [0.0, 0.0, 0.0, 1.0],
            [t.scale, t.scale, 1.0],
        )?;
        idf::set_param(&mut nd, "boxWidth", idf::fp32(t.box_width))?;
        idf::set_param(&mut nd, "style", Val::str(t.style))?;
        idf::set_param(&mut nd, "halign", Val::str(t.halign))?;
        idf::set_param(&mut nd, "guid", Val::str(guid(SCENE, &t.name)))?;
        group.o_mut()?.at_mut("children")?.a_mut()?.push(nd);
    }
    for b in &bars {
        let mut nd = idf::detached(&bar_src);
        idf::rename(&mut nd, &b.name)?;
        idf::set_transform(&mut nd, b.origin, b.rotation, [1.0; 3])?;
        set_material(
            &mut nd,
            &format!(
                "{COMP}cd_fill_{:02x}{:02x}{:02x}.emb?context=default",
                b.colour[0], b.colour[1], b.colour[2]
            ),
        );
        idf::set_anim(
            &mut nd,
            &harv,
            &format!("{COMP}lcd_display.idf/{}?context=animation", b.name),
        )?;
        group.o_mut()?.at_mut("children")?.a_mut()?.push(nd);
    }
    idf::recompute_ids(&mut group, GROUP)?;
    root.o_mut()?.at_mut("children")?.a_mut()?.push(group);
    idf::relookup(entry)?;
    out.files.push(("scene.bin".into(), scene.to_bytes()?));
    out.replaces.push((SCENE.to_owned(), "scene.bin".into()));
    out.files.push(("acst.bin".into(), acst));
    out.replaces.push((ACST.to_owned(), "acst.bin".into()));

    let mut tp = Pkg::parse(&first(stock(TEMPLATE)?, TEMPLATE)?)?;
    let lcd = tp
        .root
        .o_mut()?
        .at_mut("Templates")?
        .a_mut()?
        .first_mut()
        .ok_or_else(|| err("the LCD template has no group"))?;
    if lcd.name() != LCD_NODE {
        return Err(err(format!(
            "the LCD template's group is {}, not {LCD_NODE}",
            lcd.name()
        )));
    }
    each_widget_mut(lcd, &mut |w| {
        if w.type_code() == "UILB" && attached(w).iter().any(|a| text_names.contains(a)) {
            if let Ok(props) = w.props_mut() {
                props.set("visible", hidden());
            }
        }
    });
    let mut widgets = Vec::new();
    for t in &texts {
        widgets.push(text_widget(t)?);
    }
    for b in &bars {
        widgets.push(bar_widget(b));
    }
    lcd.slot_mut(node::CHILDREN)?.extend(widgets);
    let count = lcd.slot(node::CHILDREN)?.len();
    if count > GROUP_LIMIT {
        return Err(err(format!(
            "{LCD_NODE} has {count} children; a group holds at most {GROUP_LIMIT}"
        )));
    }
    out.files.push(("template.bin".into(), tp.to_bytes()?));
    out.replaces.push((TEMPLATE.to_owned(), "template.bin".into()));

    for (b, idx) in bars.iter().zip(indices.iter()) {
        let (temp, syst) = art::bar_clip(
            &clip_temp,
            &clip_syst,
            &b.name,
            *idx,
            b.origin.map(|v| v as f32),
            b.full.map(|v| v as f32),
        )?;
        let (tf, sf) = (
            format!("clip_{}.temp.bin", b.name),
            format!("clip_{}.syst.bin", b.name),
        );
        out.files.push((tf.clone(), temp));
        out.files.push((sf.clone(), syst));
        out.adds.push((
            format!("{COMP}lcd_display.idf/{}?context=animation", b.name),
            "AnimClip",
            vec![tf, sf],
        ));
    }
    Ok(out)
}
