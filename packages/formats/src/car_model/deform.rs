//! The closed-form deformations of a `car.shape` recipe: the map from a vertex's unchanged place to its new place, and
//! the normals and tangents that follow from it. It depends only on the place, so every detail level and every
//! duplicate vertex on a seam moves alike.

use std::f64::consts::PI;

use super::geom::{self, V3};
use super::slots::Slot;

/// The nudge of the one-sided differences that give normals and tangents, in metres. The editor uses the same.
const H: f64 = 0.0005;
/// Below this |mean x| of its dabs a step's mirrored half is skipped: the stroke sits on the centre line, or crosses
/// it evenly, and is its own mirror image.
const CENTRE: f64 = 1e-4;
const ZERO: V3 = [0.0; 3];
/// How much nearer, in square metres, a part of a stroke must be to win from an earlier one. Two parts share the dab
/// between them, and rounding would otherwise pick a normal per point there.
const TIE: f64 = 1e-12;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Tool {
    Grab,
    Push,
    Suck,
    Flatten,
    Pinch,
    Twist,
    Crease,
    Ripple,
    Restore,
    Place,
    Taper,
    Bend,
    Spin,
    Wave,
}

impl Tool {
    /// Whether the tool moves a whole piece by its own place and ignores the dabs.
    pub fn is_whole(self) -> bool {
        matches!(
            self,
            Tool::Place | Tool::Taper | Tool::Bend | Tool::Spin | Tool::Wave
        )
    }
}

/// A place on the unchanged car with the unit normal of the surface there.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Dab {
    pub p: V3,
    pub n: V3,
}

/// The slots a step reaches, or every mesh piece of the car but the steering wheel's.
#[derive(Debug, Clone, PartialEq)]
pub enum Reach {
    Slots(Vec<Slot>),
    Everything,
}

#[derive(Debug, Clone, PartialEq)]
pub struct Step {
    pub tool: Tool,
    pub reach: Reach,
    pub dabs: Vec<Dab>,
    pub radius: f64,
    pub strength: f64,
    pub move_: V3,
    pub length: f64,
    pub mirror: bool,
    pub side: Option<f64>,
    pub axis: usize,
    pub toward: usize,
    pub pivot: V3,
    pub turn: V3,
    pub scale: V3,
    pub waves: f64,
}

impl Step {
    /// A step of `tool` with every field at its neutral value: no effect until its fields are set.
    pub fn new(tool: Tool, reach: Reach) -> Self {
        Self {
            tool,
            reach,
            dabs: Vec::new(),
            radius: 1.0,
            strength: 0.0,
            move_: ZERO,
            length: 1.0,
            mirror: false,
            side: None,
            axis: 0,
            toward: 1,
            pivot: ZERO,
            turn: ZERO,
            scale: [1.0; 3],
            waves: 1.0,
        }
    }
}

/// A step with the bounds of its dabs and whether its mirrored half applies.
pub struct Prepared<'a> {
    pub step: &'a Step,
    lo: V3,
    hi: V3,
    mirror_dab: bool,
}

pub fn prepare(step: &Step) -> Prepared<'_> {
    let (mut lo, mut hi) = ([f64::INFINITY; 3], [f64::NEG_INFINITY; 3]);
    for d in &step.dabs {
        for k in 0..3 {
            lo[k] = lo[k].min(d.p[k]);
            hi[k] = hi[k].max(d.p[k]);
        }
    }
    let mean_x = match step.dabs.len() {
        0 => 0.0,
        n => (step.dabs.iter().map(|d| d.p[0]).sum::<f64>() / n as f64).abs(),
    };
    Prepared {
        step,
        lo,
        hi,
        mirror_dab: step.mirror && mean_x >= CENTRE,
    }
}

fn mirror(v: V3) -> V3 {
    [-v[0], v[1], v[2]]
}

/// `v` turned about the unit axis `e` by `theta` radians, right-handed.
fn rotate(v: V3, e: V3, theta: f64) -> V3 {
    let (s, c) = theta.sin_cos();
    let cross = geom::cross(e, v);
    let along = geom::scale(e, geom::dot(e, v) * (1.0 - c));
    geom::add(geom::add(geom::scale(v, c), geom::scale(cross, s)), along)
}

