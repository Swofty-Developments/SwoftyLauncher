//! The version 2 LCD: one group per page with its picture and live nodes, and the alert and setting areas over
//! every page. Every drawn node sits under a template group, and each group's `visible` is a bool leaf of the
//! add-on, so a hidden group hides what is under it. The stock LCD geometry is cleared, as for version 1.

use swofty_formats::pkg::{Node, Pkg};

use super::art::{self, ACST, COMP, MATS, SCENE, err};
use super::layout::{self, Area, Element, Kind, Page, Screens};
use super::scene::{
    BAR_NODE, BG_NODE, BarPlan, Built, GROUP, GROUP_LIMIT, HARV_NODE, LCD_NODE, Matrix, TEMPLATE, TEXT_NODE,
    TextPlan, add_fills, attached, bar_extents, bar_node, bar_plan, bar_rect, bar_widget, clear_list,
    drop_params, each_mut, each_widget_mut, fill_emb, first, identity, is_type, name_index, picture_rgba,
    plan, push_colour, set_material, text_box, text_node, text_plans, text_widget, world_rotation,
};
use crate::Result;
use crate::ui::idf;
use crate::ui::node::{self, NodeExt, ObjExt};

const ALERT: &str = "cd_alert";
const SETTING: &str = "cd_setting";
/// Text boxes inside an alert (title, text) and a setting (title, value), as fractions of the area's height from its top.
const ALERT_BOXES: [(f64, f64); 2] = [(0.08, 0.42), (0.60, 0.28)];
const SETTING_BOXES: [(f64, f64); 2] = [(0.10, 0.24), (0.44, 0.46)];
const TEXT_INSET: f64 = 8.0;
/// Higher layers are drawn later, so an area lies over the pages (layers 10 to 30).
const LAYER_SETTING: u32 = 50;
const LAYER_ALERT: u32 = 60;
const LAYER_PAGE: u32 = 10;

/// The fill and text colours of the alert's eight colours, in the order of its `a_k0`..`a_k7` leaves: yellow flag,
/// safety car, red flag, blue flag, green, chequered, penalty or warning, and the others.
const ALERT_STYLES: [([u8; 3], [u8; 3]); 8] = [
    ([0xf5, 0xc4, 0x00], [0x0b, 0x0d, 0x12]),
    ([0xff, 0x8a, 0x00], [0x0b, 0x0d, 0x12]),
    ([0xd8, 0x1e, 0x1e], [0xff, 0xff, 0xff]),
    ([0x1f, 0x6f, 0xeb], [0xff, 0xff, 0xff]),
    ([0x1f, 0xa3, 0x4a], [0x0b, 0x0d, 0x12]),
    ([0xf4, 0xf4, 0xf4], [0x0b, 0x0d, 0x12]),
    ([0x00, 0x00, 0x00], [0xff, 0xff, 0xff]),
    ([0x7c, 0x3a, 0xed], [0xff, 0xff, 0xff]),
];
const SETTING_FILL: [u8; 3] = [0x14, 0x17, 0x1f];
const SETTING_TITLE: [u8; 3] = [0x9a, 0xa3, 0xb2];
const SETTING_TEXT: [u8; 3] = [0xf4, 0xf6, 0xfa];

const ALERT_TITLE: &str = "#view_model_data.hud_cardes_a_title";
const ALERT_TEXT: &str = "#view_model_data.hud_cardes_a_text";
const SETTING_TITLE_LEAF: &str = "#view_model_data.hud_cardes_s_title";
const SETTING_TEXT_LEAF: &str = "#view_model_data.hud_cardes_s_text";
const ALERT_ON: &str = "#view_model_data.hud_cardes_a_on";
const SETTING_ON: &str = "#view_model_data.hud_cardes_s_on";

fn page_name(k: usize) -> String {
    format!("cd_p{k:02}")
}

fn page_leaf(k: usize) -> String {
    format!("#view_model_data.hud_cardes_p{k:02}")
}

fn picture_name(k: usize) -> String {
    format!("{}_p{k:02}", art::PICTURE)
}

fn alert_slot(k: usize) -> String {
    format!("cd_ak{k}")
}

fn alert_leaf(k: usize) -> String {
    format!("#view_model_data.hud_cardes_a_k{k}")
}

/// A page's planned nodes: its live texts and bars, with their scene names and geometry.
struct PagePlan {
    texts: Vec<TextPlan>,
    bars: Vec<BarPlan>,
}

/// An area's planned nodes: its solid quad and its two texts.
struct AreaPlan {
    name: String,
    quad_colour: [u8; 3],
    rect: (f64, f64, f64, f64),
    texts: [TextPlan; 2],
}

