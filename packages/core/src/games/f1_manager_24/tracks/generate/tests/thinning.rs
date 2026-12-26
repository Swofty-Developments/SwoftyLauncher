//! Which points a thinned AI line keeps, by the older rule and by the one a line file asks for with `"thinning": 2`.

use super::*;

/// The points of [`winding`] the older rule keeps, which every line file without the field stays on.
const OLD_LAP: &[usize] = &[
    0, 5, 9, 11, 15, 20, 25, 29, 32, 34, 37, 48, 51, 54, 61, 63, 67, 75, 80, 83, 86, 88, 91, 94, 107, 111,
    121, 125, 128, 131, 133, 144, 149, 150, 157, 165, 169, 173, 177, 186, 189, 192, 202, 203, 214, 224, 228,
    230, 232, 237, 245, 255, 265, 268, 271, 275, 283, 287, 288, 292, 308, 311, 313, 317, 323, 327, 331, 342,
    352, 361, 365, 367, 369, 372, 376, 381, 391, 397, 408, 411, 413, 416, 423, 426, 437, 446, 451, 455, 461,
    464, 467, 471, 480, 490, 497, 503, 506, 508, 511, 514, 518, 526, 531, 532, 535, 538, 548, 552, 555, 562,
    564, 568, 576, 577, 584, 589, 592, 595, 604, 609, 613, 626, 628, 633,
];
const OLD_PIT: &[usize] = &[0, 5, 10, 13, 17, 22, 25, 30, 35, 39, 45, 52, 56, 60];
/// The ones the newer rule keeps.
const NEW_LAP: &[usize] = &[
    0, 5, 9, 11, 15, 20, 26, 29, 32, 36, 40, 45, 48, 51, 53, 61, 63, 66, 75, 80, 83, 88, 92, 96, 106, 110,
    117, 121, 123, 128, 133, 140, 143, 146, 149, 150, 152, 162, 169, 173, 177, 186, 189, 192, 199, 202, 203,
    206, 214, 224, 228, 232, 236, 245, 255, 259, 265, 268, 271, 275, 282, 285, 287, 288, 291, 298, 308, 313,
    317, 323, 327, 331, 337, 342, 353, 361, 365, 369, 374, 384, 393, 399, 408, 413, 418, 423, 426, 428, 438,
    446, 451, 456, 461, 464, 467, 471, 480, 489, 493, 500, 504, 508, 511, 515, 523, 529, 531, 532, 536, 541,
    548, 552, 555, 562, 564, 566, 576, 577, 580, 584, 589, 594, 604, 609, 622, 626, 628, 630, 634,
];
const NEW_PIT: &[usize] = &[
    0, 1, 6, 8, 9, 11, 14, 17, 19, 22, 25, 30, 35, 39, 41, 45, 50, 52, 53, 56, 59, 60,
];

/// A made-up 6 km lap with a point every 9 m: 59 of its points have to stay, so few are left for its long, quick
/// bends, which is where the older rule drew a real track's line off the road. The pit lane runs 20 m inside it.
fn winding(widths: [f32; 2]) -> AiLine {
    let at = |i: usize, inside: f64| {
        let a = std::f64::consts::TAU * i as f64 / 640.0;
        let r = 80000.0 + 12000.0 * (4.0 * a).sin() + 6000.0 * (9.0 * a).sin() + 1200.0 * (23.0 * a).sin()
            - inside;
        [r * a.cos(), r * a.sin(), 0.0].map(|v: f64| (v * 10.0 + 0.5).floor() / 10.0)
    };
    let lap: Vec<[f64; 3]> = (0..640).map(|i| at(i, 0.0)).collect();
    let pit: Vec<[f64; 3]> = (0..=60)
        .map(|i| at(20 + i, 2000.0 * (i.min(60 - i) as f64 / 8.0).min(1.0)))
        .collect();
    AiLine {
        start: lap[0],
        pit_stops: vec![pit[25], pit[35]],
        widths: vec![widths; lap.len()],
        lap,
        pit,
        ..AiLine::default()
    }
}