/// A unit vector perpendicular to the unit `n`, made from the y axis, or from z when `n` is close to y.
pub fn perpendicular(n: V3) -> V3 {
    let base = if n[1].abs() > 0.9 {
        [0.0, 0.0, 1.0]
    } else {
        [0.0, 1.0, 0.0]
    };
    geom::normalized(geom::sub(base, geom::scale(n, geom::dot(base, n))))
}

/// The point of the polyline of the dabs nearest `r`, with the normal the editor takes there: the normal of the dab
/// that ends the segment the point lies on, and the first dab's own where the first dab is nearest. The first dab
/// stands until a segment is strictly nearer.
fn nearest(dabs: &[Dab], r: V3) -> (V3, V3) {
    let first = dabs[0];
    let d0 = geom::sub(r, first.p);
    let mut best = (geom::dot(d0, d0), first.p, first.n);
    for w in dabs.windows(2) {
        let (a, b) = (w[0], w[1]);
        let ab = geom::sub(b.p, a.p);
        let l2 = geom::dot(ab, ab);
        let u = if l2 > 1e-12 {
            (geom::dot(geom::sub(r, a.p), ab) / l2).clamp(0.0, 1.0)
        } else {
            1.0
        };
        let c = geom::add(a.p, geom::scale(ab, u));
        let d = geom::sub(r, c);
        let far = geom::dot(d, d);
        if far < best.0 - TIE {
            best = (far, c, b.n);
        }
    }
    (best.1, best.2)
}

/// The ripple's direction, which is the step's own: the last dab less the first, made perpendicular to the first dab's
/// normal, or a fallback when that has no width.
fn ripple_axis(dabs: &[Dab]) -> V3 {
    let n = dabs[0].n;
    let chord = geom::sub(dabs[dabs.len() - 1].p, dabs[0].p);
    let across = geom::normalized(geom::sub(chord, geom::scale(n, geom::dot(chord, n))));
    if geom::len(geom::sub(chord, geom::scale(n, geom::dot(chord, n)))) > 1e-9 {
        across
    } else {
        perpendicular(n)
    }
}

/// One dab-tool's displacement at `p` for the unchanged place `r`. Zero beyond the radius.
fn dab(pr: &Prepared, r: V3, p: V3) -> V3 {
    let st = pr.step;
    let rad = st.radius;
    if (0..3).any(|k| r[k] < pr.lo[k] - rad || r[k] > pr.hi[k] + rad) {
        return ZERO;
    }
    let (c, n) = nearest(&st.dabs, r);
    let t = geom::len(geom::sub(r, c)) / rad;
    if t >= 1.0 {
        return ZERO;
    }
    let w = (1.0 - t * t).powi(2);
    let s = st.strength;
    let q = geom::sub(p, c);
    match st.tool {
        Tool::Grab => geom::scale(st.move_, w),
        Tool::Push => geom::scale(n, w * s * rad),
        Tool::Suck => geom::scale(geom::sub(geom::add(c, geom::scale(n, rad * s)), p), w * s.abs()),
        Tool::Flatten => geom::scale(n, -w * s.abs() * geom::dot(q, n)),
        Tool::Pinch => geom::scale(geom::sub(q, geom::scale(n, geom::dot(q, n))), -w * s),
        Tool::Twist => geom::sub(rotate(q, n, w * s * PI), q),
        Tool::Crease => geom::scale(n, (1.0 - t).powi(2) * s * rad * 0.5),
        Tool::Ripple => {
            let a = ripple_axis(&st.dabs);
            let wl = st.length;
            let phase = 2.0 * PI * geom::dot(geom::sub(r, st.dabs[0].p), a) / wl;
            geom::scale(n, w * s * 0.25 * wl * phase.sin())
        }
        Tool::Restore => geom::scale(geom::sub(r, p), w * s.abs()),
        _ => ZERO,
    }
}

