//! The rear wing's DRS opening, read from the car's VTF resource: the angle in radians, the actuator's share and the
//! game's opening speed.

use regex::bytes::Regex;
use serde::Serialize;

use super::archive::Loaded;

#[derive(Debug, Clone, Copy, PartialEq, Serialize)]
pub struct Wing {
    pub angle: f64,
    pub ratio: f64,
    pub speed: f64,
}

const KEYS: [(&str, usize); 3] = [
    ("DRSRotationAngleRadians", 0),
    ("DRSRotationJointAngleRatio", 1),
    ("DRSOpenCloseSpeed", 2),
];

/// The wing of the car's VTF resource, or `None` when the archive has no such resource or one value is missing.
pub fn of(archive: &Loaded) -> Option<Wing> {
    let res = archive.of_kind("VTF").next()?;
    let mut bytes = Vec::new();
    for f in &res.fragments {
        bytes.extend(f.data().ok()?);
    }
    let mut values = [None; 3];
    for (key, slot) in KEYS {
        let re = Regex::new(&format!(r"{key}\x00value\x00([-0-9.eE]+)\x00")).ok()?;
        values[slot] = re
            .captures(&bytes)
            .and_then(|m| std::str::from_utf8(&m[1]).ok()?.parse::<f64>().ok());
    }
    let [angle, ratio, speed] = values;
    Some(Wing {
        angle: angle?,
        ratio: ratio?,
        speed: speed?,
    })
}