fn asked(ai: &AiLine) -> AiLine {
    AiLine {
        thinning: Some(THINNING),
        ..ai.clone()
    }
}

/// The curve the game runs through `nodes`.
fn drawn(nodes: &[[f64; 3]], closed: bool) -> Vec<[f64; 3]> {
    let n = nodes.len();
    let near = |i: usize, d: usize| match closed {
        true => nodes[(i + d + n - 1) % n],
        false => nodes[(i + d).clamp(1, n) - 1],
    };
    let mut out = Vec::new();
    for i in 0..if closed { n } else { n - 1 } {
        for s in 0..24 {
            let u = s as f64 / 24.0;
            let [a, b, c, d] = [0, 1, 2, 3].map(|d| near(i, d));
            let a = if a == b {
                [2.0 * b[0] - c[0], 2.0 * b[1] - c[1], 2.0 * b[2] - c[2]]
            } else {
                a
            };
            let d = if d == c {
                [2.0 * c[0] - b[0], 2.0 * c[1] - b[1], 2.0 * c[2] - b[2]]
            } else {
                d
            };
            out.push(catmull(a, b, c, d, u));
        }
    }
    out.push(if closed { nodes[0] } else { nodes[n - 1] });
    out
}

/// How far, in metres, `curve` passes `q` by: on its right (+), on its left (-).
fn passes(q: [f64; 3], curve: &[[f64; 3]]) -> f64 {
    let (k, _, _, away) = project(curve, &(0..curve.len()).collect::<Vec<usize>>(), false, q);
    let (a, b) = (curve[k], curve[k + 1]);
    match (b[0] - a[0]) * (q[1] - a[1]) - (b[1] - a[1]) * (q[0] - a[0]) > 0.0 {
        true => -away,
        false => away,
    }
}

/// How far `made`'s curve is from the points of `ai`: the furthest on the lap, the most a car hangs over an edge of
/// the lap (0 when it never does), and the furthest in the pit lane.
fn off(made: &Component, ai: &AiLine) -> [f64; 3] {
    let pos: Vec<[f64; 3]> = made.nodes.iter().map(|n| n.pos).collect();
    let (lap, pit) = pos.split_at(made.track_nodes as usize);
    let (lap, pit) = (drawn(lap, true), drawn(pit, false));
    let mut out = [0.0f64; 3];
    for (q, w) in ai.lap.iter().zip(&ai.widths) {
        let e = passes(*q, &lap);
        let room = f64::from(w[usize::from(e <= 0.0)]) - 1.0;
        out[0] = out[0].max(e.abs());
        out[1] = out[1].max(e.abs() - room);
    }
    for q in &ai.pit[1..ai.pit.len() - 1] {
        out[2] = out[2].max(passes(*q, &pit).abs());
    }
    out
}

/// Which points of `ai` the nodes of `made` stand on, on the lap and in the pit lane.
fn kept(made: &Component, ai: &AiLine) -> (Vec<usize>, Vec<usize>) {
    let t = made.track_nodes as usize;
    let on = |points: &[[f64; 3]], nodes: &[Node]| -> Vec<usize> {
        nodes
            .iter()
            .map(|n| points.iter().position(|q| *q == n.pos).unwrap())
            .collect()
    };
    let last = made.nodes.len() - 2;
    let mut lane = on(&ai.pit, &made.nodes[t + 2..last]);
    lane.insert(0, 0);
    lane.push(ai.pit.len() - 1);
    (on(&ai.lap, &made.nodes[..t]), lane)
}

#[test]
fn a_line_file_without_the_field_keeps_the_points_it_always_did() {
    let ai = winding([3.0, 3.0]);
    let made = from_ai(&ai, &oval()).unwrap();
    let (lap, pit) = kept(&made, &ai);
    assert_eq!((lap.as_slice(), pit.as_slice()), (OLD_LAP, OLD_PIT));
}