/// A whole-piece tool's new place for `p`, from the vertex's place on the unchanged car.
fn whole(st: &Step, p: V3) -> V3 {
    let (a, t) = (st.axis, st.toward);
    let u = p[a] - st.pivot[a];
    let len = st.length;
    let k = (u / len).clamp(-1.0, 1.0);
    let s = st.strength;
    let mut out = p;
    match st.tool {
        Tool::Place => {
            let q: V3 = std::array::from_fn(|i| st.scale[i] * (p[i] - st.pivot[i]));
            let q = rotate(q, [1.0, 0.0, 0.0], st.turn[0]);
            let q = rotate(q, [0.0, 1.0, 0.0], st.turn[1]);
            let q = rotate(q, [0.0, 0.0, 1.0], st.turn[2]);
            return geom::add(geom::add(st.pivot, st.move_), q);
        }
        Tool::Taper => {
            for i in (0..3).filter(|&i| i != a) {
                out[i] = st.pivot[i] + (p[i] - st.pivot[i]) * (1.0 + s * k);
            }
        }
        Tool::Bend => out[t] += s * u * u / len,
        Tool::Spin => {
            let mut e = [0.0; 3];
            e[a] = 1.0;
            let q = geom::sub(p, st.pivot);
            return geom::add(st.pivot, rotate(q, e, s * PI * k));
        }
        Tool::Wave => out[t] += s * 0.1 * len * (PI * st.waves * u / len).sin(),
        _ => {}
    }
    out
}

/// The new place of the vertex whose unchanged place is `r`, after `steps` (already those that reach it, in order).
/// Within one step both halves of a stroke read the place from before the step, as the editor's do.
pub fn map(steps: &[&Prepared], r: V3) -> V3 {
    let mut p = r;
    for pr in steps {
        let st = pr.step;
        if st.tool.is_whole() {
            p = match st.mirror && r[0] < 0.0 {
                true => mirror(whole(st, mirror(p))),
                false => whole(st, p),
            };
        } else {
            let mut moved = dab(pr, r, p);
            if pr.mirror_dab {
                moved = geom::add(moved, mirror(dab(pr, mirror(r), mirror(p))));
            }
            p = geom::add(p, moved);
        }
    }
    p
}

/// The two tangents the editor works a normal out from: `a` is the cross of `n` with an axis that `n` is not near, and
/// `b` is `n` crossed with `a`.
fn tangents(n: V3) -> (V3, V3) {
    let axis = if n[1].abs() > 0.9 {
        [1.0, 0.0, 0.0]
    } else {
        [0.0, 1.0, 0.0]
    };
    let a = geom::normalized(geom::cross(axis, n));
    (a, geom::cross(n, a))
}

/// Where the steps take the unchanged place `q`. A step whose `side` leaves `q` out does not apply to it, so each
/// probe of a normal is judged by its own place, as the editor judges it.
fn moved(steps: &[&Prepared], q: V3) -> V3 {
    let live: Vec<&Prepared> = steps
        .iter()
        .copied()
        .filter(|pr| pr.step.side.is_none_or(|s| q[0] * s >= 0.0))
        .collect();
    map(&live, q)
}

/// The new place, normal and tangent of a vertex at `r` with unit normal `normal` and tangent direction `tangent`.
/// The normal is the cross product of the one-sided differences of the map over `H` along the two tangents of the
/// unchanged normal, with the sign that product gives: the editor's sign, not the old side. The tangent is the
/// one-sided difference along the old tangent.
pub fn frame(steps: &[&Prepared], r: V3, normal: V3, tangent: V3) -> (V3, V3, V3) {
    let p = moved(steps, r);
    let n_old = match geom::len(normal) > 1e-9 {
        true => geom::normalized(normal),
        false => [0.0, 1.0, 0.0],
    };
    let (a, b) = tangents(n_old);
    let probe = |d: V3| geom::add(r, geom::scale(d, H));
    let da = geom::sub(moved(steps, probe(a)), p);
    let db = geom::sub(moved(steps, probe(b)), p);
    let cross = geom::cross(da, db);
    let n_new = match geom::len(cross) > 1e-12 {
        true => geom::normalized(cross),
        false => n_old,
    };
    let t_old = geom::normalized(tangent);
    let along = geom::sub(moved(steps, probe(t_old)), p);
    let t_new = match geom::len(along) > 1e-12 {
        true => geom::normalized(along),
        false => t_old,
    };
    (p, n_new, t_new)
}

#[cfg(test)]
mod tests {
    use super::*;

    const X: V3 = [1.0, 0.0, 0.0];
    const Y: V3 = [0.0, 1.0, 0.0];
    const Z: V3 = [0.0, 0.0, 1.0];

