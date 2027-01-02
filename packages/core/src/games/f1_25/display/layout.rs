//! The editor's display object, read and checked: the screen's background colour and its elements.

use serde_json::Value;

use swofty_addon::ops::{MAX_ELEMENTS, PICTURE_HEIGHT, PICTURE_WIDTH};

/// The largest layout file the op reads.
pub const MAX_LAYOUT_BYTES: usize = 512 * 1024;

const TOP_KEYS: [&str; 3] = ["version", "back", "elements"];
const ELEMENT_KEYS: [&str; 10] = [
    "kind", "x", "y", "w", "h", "colour", "value", "text", "align", "round",
];
const SCREENS_TOP_KEYS: [&str; 4] = ["version", "screens", "alert", "setting"];
const SCREEN_KEYS: [&str; 5] = ["back", "elements", "picture", "safety", "red"];
const VARIANT_KEYS: [&str; 3] = ["back", "elements", "picture"];

/// The layout version that holds screens, pages and areas.
pub const VERSION_TWO: u64 = 2;
pub const MAX_SCREENS: usize = 5;
/// The live elements a page may hold: its group takes one child for its picture as well.
pub const PAGE_LIVE_MAX: usize = MAX_ELEMENTS - 1;

/// The values a `value` element may show, and the F1 25 key each one reads. A key of `None` is a value the game
/// has no UI binding for; the element is left out with a warning.
pub const VALUE_KEYS: [(&str, Option<(&str, &str)>); 18] = [
    ("gear", Some(("current_gear", "stri"))),
    ("speed", Some(("speed_str", "stri"))),
    ("rpm", Some(("revs_str", "stri"))),
    ("delta", Some(("split_text", "stri"))),
    ("lap", Some(("current_lap_time", "stri"))),
    ("last", Some(("previous_pill.pill_time_text", "stri"))),
    ("best", Some(("best_pill.pill_time_text", "stri"))),
    ("position", Some(("current_car.position", "ui32"))),
    ("laps", Some(("current_car.lap", "si32"))),
    ("battery", Some(("battery_%", "stri"))),
    ("ers", Some(("ers_state_text", "stri"))),
    ("fuel", Some(("laps_of_fuel_format", "stri"))),
    ("tyreFL", Some(("front_left_tyre_temp_formatted", "stri"))),
    ("tyreFR", Some(("front_right_tyre_temp_formatted", "stri"))),
    ("tyreRL", Some(("rear_left_tyre_temp_formatted", "stri"))),
    ("tyreRR", Some(("rear_right_tyre_temp_formatted", "stri"))),
    ("bias", None),
    ("diff", None),
];

