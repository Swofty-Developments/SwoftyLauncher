//! The LCD's scene and template: the stock scene grown with a group of live text and bar nodes over the picture,
//! and the stock template given the widgets that bind them.

use swofty_formats::pkg::{Node, Pkg, Val, Value};

use super::art::{self, ACST, COMP, MATS, SCENE, err};
use super::layout::{self, Align, Display, Element, Keys, Kind};
use crate::Result;
use crate::games::f1_25::hud::scene::guid;
use crate::games::f1_25::hud::textures::{Art, decode_png};
use crate::ui::idf;
use crate::ui::node::{self, NodeExt, ObjExt};

pub(super) const TEMPLATE: &str = "eaid://ui_package/templates/race_assets_f1.ui";
pub(super) const LCD_NODE: &str = "lcd_modern";
pub(super) const BG_NODE: &str = "bg_1";
pub(super) const BAR_NODE: &str = "ers_bar";
pub(super) const TEXT_NODE: &str = "speedo_value";
pub(super) const HARV_NODE: &str = "harv_anim";
pub(super) const GROUP: &str = "cd_root";
pub(super) const CAP_RATIO: f64 = 0.672;
pub(super) const EM_OSD24: f64 = 0.2545;
const HUD_ONLY: [&str; 4] = ["rpm", "last", "best", "ers"];
pub(super) const SCREEN_W: f64 = 1024.0;
pub(super) const SCREEN_H: f64 = 576.0;
/// The picture's surface. The scene's background is 6.0 by 3.4 and the surface covers all of it, but the game's camera
/// shows only the middle 5.155 by 2.9 on the wheel (measured in game on three wheels). The layout's 1024 by 576 sits in
/// that middle, one pixel to one pixel, and the back colour fills the edge nobody sees.
pub(super) const SURFACE_W: usize = 1192;
pub(super) const SURFACE_H: usize = 676;
pub(super) const SCENE_W: f64 = 6.0 * SCREEN_W / SURFACE_W as f64;
pub(super) const SCENE_H: f64 = 3.4 * SCREEN_H / SURFACE_H as f64;
pub(super) const SCENE_TOP: f64 = SCENE_H / 2.0;
pub(super) const SCENE_LEFT: f64 = -SCENE_W / 2.0;
pub(super) const GROUP_LIMIT: usize = 64;
const MAX_PICTURE_BYTES: usize = 8 * 1024 * 1024;

/// The files the op writes and the resources it replaces or adds. Each added resource names the files it takes its
/// fragments from, in order.
#[derive(Debug, Default)]
pub struct Built {
    pub replaces: Vec<(String, String)>,
    pub adds: Vec<(String, &'static str, Vec<String>)>,
    pub files: Vec<(String, Vec<u8>)>,
}

pub(super) type Matrix = [[f64; 3]; 3];

/// A live text: its scene element name, the key it shows, its tag and its geometry in the scene.
pub(super) struct TextPlan {
    pub(super) name: String,
    pub(super) key: &'static str,
    pub(super) tag: [u8; 4],
    pub(super) colour: [u8; 3],
    pub(super) style: &'static str,
    pub(super) scale: f64,
    pub(super) box_width: f64,
    pub(super) x: f64,
    pub(super) y: f64,
    pub(super) halign: &'static str,
}

/// A live bar: its scene element name, its colour, and the node's origin and rotation and the clip's full scales.
pub(super) struct BarPlan {
    pub(super) name: String,
    pub(super) colour: [u8; 3],
    pub(super) origin: [f64; 3],
    pub(super) rotation: [f64; 4],
    pub(super) full: [f64; 3],
}

pub(super) fn first(frags: Vec<Vec<u8>>, name: &str) -> Result<Vec<u8>> {
    frags
        .into_iter()
        .next()
        .ok_or_else(|| err(format!("{name} has no fragment")))
}

pub(super) fn picture_rgba(
    picture: Option<&[u8]>,
    back: [u8; 3],
    warnings: &mut Vec<String>,
) -> Result<Vec<u8>> {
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
            Ok(on_surface(&art.rgba, back))
        }
        None => {
            warnings.push(
                "no picture: the screen is the back colour only; boxes, bar tracks and static text need a picture"
                    .to_owned(),
            );
            Ok(on_surface(
                &Art::solid(1024, 576, [back[0], back[1], back[2], 255]).rgba,
                back,
            ))
        }
    }
}