    fn near(a: V3, b: V3) -> bool {
        (0..3).all(|k| (a[k] - b[k]).abs() < 1e-9)
    }

    fn dab_at(p: V3, n: V3) -> Dab {
        Dab { p, n }
    }

    fn one(tool: Tool, f: impl FnOnce(&mut Step)) -> Step {
        let mut st = Step::new(tool, Reach::Slots(vec![Slot::Nose]));
        st.dabs = vec![dab_at([0.0; 3], Y)];
        st.radius = 0.5;
        f(&mut st);
        st
    }

    fn apply(steps: &[Step], r: V3) -> V3 {
        let pre: Vec<Prepared> = steps.iter().map(prepare).collect();
        let live: Vec<&Prepared> = pre.iter().collect();
        map(&live, r)
    }

    #[test]
    fn grab_moves_the_centre_by_its_move_and_nothing_beyond_the_radius() {
        let st = one(Tool::Grab, |s| s.move_ = [0.1, 0.0, 0.2]);
        assert!(near(apply(std::slice::from_ref(&st), [0.0; 3]), [0.1, 0.0, 0.2]));
        assert!(near(
            apply(std::slice::from_ref(&st), [0.6, 0.0, 0.0]),
            [0.6, 0.0, 0.0]
        ));
    }

    #[test]
    fn push_at_the_centre_moves_by_radius_along_the_normal_and_pull_in_is_negative() {
        let out = one(Tool::Push, |s| s.strength = 1.0);
        assert!(near(apply(std::slice::from_ref(&out), [0.0; 3]), [0.0, 0.5, 0.0]));
        let inward = one(Tool::Push, |s| s.strength = -1.0);
        assert!(near(
            apply(std::slice::from_ref(&inward), [0.0; 3]),
            [0.0, -0.5, 0.0]
        ));
        assert!(near(
            apply(std::slice::from_ref(&out), [0.5, 0.0, 0.0]),
            [0.5, 0.0, 0.0]
        ));
    }

    #[test]
    fn restore_undoes_push_at_strength_one_in_the_centre() {
        let steps = [
            one(Tool::Push, |s| s.strength = 1.0),
            one(Tool::Restore, |s| s.strength = 1.0),
        ];
        assert!(near(apply(&steps, [0.0; 3]), [0.0; 3]));
    }

    #[test]
    fn suck_pulls_the_centre_onto_the_point_over_the_surface() {
        let st = one(Tool::Suck, |s| s.strength = 1.0);
        assert!(near(apply(std::slice::from_ref(&st), [0.0; 3]), [0.0, 0.5, 0.0]));
    }

    #[test]
    fn flatten_removes_the_height_over_the_surface_at_the_centre() {
        let st = one(Tool::Flatten, |s| s.strength = 1.0);
        let pushed = [one(Tool::Push, |s| s.strength = 1.0), st];
        assert!(near(apply(&pushed, [0.0; 3]), [0.0; 3]));
    }

    #[test]
    fn pinch_spreads_a_negative_strength_in_the_surface_and_leaves_the_normal_alone() {
        let st = one(Tool::Pinch, |s| s.strength = -1.0);
        let p = apply(std::slice::from_ref(&st), [0.1, 0.0, 0.0]);
        let w = (1.0f64 - 0.04).powi(2);
        assert!(near(p, [0.1 * (1.0 + w), 0.0, 0.0]), "{p:?}");
        let off = apply(std::slice::from_ref(&st), [0.1, 0.2, 0.0]);
        assert!((off[1] - 0.2).abs() < 1e-9 && off[0] > 0.1, "{off:?}");
    }

    #[test]
    fn twist_turns_about_the_normal_and_is_zero_at_the_edge() {
        let st = one(Tool::Twist, |s| s.strength = 1.0);
        let steps = [st];
        let turned = apply(&steps, [0.1, 0.0, 0.0]);
        assert!(geom::len(geom::sub(turned, [0.1, 0.0, 0.0])) > 1e-3);
        assert!(
            (geom::len(turned) - 0.1).abs() < 1e-9,
            "turning keeps the distance"
        );
        assert!(near(apply(&steps, [0.5, 0.0, 0.0]), [0.5, 0.0, 0.0]));
    }