/// The values a version 2 layout may show: the version 1 values, with the ones the stock LCD has no binding for (the
/// revs, last and best lap, ERS mode, bias and differential) read from the add-on's own leaves, and the live values the add-on writes (`view_model_data.hud_cardes_v_<value>`, text).
pub const VALUE_KEYS_V2: [(&str, Option<(&str, &str)>); 42] = [
    ("gear", Some(("current_gear", "stri"))),
    ("speed", Some(("speed_str", "stri"))),
    ("rpm", Some((ADD_ON_VALUE_RPM, "stri"))),
    ("delta", Some(("split_text", "stri"))),
    ("lap", Some(("current_lap_time", "stri"))),
    ("last", Some((ADD_ON_VALUE_LAST, "stri"))),
    ("best", Some((ADD_ON_VALUE_BEST, "stri"))),
    ("position", Some(("current_car.position", "ui32"))),
    ("laps", Some(("current_car.lap", "si32"))),
    ("battery", Some(("battery_%", "stri"))),
    ("ers", Some((ADD_ON_VALUE_ERS, "stri"))),
    ("fuel", Some(("laps_of_fuel_format", "stri"))),
    ("tyreFL", Some(("front_left_tyre_temp_formatted", "stri"))),
    ("tyreFR", Some(("front_right_tyre_temp_formatted", "stri"))),
    ("tyreRL", Some(("rear_left_tyre_temp_formatted", "stri"))),
    ("tyreRR", Some(("rear_right_tyre_temp_formatted", "stri"))),
    ("bias", Some((ADD_ON_VALUE_BIAS, "stri"))),
    ("diff", Some((ADD_ON_VALUE_DIFF, "stri"))),
    ("ahead", Some((ADD_ON_VALUE_AHEAD, "stri"))),
    ("behind", Some((ADD_ON_VALUE_BEHIND, "stri"))),
    ("aheadName", Some((ADD_ON_VALUE_AHEAD_NAME, "stri"))),
    ("behindName", Some((ADD_ON_VALUE_BEHIND_NAME, "stri"))),
    ("tyre", Some((ADD_ON_VALUE_TYRE, "stri"))),
    ("tyreAge", Some((ADD_ON_VALUE_TYRE_AGE, "stri"))),
    ("wearFL", Some((ADD_ON_VALUE_WEAR_FL, "stri"))),
    ("wearFR", Some((ADD_ON_VALUE_WEAR_FR, "stri"))),
    ("wearRL", Some((ADD_ON_VALUE_WEAR_RL, "stri"))),
    ("wearRR", Some((ADD_ON_VALUE_WEAR_RR, "stri"))),
    ("brakeFL", Some((ADD_ON_VALUE_BRAKE_FL, "stri"))),
    ("brakeFR", Some((ADD_ON_VALUE_BRAKE_FR, "stri"))),
    ("brakeRL", Some((ADD_ON_VALUE_BRAKE_RL, "stri"))),
    ("brakeRR", Some((ADD_ON_VALUE_BRAKE_RR, "stri"))),
    ("throttle", Some((ADD_ON_VALUE_THROTTLE, "stri"))),
    ("brake", Some((ADD_ON_VALUE_BRAKE, "stri"))),
    ("flag", Some((ADD_ON_VALUE_FLAG, "stri"))),
    ("safetyDelta", Some((ADD_ON_VALUE_SAFETY_DELTA, "stri"))),
    ("sector1", Some((ADD_ON_VALUE_SECTOR1, "stri"))),
    ("sector2", Some((ADD_ON_VALUE_SECTOR2, "stri"))),
    ("sector3", Some((ADD_ON_VALUE_SECTOR3, "stri"))),
    ("pitTime", Some((ADD_ON_VALUE_PIT_TIME, "stri"))),
    ("speedMph", Some((ADD_ON_VALUE_SPEED_MPH, "stri"))),
    ("left", Some((ADD_ON_VALUE_LEFT, "stri"))),
];

