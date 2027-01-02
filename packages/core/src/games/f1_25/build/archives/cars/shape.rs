//! `car.shape`: a recipe of closed-form deformations of a car's parts, read from the JSON the add-on names.

use serde::Deserialize;
use swofty_formats::car_model::{Dab, Reach, Slot, Step, Tool, reshape};

use super::paint::fail;
use crate::Result;
use crate::games::f1_25::erp::CarResources;

const VERSION: u32 = 1;
const MAX_STEPS: usize = 2000;
const MAX_DABS: usize = 200_000;

#[derive(Deserialize)]
#[serde(deny_unknown_fields)]
struct Doc {
    version: u32,
    steps: Vec<StepDoc>,
}

#[derive(Deserialize)]
#[serde(deny_unknown_fields)]
struct StepDoc {
    tool: String,
    slot: Option<String>,
    #[serde(default)]
    dabs: Vec<DabDoc>,
    radius: Option<f64>,
    strength: Option<f64>,
    #[serde(rename = "move")]
    move_: Option<[f64; 3]>,
    length: Option<f64>,
    #[serde(default)]
    mirror: bool,
    side: Option<f64>,
    axis: Option<usize>,
    toward: Option<usize>,
    pivot: Option<[f64; 3]>,
    turn: Option<[f64; 3]>,
    scale: Option<[f64; 3]>,
    waves: Option<f64>,
}

#[derive(Deserialize)]
#[serde(deny_unknown_fields)]
struct DabDoc {
    p: [f64; 3],
    n: [f64; 3],
}

/// Reads a recipe into the steps the car model applies, refusing what the recipe may not say.
pub(super) fn parse(bytes: &[u8]) -> Result<Vec<Step>> {
    let doc: Doc =
        serde_json::from_slice(bytes).map_err(|e| fail(format!("the recipe is not valid: {e}")))?;
    if doc.version != VERSION {
        return Err(fail(format!(
            "the recipe is version {}; this launcher reads version {VERSION}",
            doc.version
        )));
    }
    if doc.steps.len() > MAX_STEPS {
        return Err(fail(format!(
            "the recipe has {} steps; at most {MAX_STEPS} are taken",
            doc.steps.len()
        )));
    }
    let dabs: usize = doc.steps.iter().map(|s| s.dabs.len()).sum();
    if dabs > MAX_DABS {
        return Err(fail(format!(
            "the recipe has {dabs} dabs; at most {MAX_DABS} are taken"
        )));
    }
    doc.steps
        .into_iter()
        .enumerate()
        .map(|(i, s)| step(s).map_err(|why| fail(format!("step {}: {why}", i + 1))))
        .collect()
}

fn tool_of(name: &str) -> std::result::Result<Tool, String> {
    Ok(match name {
        "grab" => Tool::Grab,
        "push" => Tool::Push,
        "suck" => Tool::Suck,
        "flatten" => Tool::Flatten,
        "pinch" => Tool::Pinch,
        "twist" => Tool::Twist,
        "crease" => Tool::Crease,
        "ripple" => Tool::Ripple,
        "restore" => Tool::Restore,
        "place" => Tool::Place,
        "taper" => Tool::Taper,
        "bend" => Tool::Bend,
        "spin" => Tool::Spin,
        "wave" => Tool::Wave,
        other => {
            return Err(format!(
                "{other:?} is not a tool: the tools are grab, push, suck, flatten, pinch, twist, crease, ripple, restore, place, taper, bend, spin, wave"
            ));
        }
    })
}

/// The slot a recipe names, by the launcher's own slot names: every slot but the steering wheel, which `car.wheel` takes.
fn slot_of(name: &str) -> std::result::Result<Slot, String> {
    match name.parse::<Slot>() {
        Ok(Slot::SteeringWheel) => Err("the steering wheel is not shaped; use car.wheel for it".to_owned()),
        Ok(slot) => Ok(slot),
        Err(e) => Err(e.to_string()),
    }
}

fn finite(v: &[f64]) -> std::result::Result<(), String> {
    match v.iter().all(|x| x.is_finite()) {
        true => Ok(()),
        false => Err("a number is not finite".to_owned()),
    }
}