    #[test]
    fn crease_is_sharp_and_lifts_the_centre_by_half_the_radius() {
        let st = one(Tool::Crease, |s| s.strength = 1.0);
        assert!(near(apply(std::slice::from_ref(&st), [0.0; 3]), [0.0, 0.25, 0.0]));
        let mid = apply(std::slice::from_ref(&st), [0.25, 0.0, 0.0]);
        assert!(mid[1] > 0.0 && mid[1] < 0.25);
    }

    #[test]
    fn ripple_is_zero_at_the_first_dab_and_a_quarter_wave_out_is_at_its_crest() {
        let mut st = one(Tool::Ripple, |s| {
            s.strength = 1.0;
            s.length = 0.4;
        });
        st.dabs = vec![dab_at([0.0; 3], Y), dab_at([0.0, 0.0, 0.3], Y)];
        st.radius = 10.0;
        let crest = apply(std::slice::from_ref(&st), [0.0, 0.0, 0.1]);
        assert!((crest[1] - 0.25 * 0.4 * 1.0).abs() < 1e-9, "{crest:?}");
        assert!(near(apply(std::slice::from_ref(&st), [0.0; 3]), [0.0; 3]));
    }

    #[test]
    fn mirror_makes_a_symmetric_push_symmetric() {
        let mut st = one(Tool::Push, |s| {
            s.strength = 1.0;
            s.mirror = true;
        });
        st.dabs = vec![dab_at([0.1, 0.0, 0.0], Y), dab_at([-0.1, 0.0, 0.0], Y)];
        st.radius = 0.3;
        let steps = [st];
        let left = apply(&steps, [-0.05, 0.0, 0.0]);
        let right = apply(&steps, [0.05, 0.0, 0.0]);
        assert!(near(left, [-right[0], right[1], right[2]]), "{left:?} {right:?}");
    }

    #[test]
    fn a_dab_on_the_centre_line_skips_its_mirror() {
        let mut st = one(Tool::Push, |s| {
            s.strength = 1.0;
            s.mirror = true;
        });
        st.radius = 0.5;
        let plain = one(Tool::Push, |s| s.strength = 1.0);
        assert!(near(
            apply(std::slice::from_ref(&st), [0.0; 3]),
            apply(std::slice::from_ref(&plain), [0.0; 3])
        ));
    }

    #[test]
    fn place_moves_the_piece_about_its_pivot_with_scale_then_turn() {
        let mut st = Step::new(Tool::Place, Reach::Slots(vec![Slot::Nose]));
        st.pivot = [1.0, 0.0, 0.0];
        st.scale = [2.0, 2.0, 2.0];
        st.move_ = [0.0, 0.0, 1.0];
        assert!(near(
            apply(std::slice::from_ref(&st), [1.5, 0.0, 0.0]),
            [2.0, 0.0, 1.0]
        ));
        st.scale = [1.0; 3];
        st.move_ = ZERO;
        st.turn = [0.0, 0.0, PI / 2.0];
        assert!(near(
            apply(std::slice::from_ref(&st), [2.0, 0.0, 0.0]),
            [1.0, 1.0, 0.0]
        ));
    }

    #[test]
    fn taper_keeps_the_axis_and_pinches_the_others_toward_the_pivot_at_the_edge() {
        let mut st = Step::new(Tool::Taper, Reach::Slots(vec![Slot::Nose]));
        st.axis = 2;
        st.length = 1.0;
        st.strength = 1.0;
        assert!(near(apply(std::slice::from_ref(&st), [0.0, 0.0, 0.0]), [0.0; 3]));
        assert!(near(
            apply(std::slice::from_ref(&st), [0.2, 0.0, 1.0]),
            [0.4, 0.0, 1.0]
        ));
        assert!(near(
            apply(std::slice::from_ref(&st), [0.2, 0.0, 5.0]),
            [0.4, 0.0, 5.0]
        ));
    }

    #[test]
    fn bend_moves_toward_along_the_square_of_the_distance_from_the_pivot() {
        let mut st = Step::new(Tool::Bend, Reach::Slots(vec![Slot::Nose]));
        st.axis = 2;
        st.toward = 0;
        st.length = 2.0;
        st.strength = 1.0;
        assert!(near(apply(std::slice::from_ref(&st), [0.0, 0.0, 0.0]), [0.0; 3]));
        assert!(near(
            apply(std::slice::from_ref(&st), [0.0, 0.0, 2.0]),
            [2.0, 0.0, 2.0]
        ));
    }