/// The 1024 by 576 picture in the middle of its surface, with the back colour round it.
fn on_surface(rgba: &[u8], back: [u8; 3]) -> Vec<u8> {
    let (w, h) = (SCREEN_W as usize, SCREEN_H as usize);
    let (left, top) = ((SURFACE_W - w) / 2, (SURFACE_H - h) / 2);
    let mut out = [back[0], back[1], back[2], 255].repeat(SURFACE_W * SURFACE_H);
    for (y, row) in rgba.chunks_exact(w * 4).enumerate() {
        let at = ((top + y) * SURFACE_W + left) * 4;
        out[at..at + row.len()].copy_from_slice(row);
    }
    out
}

pub(super) fn identity() -> Matrix {
    [[1.0, 0.0, 0.0], [0.0, 1.0, 0.0], [0.0, 0.0, 1.0]]
}

pub(super) fn mat(q: [f64; 4]) -> Matrix {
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

pub(super) fn mul(a: Matrix, b: Matrix) -> Matrix {
    let mut out = [[0.0; 3]; 3];
    for (i, row) in out.iter_mut().enumerate() {
        for (j, cell) in row.iter_mut().enumerate() {
            *cell = (0..3).map(|k| a[i][k] * b[k][j]).sum();
        }
    }
    out
}

pub(super) fn apply(m: Matrix, v: [f64; 3]) -> [f64; 3] {
    [0, 1, 2].map(|i| (0..3).map(|k| m[i][k] * v[k]).sum())
}

pub(super) fn quat_of(m: Matrix) -> [f64; 4] {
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
pub(super) fn world_rotation(n: &Node, target: &str, acc: Matrix) -> Option<Matrix> {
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

pub(super) fn raw_vec3(n: Option<&Node>) -> Option<[f64; 3]> {
    match &n?.as_val()?.value {
        Value::Raw(b) if b.len() >= 12 => {
            let f =
                |i: usize| f32::from_le_bytes([b[i * 4], b[i * 4 + 1], b[i * 4 + 2], b[i * 4 + 3]]) as f64;
            Some([f(0), f(1), f(2)])
        }
        _ => None,
    }
}

pub(super) fn bar_extents(bar: &Node) -> Result<([f64; 3], [f64; 3])> {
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

pub(super) fn each_mut(n: &mut Node, f: &mut dyn FnMut(&mut Node)) {
    f(n);
    if let Some(Node::Arr(a)) = n.as_obj_mut().and_then(|o| o.get_mut("children")) {
        for c in a.items.iter_mut().filter(|c| c.as_obj().is_some()) {
            each_mut(c, f);
        }
    }
}

pub(super) fn each_widget_mut(n: &mut Node, f: &mut dyn FnMut(&mut Node)) {
    f(n);
    if let Some(Node::Arr(a)) = n.as_arr_mut().and_then(|a| a.items.get_mut(node::CHILDREN)) {
        for c in a.items.iter_mut().filter(|c| c.is_node()) {
            each_widget_mut(c, f);
        }
    }
}

pub(super) fn is_type(n: &Node, ty: &str) -> bool {
    n.as_obj()
        .and_then(|o| o.get("typeName"))
        .and_then(Node::as_val)
        .and_then(Val::as_short_name)
        == Some(ty)
}

pub(super) fn name_of(n: &Node) -> &str {
    idf::elem_name(n)
}

pub(super) fn clear_list(n: &mut Node, key: &str) {
    if let Some(Node::Arr(a)) = n.as_obj_mut().and_then(|o| o.get_mut(key)) {
        a.items.clear();
    }
}

pub(super) fn drop_params(n: &mut Node, names: &[&str]) {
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

pub(super) fn set_material(n: &mut Node, material: &str) {
    if let Some(Node::Arr(a)) = n.as_obj_mut().and_then(|o| o.get_mut("geoms"))
        && let Some(g) = a.items.first_mut().and_then(Node::as_obj_mut)
    {
        g.set("materialid", Node::Val(Val::str(material)));
    }
}

/// The names of the elements a widget attaches to.
pub(super) fn attached(n: &Node) -> Vec<String> {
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

pub(super) type Geometry = (&'static str, f64, f64, f64, f64, &'static str);

pub(super) fn text_geometry(e: &Element, align: Align, x0: f64, w: f64) -> Geometry {
    text_box(e.y, e.h, x0, w, align)
}

/// A text box in pixels from `y0` down `h`, from `x0` across `w`: its style, scale, width and scene position.
pub(super) fn text_box(y0: f64, h: f64, x0: f64, w: f64, align: Align) -> Geometry {
    let big = h >= 110.0;
    let (style, n) = if big {
        ("OSD_80_bold", 80.0)
    } else {
        ("OSD_24_bold", 24.0)
    };
    let em_scene = (h * SCENE_H / SCREEN_H) / CAP_RATIO;
    let scale = em_scene / (EM_OSD24 * n / 24.0);
    let box_width = (w * SCENE_W / SCREEN_W) / scale;
    let sx = SCENE_W / SCREEN_W;
    let (halign, x) = match align {
        Align::Left => ("left", SCENE_LEFT + x0 * sx),
        // The game puts a box its width left of its place, or half of that when centred, before it scales the text, so
        // the scaled box ends up too far right by what the scale added, or half of that.
        Align::Right => ("right", SCENE_LEFT + (x0 + w) * sx - (w * sx - box_width)),
        Align::Center => (
            "centre",
            SCENE_LEFT + (x0 + w / 2.0) * sx - (w * sx - box_width) / 2.0,
        ),
    };
    let y = SCENE_TOP - (y0 + h) * SCENE_H / SCREEN_H;
    (style, scale, box_width, x, y, halign)
}

pub(super) fn text_plans(e: &Element, keys: &Keys, stem: &str) -> Vec<TextPlan> {
    let value = e.value.as_deref().unwrap_or_default();
    let key = keys.iter().find(|(n, _)| *n == value).and_then(|(_, k)| *k);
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
            plan(format!("{stem}a"), key, tag, e.colour, lhs),
            plan(format!("{stem}b"), layout::LAP_TOTAL, *b"si32", e.colour, rhs),
        ];
    }
    let g = text_geometry(e, e.align, e.x, e.w);
    vec![plan(stem.to_owned(), key, tag, e.colour, g)]
}

pub(super) fn plan(name: String, key: &'static str, tag: [u8; 4], colour: [u8; 3], g: Geometry) -> TextPlan {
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

pub(super) fn tag_of(tag: &str) -> [u8; 4] {
    let b = tag.as_bytes();
    [b[0], b[1], b[2], b[3]]
}

/// A bar's box from its pixels: the origin, the rotation and the full fill's scales of the stock bar's mesh.
pub(super) fn bar_rect(
    (x, y, w, h): (f64, f64, f64, f64),
    world: Matrix,
    ext: ([f64; 3], [f64; 3]),
) -> ([f64; 3], [f64; 4], [f64; 3]) {
    let sx = SCENE_W / SCREEN_W;
    let sy = SCENE_H / SCREEN_H;
    let left = SCENE_LEFT + x * sx;
    let bottom = SCENE_TOP - (y + h) * sy;
    let (width, height) = (w * sx, h * sy);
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
    (
        [left - lo_x, bottom - lo_y, 0.0],
        quat_of(world),
        [sx_full, 1.0, sz],
    )
}

pub(super) fn bar_plan(name: String, e: &Element, world: Matrix, ext: ([f64; 3], [f64; 3])) -> BarPlan {
    let (origin, rotation, full) = bar_rect((e.x, e.y, e.w, e.h), world, ext);
    BarPlan {
        name,
        colour: e.colour,
        origin,
        rotation,
        full,
    }
}

pub(super) fn hidden() -> Node {
    node::bool_prop(false, None, false)
}

pub(super) fn colour_prop(colour: [u8; 3]) -> Node {
    Node::Obj(swofty_formats::pkg::Obj::new(vec![(
        Val::str("value"),
        Node::Val(Val::raw(*b"rgba", [colour[0], colour[1], colour[2], 255])),
    )]))
}

/// Adds a fill material and its binding for each colour not yet in `colours`, which the bars and the solid
/// quads of the areas take.
pub(super) fn push_colour(colours: &mut Vec<[u8; 3]>, colour: [u8; 3]) {
    if !colours.contains(&colour) {
        colours.push(colour);
    }
}

pub(super) fn fill_emb(colour: [u8; 3]) -> String {
    format!(
        "{COMP}cd_fill_{:02x}{:02x}{:02x}.emb?context=default",
        colour[0], colour[1], colour[2]
    )
}

pub(super) fn add_fills(out: &mut Built, colours: &[[u8; 3]], bar_stock_mat: &[u8]) -> Result<()> {
    for c in colours {
        let hex = format!("{:02x}{:02x}{:02x}", c[0], c[1], c[2]);
        let mat = format!("{MATS}cd_fill_{hex}.material");
        let emb = fill_emb(*c);
        out.files.push((
            format!("fill_{hex}.material.bin"),
            art::fill_material(bar_stock_mat, *c)?,
        ));
        out.files
            .push((format!("fill_{hex}.emb.bin"), art::binding(BAR_NODE, &mat)));
        out.adds
            .push((mat, "GfxMaterialRes", vec![format!("fill_{hex}.material.bin")]));
        out.adds
            .push((emb, "GfxMatBindRes", vec![format!("fill_{hex}.emb.bin")]));
    }
    Ok(())
}

/// A live text node: the stock text `src` moved to its box, with its style, width, alignment and guid.
pub(super) fn text_node(src: &Node, p: &TextPlan) -> Result<Node> {
    let mut nd = idf::detached(src);
    idf::rename(&mut nd, &p.name)?;
    clear_list(&mut nd, "anims");
    idf::set_transform(
        &mut nd,
        [p.x, p.y, 0.0],
        [0.0, 0.0, 0.0, 1.0],
        [p.scale, p.scale, 1.0],
    )?;
    idf::set_param(&mut nd, "boxWidth", idf::fp32(p.box_width))?;
    idf::set_param(&mut nd, "style", Val::str(p.style))?;
    idf::set_param(&mut nd, "halign", Val::str(p.halign))?;
    idf::set_param(&mut nd, "guid", Val::str(guid(SCENE, &p.name)))?;
    Ok(nd)
}

/// A bar node: the stock bar `src` at `origin` and `rotation`, filled with its colour and driven by `harv`'s clip.
pub(super) fn bar_node(src: &Node, b: &BarPlan, harv: &Node) -> Result<Node> {
    let mut nd = idf::detached(src);
    idf::rename(&mut nd, &b.name)?;
    idf::set_transform(&mut nd, b.origin, b.rotation, [1.0; 3])?;
    set_material(&mut nd, &fill_emb(b.colour));
    idf::set_anim(
        &mut nd,
        harv,
        &format!("{COMP}lcd_display.idf/{}?context=animation", b.name),
    )?;
    Ok(nd)
}

/// The string table index of the bar `name`, given the names the table was built from and their indices.
pub(super) fn name_index(names: &[String], indices: &[i32], name: &str) -> Result<i32> {
    names
        .iter()
        .position(|n| n == name)
        .map(|i| indices[i])
        .ok_or_else(|| err(format!("{name} is not in the string table")))
}

pub(super) fn text_widget(p: &TextPlan) -> Result<Node> {
    let mut w = node::label_node(&p.name, &p.name, p.tag, Some(p.key), "", None);
    w.props_mut()?.set("colourOverride", colour_prop(p.colour));
    node::fix_ids(&mut w, Some(LCD_NODE));
    Ok(w)
}

pub(super) fn bar_widget(b: &BarPlan) -> Node {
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
    let tex = art::picture_textures(&rgba, art::PICTURE)?;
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
    out.files.push((
        "pic_material.bin".into(),
        art::picture_material(&bg_stock, art::PICTURE)?,
    ));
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
        push_colour(&mut colours, e.colour);
    }
    add_fills(&mut out, &colours, &bar_stock_mat)?;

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
        .map(|e| bar_plan(format!("tcd_b{}", e.index), e, world, ext))
        .collect();
    let texts: Vec<TextPlan> = display
        .elements
        .iter()
        .filter(|e| e.kind == Kind::Value)
        .flat_map(|e| text_plans(e, &layout::VALUE_KEYS, &format!("cd_t{}", e.index)))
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
    if text_names.is_empty() {
        return Err(err("the stock LCD scene has no texts to hide"));
    }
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
        group
            .o_mut()?
            .at_mut("children")?
            .a_mut()?
            .push(text_node(&text_src, t)?);
    }
    for b in &bars {
        group
            .o_mut()?
            .at_mut("children")?
            .a_mut()?
            .push(bar_node(&bar_src, b, &harv)?);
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
        if w.type_code() == "UILB"
            && attached(w).iter().any(|a| text_names.contains(a))
            && let Ok(props) = w.props_mut()
        {
            props.set("visible", hidden());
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

    for b in &bars {
        let idx = name_index(&bar_names, &indices, &b.name)?;
        let (temp, syst) = art::bar_clip(
            &clip_temp,
            &clip_syst,
            &b.name,
            idx,
            b.origin.map(|v| v as f32),
            b.rotation.map(|v| v as f32),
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

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_node_type_is_read_from_its_short_name() {
        let mut name = b"eNull".to_vec();
        name.resize(16, 0);
        let n = Node::Obj(swofty_formats::pkg::Obj::new(vec![(
            Val::str("typeName"),
            Node::Val(Val::raw(*b"shnm", name)),
        )]));
        assert!(is_type(&n, "eNull") && !is_type(&n, "eText"));
    }

    #[test]
    fn the_layout_sits_in_what_the_wheel_shows() {
        assert!((SCENE_W - 5.155).abs() < 0.002 && (SCENE_H - 2.9).abs() < 0.004);
        let mut art = vec![9u8; 1024 * 576 * 4];
        art[..4].copy_from_slice(&[1, 2, 3, 255]);
        let out = on_surface(&art, [7, 7, 7]);
        assert_eq!(out.len(), SURFACE_W * SURFACE_H * 4);
        let first = (50 * SURFACE_W + 84) * 4;
        assert_eq!(out[first..first + 4], [1, 2, 3, 255]);
        assert_eq!(out[first - 4..first], [7, 7, 7, 255]);
        assert_eq!(out[out.len() - 4..], [7, 7, 7, 255]);
    }

    /// In game a centred box starts half its unscaled width left of its place and is then scaled from there.
    #[test]
    fn a_centred_text_ends_up_in_the_middle_of_its_box() {
        for h in [30.0, 66.0, 240.0] {
            let (_, scale, width, x, _, halign) = text_box(0.0, h, 372.0, 280.0, Align::Center);
            assert_eq!(halign, "centre");
            let middle = x - width / 2.0 + width * scale / 2.0;
            assert!(middle.abs() < 1e-9, "{h}: {middle}");
        }
    }

    /// A right aligned box starts its whole unscaled width left of its place, and is scaled from there.
    #[test]
    fn a_right_aligned_text_ends_at_the_end_of_its_box() {
        for h in [30.0, 50.0, 156.0] {
            let (_, scale, width, x, _, halign) = text_box(0.0, h, 784.0, 200.0, Align::Right);
            assert_eq!(halign, "right");
            let end = x - width + width * scale;
            let want = SCENE_LEFT + 984.0 * SCENE_W / SCREEN_W;
            assert!((end - want).abs() < 1e-9, "{h}: {end}, not {want}");
        }
    }
}