fn within(what: &str, v: f64, lo: f64, hi: f64) -> std::result::Result<f64, String> {
    match v.is_finite() && (lo..=hi).contains(&v) {
        true => Ok(v),
        false => Err(format!("{what} is {v}; it must be from {lo} to {hi}")),
    }
}

fn required<T>(field: &str, v: Option<T>, tool: &str) -> std::result::Result<T, String> {
    v.ok_or_else(|| format!("{tool} needs {field}"))
}

fn vec3_within(what: &str, v: [f64; 3], lim: f64) -> std::result::Result<[f64; 3], String> {
    finite(&v)?;
    for x in v {
        within(what, x, -lim, lim)?;
    }
    Ok(v)
}

fn step(s: StepDoc) -> std::result::Result<Step, String> {
    let tool_name = s.tool.clone();
    let tool = tool_of(&s.tool)?;
    let reach = match s.slot.as_deref() {
        None => Reach::Everything,
        Some(name) => Reach::Slots(vec![slot_of(name)?]),
    };
    if tool.is_whole() && matches!(reach, Reach::Everything) {
        return Err(format!("{tool_name} acts on one slot; it needs a slot name"));
    }
    let mut st = Step::new(tool, reach);
    st.mirror = s.mirror;
    if let Some(side) = s.side {
        if side != 1.0 && side != -1.0 {
            return Err(format!("side is {side}; it is 1 or -1"));
        }
        st.side = Some(side);
    }
    if !tool.is_whole() {
        if s.dabs.is_empty() {
            return Err(format!("{tool_name} needs dabs"));
        }
        st.radius = within("radius", required("radius", s.radius, &tool_name)?, 0.005, 3.0)?;
        st.dabs = s
            .dabs
            .into_iter()
            .map(|d| {
                finite(&d.p)?;
                finite(&d.n)?;
                let unit = (d.n[0] * d.n[0] + d.n[1] * d.n[1] + d.n[2] * d.n[2]).sqrt();
                if (unit - 1.0).abs() > 1e-3 {
                    return Err(format!(
                        "a dab's normal has length {unit}; it must be unit length"
                    ));
                }
                Ok(Dab { p: d.p, n: d.n })
            })
            .collect::<std::result::Result<_, String>>()?;
    }
    let needs_strength = !matches!(tool, Tool::Grab | Tool::Place);
    if needs_strength {
        st.strength = within(
            "strength",
            required("strength", s.strength, &tool_name)?,
            -2.0,
            2.0,
        )?;
    }
    if tool == Tool::Grab {
        st.move_ = vec3_within("move", required("move", s.move_, &tool_name)?, 10.0)?;
    }
    if matches!(tool, Tool::Place) {
        st.move_ = vec3_within("move", s.move_.unwrap_or_default(), 10.0)?;
        st.turn = vec3_within("turn", s.turn.unwrap_or_default(), 2.0 * std::f64::consts::PI)?;
        let scale = s.scale.unwrap_or([1.0; 3]);
        finite(&scale)?;
        for x in scale {
            within("scale", x, 0.05, 20.0)?;
        }
        st.scale = scale;
    }
    if matches!(
        tool,
        Tool::Taper | Tool::Bend | Tool::Spin | Tool::Wave | Tool::Ripple
    ) {
        st.length = within(
            "length",
            required("length", s.length, &tool_name)?,
            0.001,
            f64::MAX,
        )?;
    }
    if matches!(tool, Tool::Taper | Tool::Bend | Tool::Spin | Tool::Wave) {
        st.axis = axis(required("axis", s.axis, &tool_name)?)?;
        st.pivot = vec3_within("pivot", s.pivot.unwrap_or_default(), 10.0)?;
    }
    if matches!(tool, Tool::Bend | Tool::Wave) {
        st.toward = axis(required("toward", s.toward, &tool_name)?)?;
        if st.toward == st.axis {
            return Err(format!(
                "{tool_name} moves toward an axis other than the one it turns about"
            ));
        }
    }
    if tool == Tool::Wave {
        st.waves = within("waves", required("waves", s.waves, &tool_name)?, 0.25, 40.0)?;
    }
    if tool == Tool::Place {
        st.pivot = vec3_within("pivot", s.pivot.unwrap_or_default(), 10.0)?;
    }
    Ok(st)
}