/// The add-on's leaves under `view_model_data`, as the bindings name them.
pub const ADD_ON_VALUE_BIAS: &str = "#view_model_data.hud_cardes_v_bias";
pub const ADD_ON_VALUE_DIFF: &str = "#view_model_data.hud_cardes_v_diff";
pub const ADD_ON_VALUE_AHEAD: &str = "#view_model_data.hud_cardes_v_ahead";
pub const ADD_ON_VALUE_BEHIND: &str = "#view_model_data.hud_cardes_v_behind";
pub const ADD_ON_VALUE_AHEAD_NAME: &str = "#view_model_data.hud_cardes_v_aheadName";
pub const ADD_ON_VALUE_BEHIND_NAME: &str = "#view_model_data.hud_cardes_v_behindName";
pub const ADD_ON_VALUE_TYRE: &str = "#view_model_data.hud_cardes_v_tyre";
pub const ADD_ON_VALUE_TYRE_AGE: &str = "#view_model_data.hud_cardes_v_tyreAge";
pub const ADD_ON_VALUE_WEAR_FL: &str = "#view_model_data.hud_cardes_v_wearFL";
pub const ADD_ON_VALUE_WEAR_FR: &str = "#view_model_data.hud_cardes_v_wearFR";
pub const ADD_ON_VALUE_WEAR_RL: &str = "#view_model_data.hud_cardes_v_wearRL";
pub const ADD_ON_VALUE_WEAR_RR: &str = "#view_model_data.hud_cardes_v_wearRR";
pub const ADD_ON_VALUE_BRAKE_FL: &str = "#view_model_data.hud_cardes_v_brakeFL";
pub const ADD_ON_VALUE_BRAKE_FR: &str = "#view_model_data.hud_cardes_v_brakeFR";
pub const ADD_ON_VALUE_BRAKE_RL: &str = "#view_model_data.hud_cardes_v_brakeRL";
pub const ADD_ON_VALUE_BRAKE_RR: &str = "#view_model_data.hud_cardes_v_brakeRR";
pub const ADD_ON_VALUE_THROTTLE: &str = "#view_model_data.hud_cardes_v_throttle";
pub const ADD_ON_VALUE_BRAKE: &str = "#view_model_data.hud_cardes_v_brake";
pub const ADD_ON_VALUE_FLAG: &str = "#view_model_data.hud_cardes_v_flag";
pub const ADD_ON_VALUE_SAFETY_DELTA: &str = "#view_model_data.hud_cardes_v_safetyDelta";
pub const ADD_ON_VALUE_SECTOR1: &str = "#view_model_data.hud_cardes_v_sector1";
pub const ADD_ON_VALUE_SECTOR2: &str = "#view_model_data.hud_cardes_v_sector2";
pub const ADD_ON_VALUE_SECTOR3: &str = "#view_model_data.hud_cardes_v_sector3";
pub const ADD_ON_VALUE_PIT_TIME: &str = "#view_model_data.hud_cardes_v_pitTime";
pub const ADD_ON_VALUE_SPEED_MPH: &str = "#view_model_data.hud_cardes_v_speedMph";
pub const ADD_ON_VALUE_LEFT: &str = "#view_model_data.hud_cardes_v_left";
pub const ADD_ON_VALUE_RPM: &str = "#view_model_data.hud_cardes_v_rpm";
pub const ADD_ON_VALUE_LAST: &str = "#view_model_data.hud_cardes_v_last";
pub const ADD_ON_VALUE_BEST: &str = "#view_model_data.hud_cardes_v_best";
pub const ADD_ON_VALUE_ERS: &str = "#view_model_data.hud_cardes_v_ers";

/// The laps value is two texts: the lap the car is on (`current_car.lap`) and the race's lap total.
pub const LAPS: &str = "laps";
pub const LAP_TOTAL: &str = "#session.number_of_laps";

