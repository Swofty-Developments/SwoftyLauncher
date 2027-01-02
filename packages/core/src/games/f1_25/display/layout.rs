//! The editor's display object, read and checked: the screen's background colour and its elements.

use serde_json::Value;

use swofty_addon::ops::{MAX_ELEMENTS, PICTURE_HEIGHT, PICTURE_WIDTH};

/// The largest layout file the op reads.
pub const MAX_LAYOUT_BYTES: usize = 64 * 1024;

const TOP_KEYS: [&str; 2] = ["back", "elements"];
const ELEMENT_KEYS: [&str; 10] = [
    "kind", "x", "y", "w", "h", "colour", "value", "text", "align", "round",
];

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

fn element(index: usize, v: &Value, warnings: &mut Vec<String>) -> Result<Option<Element>, String> {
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
            match VALUE_KEYS.iter().find(|(n, _)| *n == name) {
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

/// Reads and checks a layout file. Unknown keys and values with no binding are skipped with a warning;
/// anything that would put the screen out of bounds, or a colour that is not `#rrggbb`, refuses the whole layout.
pub fn read(text: &str) -> Result<Read, String> {
    if text.len() > MAX_LAYOUT_BYTES {
        return Err(format!("the layout is over {MAX_LAYOUT_BYTES} bytes"));
    }
    let v: Value = serde_json::from_str(text).map_err(|e| format!("the layout is not JSON: {e}"))?;
    let o = v.as_object().ok_or("the layout is not an object")?;
    let mut warnings = Vec::new();
    for k in o.keys() {
        if !TOP_KEYS.contains(&k.as_str()) {
            warnings.push(format!("layout: unknown key {k:?} skipped"));
        }
    }
    let back = match o.get("back") {
        None => [0, 0, 0],
        Some(b) => b.as_str().and_then(hex_rgb).ok_or("back must be #rrggbb")?,
    };
    let items = o
        .get("elements")
        .and_then(Value::as_array)
        .ok_or("elements must be a list")?;
    let mut elements = Vec::new();
    for (i, e) in items.iter().enumerate() {
        if let Some(el) = element(i, e, &mut warnings)? {
            elements.push(el);
        }
    }
    let live = elements
        .iter()
        .map(|e| match (e.kind, e.value.as_deref()) {
            (Kind::Value, Some(LAPS)) => 2,
            (Kind::Value | Kind::Bar, _) => 1,
            _ => 0,
        })
        .sum::<usize>();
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
}