fn axis(v: usize) -> std::result::Result<usize, String> {
    match v {
        0..=2 => Ok(v),
        other => Err(format!("axis is {other}; it is 0, 1 or 2")),
    }
}

/// Reshapes the car's body by the recipe in `recipe`.
pub(super) fn apply(car: &mut CarResources, recipe: &[u8]) -> Result<()> {
    let steps = parse(recipe)?;
    reshape(car, &steps)?;
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn refused(json: &str) -> String {
        match parse(json.as_bytes()) {
            Err(e) => e.to_string(),
            Ok(_) => panic!("accepted: {json}"),
        }
    }

    const PUSH: &str = r#"{"version":1,"steps":[{"tool":"push","slot":"nose","radius":0.3,"strength":1,
        "dabs":[{"p":[0,0.1,0.2],"n":[0,1,0]}]}]}"#;

    #[test]
    fn a_recipe_with_a_push_is_read() {
        let steps = parse(PUSH.as_bytes()).unwrap();
        assert_eq!(steps.len(), 1);
        assert_eq!(steps[0].tool, Tool::Push);
        assert_eq!(steps[0].reach, Reach::Slots(vec![Slot::Nose]));
        assert_eq!(steps[0].dabs.len(), 1);
    }

    #[test]
    fn every_launcher_slot_but_the_steering_wheel_is_named_and_floor_is_the_floor_alone() {
        let json =
            r#"{"version":1,"steps":[{"tool":"taper","slot":"floor","axis":2,"length":1,"strength":0.5}]}"#;
        assert_eq!(
            parse(json.as_bytes()).unwrap()[0].reach,
            Reach::Slots(vec![Slot::Floor])
        );
        for (name, slot) in [
            ("diffuser", Slot::Diffuser),
            ("camera-wing", Slot::CameraWing),
            ("brakes", Slot::Brakes),
            ("chassis", Slot::Chassis),
            ("wheels", Slot::Wheels),
        ] {
            let json = PUSH.replace(r#""slot":"nose""#, &format!(r#""slot":"{name}""#));
            assert_eq!(
                parse(json.as_bytes()).unwrap()[0].reach,
                Reach::Slots(vec![slot]),
                "{name}"
            );
        }
    }

    #[test]
    fn a_null_slot_is_every_piece_and_the_steering_wheel_is_refused_by_name() {
        let json = r#"{"version":1,"steps":[{"tool":"grab","slot":null,"radius":1,"dabs":[{"p":[0,0,0],"n":[0,1,0]}],"move":[0,0,0.1]}]}"#;
        assert_eq!(parse(json.as_bytes()).unwrap()[0].reach, Reach::Everything);
        let wheel = PUSH.replace(r#""slot":"nose""#, r#""slot":"steering-wheel""#);
        assert!(refused(&wheel).contains("steering wheel is not shaped"));
    }

    #[test]
    fn an_unknown_tool_or_slot_is_refused_with_the_choices() {
        assert!(refused(&PUSH.replace("push", "shove")).contains("\"shove\" is not a tool"));
        assert!(refused(&PUSH.replace("nose", "spoiler")).contains("\"spoiler\" is not a car part"));
    }

    #[test]
    fn strength_radius_and_dab_normals_are_held_to_their_ranges() {
        assert!(refused(&PUSH.replace(r#""strength":1"#, r#""strength":2.5"#)).contains("strength is 2.5"));
        assert!(refused(&PUSH.replace(r#""radius":0.3"#, r#""radius":4"#)).contains("radius"));
        assert!(refused(&PUSH.replace("[0,1,0]", "[0,2,0]")).contains("unit length"));
    }

    #[test]
    fn a_push_without_dabs_or_strength_says_what_is_missing() {
        assert!(refused(&PUSH.replace(r#""strength":1,"#, "")).contains("push needs strength"));
        let none =
            r#"{"version":1,"steps":[{"tool":"push","slot":"nose","radius":0.3,"strength":1,"dabs":[]}]}"#;
        assert!(refused(none).contains("push needs dabs"));
    }

    #[test]
    fn whole_part_tools_need_a_slot_and_their_own_fields() {
        let no_slot =
            r#"{"version":1,"steps":[{"tool":"bend","axis":2,"toward":0,"length":1,"strength":1}]}"#;
        assert!(refused(no_slot).contains("needs a slot name"));
        let same = r#"{"version":1,"steps":[{"tool":"bend","slot":"nose","axis":2,"toward":2,"length":1,"strength":1}]}"#;
        assert!(refused(same).contains("other than the one it turns about"));
        let no_axis = r#"{"version":1,"steps":[{"tool":"spin","slot":"nose","length":1,"strength":1}]}"#;
        assert!(refused(no_axis).contains("spin needs axis"));
        let short =
            r#"{"version":1,"steps":[{"tool":"taper","slot":"nose","axis":2,"length":0.0001,"strength":1}]}"#;
        assert!(refused(short).contains("length"));
    }

    #[test]
    fn a_place_needs_only_a_slot_and_its_values_in_range() {
        let ok = r#"{"version":1,"steps":[{"tool":"place","slot":"halo","pivot":[0,0,0],"move":[0,0.1,0],"turn":[0,0,0.3],"scale":[1,1,1.5]}]}"#;
        assert_eq!(parse(ok.as_bytes()).unwrap()[0].tool, Tool::Place);
        let big = ok.replace("1.5]", "25]");
        assert!(refused(&big).contains("scale is 25"));
        let far = ok.replace("0.1,0]", "11,0]");
        assert!(refused(&far).contains("move is 11"));
    }

    #[test]
    fn a_wave_needs_its_waves_in_range_and_a_side_of_one_or_minus_one() {
        let wave = r#"{"version":1,"steps":[{"tool":"wave","slot":"sidepods","axis":2,"toward":1,"length":1,"strength":0.5,"waves":50}]}"#;
        assert!(refused(wave).contains("waves is 50"));
        let side = PUSH.replace(r#""strength":1,"#, r#""strength":1,"side":0,"#);
        assert!(refused(&side).contains("side is 0"));
    }

    #[test]
    fn too_many_steps_and_the_wrong_version_are_refused() {
        let one = r#"{"tool":"push","slot":"nose","radius":0.3,"strength":1,"dabs":[{"p":[0,0.1,0.2],"n":[0,1,0]}]}"#;
        let steps = vec![one.to_owned(); MAX_STEPS + 1];
        let many = format!(r#"{{"version":1,"steps":[{}]}}"#, steps.join(","));
        assert!(refused(&many).contains("steps; at most"));
        assert!(refused(&PUSH.replace(r#""version":1"#, r#""version":2"#)).contains("version 2"));
    }

    #[test]
    fn an_unknown_field_is_refused_rather_than_ignored() {
        assert!(
            parse(
                PUSH.replace(r#""slot":"nose","#, r#""slot":"nose","colour":1,"#)
                    .as_bytes()
            )
            .is_err()
        );
    }
}

#[cfg(test)]
mod parity {
    use serde::Deserialize;
    use swofty_formats::car_model::deform::{Prepared, frame, perpendicular, prepare};

    use super::parse;

    /// Cases the editor's `shape.ts` worked out: the recipe, the places and normals in, and what the editor wrote.
    #[derive(Deserialize)]
    struct Parity {
        cases: Vec<Case>,
    }

    #[derive(Deserialize)]
    struct Case {
        id: u32,
        #[serde(default)]
        label: String,
        recipe: serde_json::Value,
        rest: Vec<f64>,
        normals: Vec<f64>,
        out_pos: Vec<f64>,
        out_normal: Vec<f64>,
    }

    /// Where the editor's formulas differ from SPEC.md, so a case with such a step cannot be held to the tolerances:
    /// a mirrored stroke whose tool reads the place it moves (the editor takes the mirrored term from the place before
    /// the step, SPEC.md takes it after the first term), and a stroke of several dabs (the editor takes the normal of the
    /// later dab of the segment the place is on, SPEC.md the nearest dab's).
    fn editor_differs(recipe: &serde_json::Value) -> bool {
        recipe["steps"].as_array().is_some_and(|steps| {
            steps.iter().any(|s| {
                let tool = s["tool"].as_str().unwrap_or_default();
                let mirrored = s["mirror"].as_bool().unwrap_or(false);
                let reads_place = ["suck", "flatten", "pinch", "twist", "restore"].contains(&tool);
                let dabs = s["dabs"].as_array().map_or(0, Vec::len);
                let reads_normal =
                    ["push", "suck", "flatten", "pinch", "twist", "crease", "ripple"].contains(&tool);
                (mirrored && reads_place) || (dabs > 1 && reads_normal)
            })
        })
    }

    /// The worst position error (metres) and every point's angle (degrees) between the launcher's and the editor's
    /// normal. Normals are compared up to sign: the editor writes the raw cross product and does not keep the old side,
    /// which SPEC.md does.
    fn worst(case: &Case) -> (f64, Vec<f64>) {
        let steps = parse(&serde_json::to_vec(&case.recipe).unwrap()).unwrap();
        let prepared: Vec<Prepared> = steps.iter().map(prepare).collect();
        let live: Vec<&Prepared> = prepared.iter().collect();
        let mut pos = 0.0f64;
        let mut angles = Vec::new();
        for i in 0..case.rest.len() / 3 {
            let r = [case.rest[i * 3], case.rest[i * 3 + 1], case.rest[i * 3 + 2]];
            let n = [
                case.normals[i * 3],
                case.normals[i * 3 + 1],
                case.normals[i * 3 + 2],
            ];
            let (p, n2, _) = frame(&live, r, n, perpendicular(n));
            let e = |k: usize| case.out_normal[i * 3 + k];
            let dot: f64 = (0..3).map(|k| n2[k] * e(k)).sum();
            angles.push(dot.abs().min(1.0).acos().to_degrees());
            for k in 0..3 {
                pos = pos.max((p[k] - case.out_pos[i * 3 + k]).abs());
            }
        }
        (pos, angles)
    }

    /// The committed cases the editor and SPEC.md agree on. Each case's positions must match to 0.1 mm, and 95% of all
    /// their points' normals must be within 5 degrees of the editor's.
    #[test]
    fn the_committed_editor_cases_move_points_alike_where_the_editor_follows_spec() {
        let data: Parity = serde_json::from_str(include_str!("testdata/shape-parity.json")).unwrap();
        let mut angles = Vec::new();
        for c in &data.cases {
            if editor_differs(&c.recipe) {
                continue;
            }
            let (p, a) = worst(c);
            assert!(p < 1e-4, "case {}: positions differ by {p} m", c.id);
            angles.extend(a);
        }
        assert!(
            angles.len() >= 100,
            "only {} points agree in principle",
            angles.len()
        );
        angles.sort_by(f64::total_cmp);
        let p95 = angles[(angles.len() * 95).div_ceil(100) - 1];
        assert!(
            p95 < 5.0,
            "95% of normals should be within 5 degrees, the 95th percentile is {p95} degrees"
        );
    }

    #[test]
    #[ignore = "reads the full parity cases in SWOFTY_SHAPE_PARITY, written by the editor's vitest run"]
    fn the_full_editor_cases_move_points_alike() {
        let path = std::env::var_os("SWOFTY_SHAPE_PARITY").expect("SWOFTY_SHAPE_PARITY");
        let data: Parity = serde_json::from_slice(&std::fs::read(path).unwrap()).unwrap();
        for c in &data.cases {
            let (p, mut a) = worst(c);
            a.sort_by(f64::total_cmp);
            let max = a.last().copied().unwrap_or_default();
            let p95 = a[(a.len() * 95).div_ceil(100) - 1];
            let known = if editor_differs(&c.recipe) {
                "editor differs"
            } else {
                "agrees"
            };
            eprintln!(
                "PARITY case {} {}: positions {p:.3e} m, normal p95 {p95:.2} deg, max {max:.2} deg, {known}",
                c.id, c.label
            );
        }
    }
}