/// The value a `bar` element reads: its fill, the ERS store.
pub const BAR_KEY: &str = "ers_stored";
pub const BAR_VALUE: &str = "battery";

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Kind {
    Value,
    Text,
    Box,
    Bar,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Align {
    Left,
    Center,
    Right,
}

#[derive(Debug, Clone, PartialEq)]
pub struct Element {
    pub index: usize,
    pub kind: Kind,
    pub x: f64,
    pub y: f64,
    pub w: f64,
    pub h: f64,
    /// `#rrggbb` as RGB bytes.
    pub colour: [u8; 3],
    pub align: Align,
    pub round: f64,
    /// The value an element shows, for `value` and `bar`.
    pub value: Option<String>,
    pub text: Option<String>,
}

#[derive(Debug, Clone, PartialEq)]
pub struct Display {
    pub back: [u8; 3],
    pub elements: Vec<Element>,
}

/// What reading a layout leaves: the display, and the warnings of what was skipped.
#[derive(Debug, Clone, PartialEq)]
pub struct Read {
    pub display: Display,
    pub warnings: Vec<String>,
}

pub fn hex_rgb(s: &str) -> Option<[u8; 3]> {
    let h = s.strip_prefix('#')?;
    if h.len() != 6 || !h.bytes().all(|c| c.is_ascii_hexdigit()) {
        return None;
    }
    let b = |i: usize| u8::from_str_radix(&h[i..i + 2], 16).ok();
    Some([b(0)?, b(2)?, b(4)?])
}

fn number(v: &Value) -> Option<f64> {
    v.as_f64().filter(|n| n.is_finite())
}

pub type Keys = [(&'static str, Option<(&'static str, &'static str)>)];

fn element(
    index: usize,
    v: &Value,
    keys: &Keys,
    warnings: &mut Vec<String>,
) -> Result<Option<Element>, String> {
    let o = v
        .as_object()
        .ok_or_else(|| format!("element {index} is not an object"))?;
    for k in o.keys() {
        if !ELEMENT_KEYS.contains(&k.as_str()) {
            warnings.push(format!("element {index}: unknown key {k:?} skipped"));
        }
    }
    let kind = match o.get("kind").and_then(Value::as_str) {
        Some("value") => Kind::Value,
        Some("text") => Kind::Text,
        Some("box") => Kind::Box,
        Some("bar") => Kind::Bar,
        other => {
            return Err(format!(
                "element {index}: kind {other:?} is not value, text, box or bar"
            ));
        }
    };
    let num = |key: &str| -> Result<f64, String> {
        o.get(key)
            .and_then(number)
            .ok_or_else(|| format!("element {index}: {key} is not a number"))
    };
    let (x, y, w, h) = (num("x")?, num("y")?, num("w")?, num("h")?);
    if x < 0.0
        || y < 0.0
        || w <= 0.0
        || h <= 0.0
        || x + w > PICTURE_WIDTH as f64
        || y + h > PICTURE_HEIGHT as f64
    {
        return Err(format!(
            "element {index}: its box {x},{y} {w} x {h} must lie inside the {PICTURE_WIDTH} x {PICTURE_HEIGHT} screen"
        ));
    }
    let colour = match o.get("colour") {
        None => [255, 255, 255],
        Some(c) => c
            .as_str()
            .and_then(hex_rgb)
            .ok_or_else(|| format!("element {index}: colour must be #rrggbb"))?,
    };
    let align = match o.get("align").and_then(Value::as_str).unwrap_or("center") {
        "left" => Align::Left,
        "center" => Align::Center,
        "right" => Align::Right,
        other => {
            return Err(format!(
                "element {index}: align {other:?} is not left, center or right"
            ));
        }
    };
    let round = match o.get("round") {
        None => 0.0,
        Some(r) => number(r)
            .filter(|r| *r >= 0.0)
            .ok_or_else(|| format!("element {index}: round must be a number of at least 0"))?,
    };
    let value = o.get("value").and_then(Value::as_str).map(str::to_owned);
    let text = o.get("text").and_then(Value::as_str).map(str::to_owned);
    match kind {
        Kind::Value => {
            let name = value
                .clone()
                .ok_or_else(|| format!("element {index}: a value element names its value"))?;
            match keys.iter().find(|(n, _)| *n == name) {
                None => {
                    warnings.push(format!(
                        "element {index}: value {name:?} is not a value of the display, skipped"
                    ));
                    return Ok(None);
                }
                Some((_, None)) => {
                    warnings.push(format!(
                        "element {index}: value {name:?} has no UI binding in the game, skipped"
                    ));
                    return Ok(None);
                }
                Some(_) => {}
            }
        }
        Kind::Bar => {
            let name = value.clone().unwrap_or_else(|| BAR_VALUE.to_owned());
            if name != BAR_VALUE {
                warnings.push(format!(
                    "element {index}: bar {name:?} has no fill in the game, skipped"
                ));
                return Ok(None);
            }
        }
        Kind::Text | Kind::Box => {}
    }
    Ok(Some(Element {
        index,
        kind,
        x,
        y,
        w,
        h,
        colour,
        align,
        round,
        value: match kind {
            Kind::Bar => Some(value.unwrap_or_else(|| BAR_VALUE.to_owned())),
            _ => value,
        },
        text,
    }))
}

/// Reads and checks a version 1 layout file. Unknown keys and values with no binding are skipped with a warning;
/// anything that would put the screen out of bounds, or a colour that is not `#rrggbb`, refuses the whole layout.
pub fn read(text: &str) -> Result<Read, String> {
    match read_any(text)? {
        Layout::One(r) => Ok(r),
        Layout::Screens(_) => Err("a version 2 layout holds screens; read it as one".to_owned()),
    }
}

/// What a layout file holds: one display (version 1), or screens with their pages and areas (version 2).
#[derive(Debug, Clone, PartialEq)]
pub enum Layout {
    One(Read),
    Screens(Screens),
}

/// A box on the screen in pixels, as the alert and setting areas take it.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Area {
    pub x: f64,
    pub y: f64,
    pub w: f64,
    pub h: f64,
}

/// One page of the version 2 layout: a screen, or one of its safety or red variants.
#[derive(Debug, Clone, PartialEq)]
pub struct Page {
    pub label: String,
    pub back: [u8; 3],
    pub elements: Vec<Element>,
    /// The name the layout gives the page's picture; the op looks it up in its `pictures`.
    pub picture: Option<String>,
}

/// A version 2 layout: its pages in reading order, and the areas over every page.
#[derive(Debug, Clone, PartialEq)]
pub struct Screens {
    pub pages: Vec<Page>,
    pub alert: Option<Area>,
    pub setting: Option<Area>,
    pub warnings: Vec<String>,
}

/// Reads a layout file of either version. A file with no `version` is version 1.
pub fn read_any(text: &str) -> Result<Layout, String> {
    if text.len() > MAX_LAYOUT_BYTES {
        return Err(format!("the layout is over {MAX_LAYOUT_BYTES} bytes"));
    }
    let v: Value = serde_json::from_str(text).map_err(|e| format!("the layout is not JSON: {e}"))?;
    let o = v.as_object().ok_or("the layout is not an object")?;
    match o.get("version").map(Value::as_u64) {
        None | Some(Some(1)) => read_one(o).map(Layout::One),
        Some(Some(VERSION_TWO)) => read_screens(o).map(Layout::Screens),
        Some(other) => Err(format!(
            "version {} is not a layout version this launcher reads (1 or 2)",
            other.map_or_else(|| "?".to_owned(), |n| n.to_string())
        )),
    }
}

fn hex_or(
    o: &serde_json::Map<String, Value>,
    key: &str,
    fallback: [u8; 3],
    at: &str,
) -> Result<[u8; 3], String> {
    match o.get(key) {
        None => Ok(fallback),
        Some(b) => b
            .as_str()
            .and_then(hex_rgb)
            .ok_or_else(|| format!("{at}back must be #rrggbb")),
    }
}

fn read_one(o: &serde_json::Map<String, Value>) -> Result<Read, String> {
    let mut warnings = Vec::new();
    for k in o.keys() {
        if !TOP_KEYS.contains(&k.as_str()) {
            warnings.push(format!("layout: unknown key {k:?} skipped"));
        }
    }
    let back = hex_or(o, "back", [0, 0, 0], "")?;
    let items = o
        .get("elements")
        .and_then(Value::as_array)
        .ok_or("elements must be a list")?;
    let mut elements = Vec::new();
    for (i, e) in items.iter().enumerate() {
        if let Some(el) = element(i, e, &VALUE_KEYS, &mut warnings)? {
            elements.push(el);
        }
    }
    let live = live_count(&elements);
    if live > MAX_ELEMENTS {
        return Err(format!(
            "{live} live elements; a layout holds at most {MAX_ELEMENTS}"
        ));
    }
    Ok(Read {
        display: Display { back, elements },
        warnings,
    })
}

fn live_count(elements: &[Element]) -> usize {
    elements
        .iter()
        .map(|e| match (e.kind, e.value.as_deref()) {
            (Kind::Value, Some(LAPS)) => 2,
            (Kind::Value | Kind::Bar, _) => 1,
            _ => 0,
        })
        .sum()
}

fn area(o: &serde_json::Map<String, Value>, key: &str) -> Result<Option<Area>, String> {
    let Some(v) = o.get(key) else {
        return Ok(None);
    };
    let a = v
        .as_object()
        .ok_or_else(|| format!("{key} must be an object with x, y, w and h"))?;
    let n = |k: &str| -> Result<f64, String> {
        a.get(k)
            .and_then(number)
            .ok_or_else(|| format!("{key}.{k} is not a number"))
    };
    let (x, y, w, h) = (n("x")?, n("y")?, n("w")?, n("h")?);
    if x < 0.0
        || y < 0.0
        || w <= 0.0
        || h <= 0.0
        || x + w > PICTURE_WIDTH as f64
        || y + h > PICTURE_HEIGHT as f64
    {
        return Err(format!(
            "{key} box {x},{y} {w} x {h} must lie inside the {PICTURE_WIDTH} x {PICTURE_HEIGHT} screen"
        ));
    }
    Ok(Some(Area { x, y, w, h }))
}

fn page(
    label: String,
    o: &serde_json::Map<String, Value>,
    inherited: [u8; 3],
    allowed: &[&str],
    warnings: &mut Vec<String>,
) -> Result<Page, String> {
    for k in o.keys() {
        if !allowed.contains(&k.as_str()) {
            warnings.push(format!("{label}: unknown key {k:?} skipped"));
        }
    }
    let back = hex_or(o, "back", inherited, &format!("{label}: "))?;
    let items = o
        .get("elements")
        .and_then(Value::as_array)
        .ok_or_else(|| format!("{label}: elements must be a list"))?;
    let mut elements = Vec::new();
    for (i, e) in items.iter().enumerate() {
        let el = element(i, e, &VALUE_KEYS_V2, warnings).map_err(|e| format!("{label}: {e}"))?;
        elements.extend(el);
    }
    let live = live_count(&elements);
    if live > PAGE_LIVE_MAX {
        return Err(format!(
            "{label} has {live} live elements; a page holds at most {PAGE_LIVE_MAX} (its group takes 64 children, one of them its picture)"
        ));
    }
    let picture = match o.get("picture") {
        None => None,
        Some(p) => Some(
            p.as_str()
                .filter(|s| !s.is_empty())
                .ok_or_else(|| format!("{label}: picture must be a file name"))?
                .to_owned(),
        ),
    };
    Ok(Page {
        label,
        back,
        elements,
        picture,
    })
}

fn read_screens(o: &serde_json::Map<String, Value>) -> Result<Screens, String> {
    let mut warnings = Vec::new();
    for k in o.keys() {
        if !SCREENS_TOP_KEYS.contains(&k.as_str()) {
            warnings.push(format!("layout: unknown key {k:?} skipped"));
        }
    }
    let list = o
        .get("screens")
        .and_then(Value::as_array)
        .ok_or("screens must be a list")?;
    if list.is_empty() || list.len() > MAX_SCREENS {
        return Err(format!(
            "the layout holds {} screens; it takes 1 to {MAX_SCREENS}",
            list.len()
        ));
    }
    let mut pages = Vec::new();
    for (s, sv) in list.iter().enumerate() {
        let label = format!("screen {s}");
        let so = sv
            .as_object()
            .ok_or_else(|| format!("{label} is not an object"))?;
        pages.push(page(label.clone(), so, [0, 0, 0], &SCREEN_KEYS, &mut warnings)?);
        let back = pages.last().map_or([0, 0, 0], |p| p.back);
        for variant in ["safety", "red"] {
            let Some(vv) = so.get(variant) else { continue };
            let label = format!("{label} ({variant})");
            let vo = vv
                .as_object()
                .ok_or_else(|| format!("{label} is not an object"))?;
            if ["safety", "red"].iter().any(|n| vo.contains_key(*n)) {
                return Err(format!("{label} holds no variants of its own"));
            }
            pages.push(page(label, vo, back, &VARIANT_KEYS, &mut warnings)?);
        }
    }
    Ok(Screens {
        pages,
        alert: area(o, "alert")?,
        setting: area(o, "setting")?,
        warnings,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_the_race_like_layout_and_skips_unbound_values() {
        let text = r##"{"back":"#06070a","elements":[
            {"kind":"box","x":372,"y":116,"w":280,"h":300,"colour":"#14171f","round":12},
            {"kind":"value","value":"gear","x":372,"y":126,"w":280,"h":280,"colour":"#f4f6fa"},
            {"kind":"value","value":"bias","x":40,"y":200,"w":200,"h":40},
            {"kind":"bar","value":"battery","x":40,"y":508,"w":944,"h":32,"colour":"#f4c542"}
        ],"extra":1}"##;
        let r = read(text).unwrap();
        assert_eq!(r.display.back, [6, 7, 10]);
        assert_eq!(r.display.elements.len(), 3);
        assert_eq!(r.display.elements[0].colour, [0x14, 0x17, 0x1f]);
        assert_eq!(r.display.elements[2].value.as_deref(), Some("battery"));
        assert!(r.warnings.iter().any(|w| w.contains("extra")));
        assert!(r.warnings.iter().any(|w| w.contains("bias")));
    }

    #[test]
    fn refuses_bad_colours_bounds_and_counts() {
        let colour = r#"{"elements":[{"kind":"box","x":0,"y":0,"w":10,"h":10,"colour":"red"}]}"#;
        assert!(read(colour).unwrap_err().contains("#rrggbb"));
        let bounds = r#"{"elements":[{"kind":"box","x":1000,"y":0,"w":100,"h":10}]}"#;
        assert!(read(bounds).unwrap_err().contains("inside"));
        let many: String = (0..65)
            .map(|_| r#"{"kind":"value","value":"gear","x":0,"y":0,"w":10,"h":10}"#)
            .collect::<Vec<_>>()
            .join(",");
        assert!(
            read(&format!(r#"{{"elements":[{many}]}}"#))
                .unwrap_err()
                .contains("at most 64")
        );
        assert!(read("[]").is_err());
        assert!(read(&"x".repeat(MAX_LAYOUT_BYTES + 1)).is_err());
    }

    fn screens_of(text: &str) -> Screens {
        match read_any(text).unwrap() {
            Layout::Screens(s) => s,
            other => panic!("not screens: {other:?}"),
        }
    }

    #[test]
    fn reads_one_screen_with_its_picture_and_areas() {
        let text = r##"{"version":2,"screens":[{"back":"#06070a","picture":"display-0.png","elements":[
            {"kind":"value","value":"gear","x":372,"y":126,"w":280,"h":280},
            {"kind":"value","value":"bias","x":40,"y":200,"w":200,"h":40},
            {"kind":"value","value":"brakeFL","x":40,"y":260,"w":200,"h":40},
            {"kind":"bar","value":"battery","x":40,"y":508,"w":944,"h":32}]}],
            "alert":{"x":300,"y":200,"w":424,"h":120},"setting":{"x":300,"y":340,"w":424,"h":90}}"##;
        let s = screens_of(text);
        assert_eq!(s.pages.len(), 1);
        assert_eq!(s.pages[0].label, "screen 0");
        assert_eq!(s.pages[0].picture.as_deref(), Some("display-0.png"));
        assert_eq!(s.pages[0].back, [6, 7, 10]);
        assert_eq!(s.pages[0].elements.len(), 4);
        assert_eq!(
            s.alert,
            Some(Area {
                x: 300.0,
                y: 200.0,
                w: 424.0,
                h: 120.0
            })
        );
        assert!(s.setting.is_some());
        assert!(s.warnings.is_empty(), "{:?}", s.warnings);
    }

    #[test]
    fn reads_five_screens_with_every_variant_in_reading_order() {
        let screen = |n: usize| {
            format!(
                r##"{{"picture":"display-{n}.png","elements":[],"safety":{{"picture":"safety-{n}.png","elements":[]}},"red":{{"back":"#200000","elements":[]}}}}"##
            )
        };
        let list: Vec<String> = (0..5).map(screen).collect();
        let s = screens_of(&format!(r#"{{"version":2,"screens":[{}]}}"#, list.join(",")));
        let labels: Vec<&str> = s.pages.iter().map(|p| p.label.as_str()).collect();
        assert_eq!(labels.len(), 15);
        assert_eq!(
            labels[..4],
            ["screen 0", "screen 0 (safety)", "screen 0 (red)", "screen 1"]
        );
        assert_eq!(labels[14], "screen 4 (red)");
        assert_eq!(s.pages[2].back, [0x20, 0, 0]);
    }

    #[test]
    fn a_variant_without_a_back_keeps_its_screen_s() {
        let s = screens_of(
            r##"{"version":2,"screens":[{"back":"#112233","elements":[],"safety":{"elements":[]}}]}"##,
        );
        assert_eq!(s.pages[1].back, [0x11, 0x22, 0x33]);
    }

    #[test]
    fn refuses_what_does_not_fit_in_words() {
        let many: String = (0..64)
            .map(|_| r#"{"kind":"value","value":"gear","x":0,"y":0,"w":10,"h":10}"#)
            .collect::<Vec<_>>()
            .join(",");
        let too_many = format!(r#"{{"version":2,"screens":[{{"elements":[{many}]}}]}}"#);
        let err = read_any(&too_many).unwrap_err();
        assert!(err.contains("screen 0") && err.contains("at most 63"), "{err}");

        let six: String = (0..6).map(|_| r#"{"elements":[]}"#).collect::<Vec<_>>().join(",");
        let err = read_any(&format!(r#"{{"version":2,"screens":[{six}]}}"#)).unwrap_err();
        assert!(err.contains("6 screens"), "{err}");

        let nested =
            r#"{"version":2,"screens":[{"elements":[],"safety":{"elements":[],"red":{"elements":[]}}}]}"#;
        let err = read_any(nested).unwrap_err();
        assert!(
            err.contains("screen 0 (safety)") && err.contains("no variants"),
            "{err}"
        );

        let outside = r#"{"version":2,"screens":[{"elements":[]}],"alert":{"x":900,"y":0,"w":200,"h":10}}"#;
        assert!(read_any(outside).unwrap_err().contains("alert box"));

        let no_list = r#"{"version":2,"screens":{}}"#;
        assert!(read_any(no_list).unwrap_err().contains("screens must be a list"));
    }

    #[test]
    fn keeps_version_one_and_names_unknown_versions() {
        let one = read_any(r#"{"version":1,"elements":[]}"#).unwrap();
        assert!(matches!(one, Layout::One(_)));
        assert!(read_any(r#"{"elements":[]}"#).is_ok());
        let err = read_any(r#"{"version":3,"screens":[]}"#).unwrap_err();
        assert!(err.contains("version 3"), "{err}");
        assert!(read(r#"{"version":2,"screens":[{"elements":[]}]}"#).is_err());
    }

    #[test]
    fn reads_fifteen_full_pages_over_the_old_size_limit() {
        let element = r##"{"kind":"value","value":"lap","x":40,"y":122,"w":220,"h":156,"colour":"#f4f6fa","align":"left","round":0}"##;
        let page = |n: usize| {
            format!(
                r#"{{"picture":"display-{n}.png","elements":[{}]}}"#,
                vec![element; 63].join(",")
            )
        };
        let screen = |n: usize| {
            format!(
                r##"{{"back":"#06070a","picture":"display-{n}.png","elements":[{e}],"safety":{p},"red":{p}}}"##,
                e = vec![element; 63].join(","),
                p = page(n)
            )
        };
        let list: Vec<String> = (0..5).map(screen).collect();
        let text = format!(r#"{{"version":2,"screens":[{}]}}"#, list.join(","));
        assert!(text.len() > 64 * 1024, "{} bytes", text.len());
        let s = screens_of(&text);
        assert_eq!(s.pages.len(), 15);
        assert!(s.pages.iter().all(|p| p.elements.len() == 63));
        assert!(s.warnings.is_empty(), "{:?}", s.warnings);
    }
}