    #[test]
    fn spin_turns_the_piece_right_handed_about_its_axis_by_half_a_turn_at_the_edge() {
        let mut st = Step::new(Tool::Spin, Reach::Slots(vec![Slot::Nose]));
        st.axis = 0;
        st.length = 1.0;
        st.strength = 1.0;
        let out = apply(std::slice::from_ref(&st), [1.0, 0.0, 0.0]);
        assert!(near(out, [1.0, 0.0, 0.0]), "the axis itself stays: {out:?}");
        let edge = apply(std::slice::from_ref(&st), [1.0, 0.1, 0.0]);
        assert!(near(edge, [1.0, -0.1, 0.0]), "half a turn about x: {edge:?}");
        assert!(near(rotate(Y, X, PI / 2.0), Z), "y turns towards z about x");
    }

    #[test]
    fn wave_lifts_toward_by_a_tenth_of_the_length_at_a_quarter_period() {
        let mut st = Step::new(Tool::Wave, Reach::Slots(vec![Slot::Nose]));
        st.axis = 2;
        st.toward = 1;
        st.length = 1.0;
        st.waves = 1.0;
        st.strength = 1.0;
        let crest = apply(std::slice::from_ref(&st), [0.0, 0.0, 0.5]);
        assert!((crest[1] - 0.1).abs() < 1e-9, "{crest:?}");
        assert!(near(apply(std::slice::from_ref(&st), [0.0, 0.0, 0.0]), [0.0; 3]));
    }

    #[test]
    fn a_step_on_the_side_of_the_car_leaves_the_other_side_alone() {
        let mut st = one(Tool::Grab, |s| {
            s.move_ = [0.0, 0.0, 0.1];
            s.side = Some(1.0);
            s.radius = 3.0;
        });
        st.dabs = vec![dab_at([0.0; 3], Y)];
        let pre = [prepare(&st)];
        let pre: Vec<&Prepared> = pre.iter().collect();
        let (left, _, _) = frame(&pre, [-0.1, 0.0, 0.0], Y, X);
        let (right, _, _) = frame(&pre, [0.1, 0.0, 0.0], Y, X);
        assert!(near(left, [-0.1, 0.0, 0.0]));
        assert!(right[2] > 0.09 && right[2] < 0.1 && right[0] == 0.1, "{right:?}");
    }

    #[test]
    fn two_vertices_at_one_place_take_the_same_place_normal_and_tangent() {
        let mut st = one(Tool::Push, |s| s.strength = 0.7);
        st.radius = 0.4;
        let pre = [prepare(&st)];
        let pre: Vec<&Prepared> = pre.iter().collect();
        let r = [0.05, 0.0, 0.02];
        let a = frame(&pre, r, [0.1, 0.9, 0.0], X);
        let b = frame(&pre, r, [0.1, 0.9, 0.0], X);
        assert_eq!(a, b);
    }

    #[test]
    fn a_flat_untouched_surface_keeps_its_normal_and_tangent() {
        let st = one(Tool::Grab, |s| s.move_ = [0.0; 3]);
        let pre = [prepare(&st)];
        let pre: Vec<&Prepared> = pre.iter().collect();
        let (p, n, t) = frame(&pre, [0.3, 0.0, 0.3], Y, Z);
        assert!(near(p, [0.3, 0.0, 0.3]));
        assert!(near(n, Y) && near(t, Z), "{n:?} {t:?}");
    }

    #[test]
    fn a_push_tilts_the_normal_on_the_slope_of_the_bulge() {
        let st = one(Tool::Push, |s| s.strength = 1.0);
        let pre = [prepare(&st)];
        let pre: Vec<&Prepared> = pre.iter().collect();
        let (_, centre, _) = frame(&pre, [0.0; 3], Y, X);
        assert!(
            geom::len(geom::sub(centre, Y)) < 0.01,
            "the top of the bulge is flat: {centre:?}"
        );
        let (_, slope, _) = frame(&pre, [0.25, 0.0, 0.0], Y, X);
        assert!(slope[0].abs() > 0.01 && slope[1] > 0.5, "{slope:?}");
        assert!(geom::len(slope) > 0.999, "{slope:?}");
    }
}