#[test]
fn a_line_file_that_asks_for_it_keeps_the_car_on_the_road_where_the_older_rule_does_not() {
    for widths in [[3.0, 3.0], [1.3, 8.0], [8.0, 1.3]] {
        let ai = winding(widths);
        let host = oval();
        let (old, new) = (from_ai(&ai, &host).unwrap(), from_ai(&asked(&ai), &host).unwrap());
        let (was, is) = (off(&old, &ai), off(&new, &ai));
        println!("{widths:?}: {was:.2?} -> {is:.2?}");
        assert!(was[0] > 2.0 && was[1] > 0.3 && was[2] > 1.5, "{was:?}");
        assert!(is[0] < 1.6 && is[1] < 0.25 && is[2] < 0.6, "{is:?}");
        if widths == [3.0, 3.0] {
            assert!(is[0] < 0.8 && is[1] == 0.0, "{is:?}");
            let (lap, pit) = kept(&new, &ai);
            assert_eq!((lap.as_slice(), pit.as_slice()), (NEW_LAP, NEW_PIT));
        }
    }
}

#[test]
fn a_line_thinned_by_its_curve_is_a_whole_race_line_with_the_same_corners_and_marks() {
    let ai = winding([3.0, 3.0]);
    let host = oval();
    let (old, new) = (from_ai(&ai, &host).unwrap(), from_ai(&asked(&ai), &host).unwrap());
    valid(&new);
    reaches_past_the_last_pit_node(&new);
    falls_to_each_apex(&new);
    assert!(new.nodes.len() <= THIN_BY_CURVE, "{} nodes", new.nodes.len());
    assert!((lap_metres(&new) - lap_metres(&old)).abs() < 15.0);
    assert_eq!(new.corners, old.corners);
    let marks = |c: &Component| [c.finish, c.start, c.pit_entrance, c.pit_exit].map(|k| c.nodes[idx(k)].pos);
    assert_eq!(marks(&new), marks(&old));
    let apexes = |c: &Component| -> Vec<([f64; 3], f32)> {
        c.nodes[..c.track_nodes as usize]
            .iter()
            .filter(|n| n.node_type == 0 && n.max_speed < FLAT_OUT)
            .map(|n| (n.pos, n.max_speed))
            .collect()
    };
    assert_eq!(apexes(&new), apexes(&old));
    assert_eq!(Component::parse(&new.to_bytes()).unwrap(), new);
}

#[test]
fn a_line_with_few_points_is_not_thinned_whatever_its_file_asks_for() {
    let mut ai = winding([3.0, 3.0]);
    ai.lap = ai.lap.iter().copied().step_by(8).collect();
    ai.widths.clear();
    ai.pit = ai.pit.iter().copied().step_by(4).collect();
    let host = oval();
    assert_eq!(from_ai(&asked(&ai), &host).unwrap(), from_ai(&ai, &host).unwrap());
}

#[test]
fn a_line_file_that_asks_for_a_rule_this_launcher_lacks_says_to_update_it() {
    let line = |more: &str| {
        format!(r#"{{"lap": [[0, 0, 0]], "pit": [[0, 0, 0]], "start": [0, 0, 0]{more}}}"#).into_bytes()
    };
    let asks = |more: &str| match read(&line(more)) {
        Ok(Source::Ai(ai)) => Ok(ai.thinning),
        Ok(Source::Splice(_)) => panic!("a splice"),
        Err(e) => Err(e.to_string()),
    };
    assert_eq!(asks(""), Ok(None));
    assert_eq!(asks(r#", "thinning": 2"#), Ok(Some(2)));
    for newer in [
        r#", "thinning": 3"#,
        r#", "thinning": 3, "something_new": true"#,
        r#", "thinning": "curve""#,
    ] {
        assert_eq!(asks(newer), Err(NEWER.to_owned()), "{newer}");
    }
    assert!(
        asks(r#", "something_new": true"#)
            .unwrap_err()
            .contains("did not match any variant")
    );
    assert!(read(b"not json").is_err());
}