struct Geo {
    world: Matrix,
    ext: ([f64; 3], [f64; 3]),
}

fn area_texts(
    name: &str,
    area: &Area,
    (title_colour, body_colour): ([u8; 3], [u8; 3]),
    (title, body): (&'static str, &'static str),
    boxes: [(f64, f64); 2],
) -> [TextPlan; 2] {
    let (x0, w) = (area.x + TEXT_INSET, area.w - 2.0 * TEXT_INSET);
    let [(top_y, top_h), (bottom_y, bottom_h)] = boxes;
    let top = text_box(
        area.y + top_y * area.h,
        top_h * area.h,
        x0,
        w,
        layout::Align::Center,
    );
    let bottom = text_box(
        area.y + bottom_y * area.h,
        bottom_h * area.h,
        x0,
        w,
        layout::Align::Center,
    );
    [
        plan(format!("{name}_t"), title, *b"stri", title_colour, top),
        plan(format!("{name}_x"), body, *b"stri", body_colour, bottom),
    ]
}

/// Builds the files and resource edits of a version 2 display. `pictures` holds each page's picture bytes, in
/// page order, or `None` for a page that is its back colour only.
pub fn build(
    screens: &Screens,
    pictures: &[Option<Vec<u8>>],
    stock: &dyn Fn(&str) -> Result<Vec<Vec<u8>>>,
    warnings: &mut Vec<String>,
) -> Result<Built> {
    let mut out = Built::default();
    let bar_stock_mat = first(
        stock(&format!("{MATS}{}", art::BAR_MATERIAL))?,
        "the bar's material",
    )?;
    let bg_stock = first(
        stock(&format!("{MATS}{}", art::BG_MATERIAL))?,
        "the picture's material",
    )?;

    let mut colours: Vec<[u8; 3]> = Vec::new();
    for page in &screens.pages {
        for e in page.elements.iter().filter(|e| e.kind == Kind::Bar) {
            push_colour(&mut colours, e.colour);
        }
    }
    if screens.alert.is_some() {
        for (fill, _) in ALERT_STYLES {
            push_colour(&mut colours, fill);
        }
    }
    if screens.setting.is_some() {
        push_colour(&mut colours, SETTING_FILL);
    }
    add_fills(&mut out, &colours, &bar_stock_mat)?;

    for (k, page) in screens.pages.iter().enumerate() {
        let name = picture_name(k);
        let rgba = match pictures.get(k).and_then(|p| p.as_deref()) {
            Some(bytes) => picture_rgba(Some(bytes), page.back, &mut Vec::new())
                .map_err(|e| err(format!("{}: {e}", page.label)))?,
            None => {
                warnings.push(format!(
                    "{}: no picture: the page is its back colour only; boxes, bar tracks and static text need a picture",
                    page.label
                ));
                picture_rgba(None, page.back, &mut Vec::new())?
            }
        };
        let tex = art::picture_textures(&rgba, &name)?;
        let pic_material = format!("{MATS}{name}.material");
        let pic_emb = format!("{COMP}{name}.emb?context=default");
        let file = |s: &str| format!("p{k:02}_{s}.bin");
        out.files.push((file("head"), tex.surface_fragments[0].clone()));
        out.files.push((file("pixels"), tex.surface_fragments[1].clone()));
        out.files.push((file("view"), tex.view_fragment.clone()));
        out.files
            .push((file("material"), art::picture_material(&bg_stock, &name)?));
        out.files
            .push((file("emb"), art::binding(BG_NODE, &pic_material)));
        out.adds.push((
            tex.surface_name.clone(),
            "GfxSurfaceRes",
            vec![file("head"), file("pixels")],
        ));
        out.adds
            .push((tex.view_name.clone(), "GfxSRVResource", vec![file("view")]));
        out.adds
            .push((pic_material, "GfxMaterialRes", vec![file("material")]));
        out.adds.push((pic_emb, "GfxMatBindRes", vec![file("emb")]));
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
    let geo = Geo {
        world,
        ext: bar_extents(&bar_src)?,
    };

    let pages: Vec<PagePlan> = screens
        .pages
        .iter()
        .enumerate()
        .map(|(k, page)| plan_page(k, page, &geo))
        .collect();
    let alert: Vec<AreaPlan> = match screens.alert {
        Some(area) => ALERT_STYLES
            .iter()
            .enumerate()
            .map(|(k, (fill, text))| {
                let name = alert_slot(k);
                AreaPlan {
                    texts: area_texts(
                        &name,
                        &area,
                        (*text, *text),
                        (ALERT_TITLE, ALERT_TEXT),
                        ALERT_BOXES,
                    ),
                    name,
                    quad_colour: *fill,
                    rect: (area.x, area.y, area.w, area.h),
                }
            })
            .collect(),
        None => Vec::new(),
    };
    let setting = screens.setting.map(|area| AreaPlan {
        name: SETTING.to_owned(),
        quad_colour: SETTING_FILL,
        rect: (area.x, area.y, area.w, area.h),
        texts: area_texts(
            SETTING,
            &area,
            (SETTING_TITLE, SETTING_TEXT),
            (SETTING_TITLE_LEAF, SETTING_TEXT_LEAF),
            SETTING_BOXES,
        ),
    });

    let mut bar_names: Vec<String> = pages
        .iter()
        .flat_map(|p| p.bars.iter().map(|b| b.name.clone()))
        .collect();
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
            text_names.push(idf::elem_name(n).to_owned());
        }
    });
    if text_names.is_empty() {
        return Err(err("the stock LCD scene has no texts to hide"));
    }
    each_mut(root, &mut |n| {
        if is_type(n, "eNull") {
            clear_list(n, "geoms");
        }
    });

    let container = |name: &str, layer: u32, kids: Vec<Node>| -> Result<Node> {
        let mut g = idf::detached(&bg);
        idf::rename(&mut g, name)?;
        clear_list(&mut g, "geoms");
        clear_list(&mut g, "anims");
        clear_list(&mut g, "children");
        drop_params(&mut g, &["maxExtents", "minExtents"]);
        idf::set_transform(&mut g, [0.0; 3], [0.0, 0.0, 0.0, 1.0], [1.0; 3])?;
        idf::set_param(&mut g, "eLayer.layer", idf::si32(layer as i32))?;
        g.o_mut()?.at_mut("children")?.a_mut()?.extend(kids);
        Ok(g)
    };
    let quad = |name: &str, rect: (f64, f64, f64, f64), colour: [u8; 3], layer: u32| -> Result<Node> {
        let mut nd = idf::detached(&bar_src);
        idf::rename(&mut nd, name)?;
        clear_list(&mut nd, "anims");
        let (origin, rotation, full) = bar_rect(rect, geo.world, geo.ext);
        idf::set_transform(&mut nd, origin, rotation, full)?;
        set_material(&mut nd, &fill_emb(colour));
        idf::set_param(&mut nd, "eLayer.layer", idf::si32(layer as i32))?;
        Ok(nd)
    };

    let mut page_groups = Vec::new();
    for (k, p) in pages.iter().enumerate() {
        let mut pic = idf::detached(&bg);
        idf::rename(&mut pic, &format!("{}_pic", page_name(k)))?;
        clear_list(&mut pic, "anims");
        set_material(
            &mut pic,
            &format!("{COMP}{}.emb?context=default", picture_name(k)),
        );
        let mut kids = vec![pic];
        for t in &p.texts {
            kids.push(text_node(&text_src, t)?);
        }
        for b in &p.bars {
            kids.push(bar_node(&bar_src, b, &harv)?);
        }
        page_groups.push(container(&page_name(k), LAYER_PAGE, kids)?);
    }
    let mut alert_groups = Vec::new();
    for a in &alert {
        let mut kids = vec![quad(
            &format!("{}_q", a.name),
            a.rect,
            a.quad_colour,
            LAYER_ALERT,
        )?];
        for t in &a.texts {
            kids.push(layered(text_node(&text_src, t)?, LAYER_ALERT + 1)?);
        }
        alert_groups.push(container(&a.name, LAYER_ALERT, kids)?);
    }
    let mut area_groups = Vec::new();
    if !alert_groups.is_empty() {
        area_groups.push(container(ALERT, LAYER_ALERT, alert_groups)?);
    }
    if let Some(s) = &setting {
        let mut kids = vec![quad(
            &format!("{}_q", s.name),
            s.rect,
            s.quad_colour,
            LAYER_SETTING,
        )?];
        for t in &s.texts {
            kids.push(layered(text_node(&text_src, t)?, LAYER_SETTING + 1)?);
        }
        area_groups.push(container(SETTING, LAYER_SETTING, kids)?);
    }

    let mut group = container(GROUP, LAYER_PAGE, Vec::new())?;
    {
        let kids = group.o_mut()?.at_mut("children")?.a_mut()?;
        kids.extend(page_groups);
        kids.extend(area_groups);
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
            props.set("visible", node::bool_prop(false, None, false));
        }
    });

    let mut widgets = Vec::new();
    for (k, p) in pages.iter().enumerate() {
        let name = page_name(k);
        let mut w = node::visible_node(&name, &name, k == 0, Some(&page_leaf(k)), false);
        let mut kids = vec![node::group_node(
            &format!("{name}_pic"),
            vec![],
            &[&format!("{name}_pic")],
            vec![],
        )];
        for t in &p.texts {
            kids.push(text_widget(t)?);
        }
        for b in &p.bars {
            kids.push(bar_widget(b));
        }
        w.slot_mut(node::CHILDREN)?.extend(kids);
        widgets.push(w);
    }
    if !alert.is_empty() {
        let mut slots = Vec::new();
        for (k, a) in alert.iter().enumerate() {
            let mut w = node::visible_node(&a.name, &a.name, false, Some(&alert_leaf(k)), false);
            let mut kids = vec![node::group_node(
                &format!("{}_q", a.name),
                vec![],
                &[&format!("{}_q", a.name)],
                vec![],
            )];
            for t in &a.texts {
                kids.push(text_widget(t)?);
            }
            w.slot_mut(node::CHILDREN)?.extend(kids);
            slots.push(w);
        }
        let mut w = node::visible_node(ALERT, ALERT, false, Some(ALERT_ON), false);
        w.slot_mut(node::CHILDREN)?.extend(slots);
        widgets.push(w);
    }
    if let Some(s) = &setting {
        let mut kids = vec![node::group_node(
            &format!("{}_q", s.name),
            vec![],
            &[&format!("{}_q", s.name)],
            vec![],
        )];
        for t in &s.texts {
            kids.push(text_widget(t)?);
        }
        let mut w = node::visible_node(SETTING, SETTING, false, Some(SETTING_ON), false);
        w.slot_mut(node::CHILDREN)?.extend(kids);
        widgets.push(w);
    }
    for w in &mut widgets {
        node::fix_ids(w, Some(LCD_NODE));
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

    for p in &pages {
        for b in &p.bars {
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
    }
    Ok(out)
}

fn layered(mut n: Node, layer: u32) -> Result<Node> {
    idf::set_param(&mut n, "eLayer.layer", idf::si32(layer as i32))?;
    Ok(n)
}

fn plan_page(k: usize, page: &Page, geo: &Geo) -> PagePlan {
    let mut texts = Vec::new();
    let mut bars = Vec::new();
    for e in &page.elements {
        match e.kind {
            Kind::Value => texts.extend(text_plans(e, &layout::VALUE_KEYS_V2, &text_stem(k, e))),
            Kind::Bar => bars.push(bar_plan(
                format!("tcd_p{k:02}_b{}", e.index),
                e,
                geo.world,
                geo.ext,
            )),
            Kind::Text | Kind::Box => {}
        }
    }
    PagePlan { texts, bars }
}

fn text_stem(k: usize, e: &Element) -> String {
    format!("cd_p{k:02}_t{}", e.index)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn close(a: f64, b: f64) -> bool {
        (a - b).abs() < 1e-9
    }

    fn check(plans: &[TextPlan; 2], area: &Area, boxes: [(f64, f64); 2]) {
        for (plan, (top, h)) in plans.iter().zip(boxes) {
            let want = text_box(
                area.y + top * area.h,
                h * area.h,
                area.x + TEXT_INSET,
                area.w - 2.0 * TEXT_INSET,
                layout::Align::Center,
            );
            let (_, scale, box_width, x, y, halign) = want;
            assert!(close(plan.scale, scale), "{}", plan.name);
            assert!(close(plan.box_width, box_width), "{}", plan.name);
            assert!(close(plan.x, x), "{}", plan.name);
            assert!(close(plan.y, y), "{}", plan.name);
            assert_eq!(plan.halign, halign);
        }
    }

    #[test]
    fn alert_and_setting_texts_sit_in_their_four_boxes() {
        let alert = Area {
            x: 300.0,
            y: 200.0,
            w: 424.0,
            h: 120.0,
        };
        let plans = area_texts("cd_ak0", &alert, ([1, 2, 3], [4, 5, 6]), ("T", "B"), ALERT_BOXES);
        check(&plans, &alert, ALERT_BOXES);
        assert_eq!(ALERT_BOXES, [(0.08, 0.42), (0.60, 0.28)]);

        let setting = Area {
            x: 300.0,
            y: 340.0,
            w: 424.0,
            h: 90.0,
        };
        let plans = area_texts(
            "cd_setting",
            &setting,
            ([1, 2, 3], [4, 5, 6]),
            ("T", "B"),
            SETTING_BOXES,
        );
        check(&plans, &setting, SETTING_BOXES);
        assert_eq!(SETTING_BOXES, [(0.10, 0.24), (0.44, 0.46)]);
    }
}
