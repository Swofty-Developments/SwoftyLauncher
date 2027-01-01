use super::Node;
use crate::{Error, Result};

pub type V3 = [f64; 3];
pub type M3 = [[f64; 3]; 3];

pub const IDENTITY: M3 = [[1.0, 0.0, 0.0], [0.0, 1.0, 0.0], [0.0, 0.0, 1.0]];

/// A node's world transform: a point `p` maps to `m * p + t`.
#[derive(Debug, Clone, Copy)]
pub struct Affine {
    pub m: M3,
    pub t: V3,
}

pub fn add(a: V3, b: V3) -> V3 {
    [a[0] + b[0], a[1] + b[1], a[2] + b[2]]
}

pub fn sub(a: V3, b: V3) -> V3 {
    [a[0] - b[0], a[1] - b[1], a[2] - b[2]]
}

pub fn scale(a: V3, k: f64) -> V3 {
    [a[0] * k, a[1] * k, a[2] * k]
}

pub fn dot(a: V3, b: V3) -> f64 {
    a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
}

pub fn cross(a: V3, b: V3) -> V3 {
    [
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    ]
}

pub fn len(a: V3) -> f64 {
    dot(a, a).sqrt()
}

pub fn normalized(a: V3) -> V3 {
    let l = len(a);
    if l > 1e-12 { scale(a, 1.0 / l) } else { a }
}

pub fn mul(a: M3, b: M3) -> M3 {
    let mut out = [[0.0; 3]; 3];
    for (i, row) in out.iter_mut().enumerate() {
        for (j, cell) in row.iter_mut().enumerate() {
            *cell = (0..3).map(|k| a[i][k] * b[k][j]).sum();
        }
    }
    out
}

pub fn mulv(a: M3, v: V3) -> V3 {
    [
        a[0][0] * v[0] + a[0][1] * v[1] + a[0][2] * v[2],
        a[1][0] * v[0] + a[1][1] * v[1] + a[1][2] * v[2],
        a[2][0] * v[0] + a[2][1] * v[1] + a[2][2] * v[2],
    ]
}

pub fn transpose(a: M3) -> M3 {
    [
        [a[0][0], a[1][0], a[2][0]],
        [a[0][1], a[1][1], a[2][1]],
        [a[0][2], a[1][2], a[2][2]],
    ]
}

pub fn inverse(a: M3) -> Option<M3> {
    let det = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1])
        - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0])
        + a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
    if det.abs() < 1e-18 {
        return None;
    }
    let c = |r: usize, k: usize| {
        let rows: Vec<usize> = (0..3).filter(|&x| x != r).collect();
        let cols: Vec<usize> = (0..3).filter(|&x| x != k).collect();
        let (p, q, s, t) = (rows[0], cols[0], rows[1], cols[1]);
        let minor = a[p][q] * a[s][t] - a[p][t] * a[s][q];
        if (r + k).is_multiple_of(2) { minor } else { -minor }
    };
    let mut adj = [[0.0; 3]; 3];
    for (r, row) in adj.iter_mut().enumerate() {
        for (k, cell) in row.iter_mut().enumerate() {
            *cell = c(k, r) / det;
        }
    }
    Some(adj)
}

/// The rotation of a unit quaternion `(x, y, z, w)`, as the game applies it.
pub fn quat_matrix(q: [f32; 4]) -> M3 {
    let (x, y, z, w) = (q[0] as f64, q[1] as f64, q[2] as f64, q[3] as f64);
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

/// The world transform of node `i`: each node scales, rotates and moves its point, then its parent does the same.
pub fn world(nodes: &[Node], i: usize) -> Result<Affine> {
    let mut m = IDENTITY;
    let mut t = [0.0; 3];
    let mut at = i;
    for _ in 0..=nodes.len() {
        let n = nodes
            .get(at)
            .ok_or_else(|| Error::Format(format!("node {at} is not in the car model")))?;
        let rs = mul(quat_matrix(n.q), diag(n.s));
        t = add(mulv(rs, t), to_f64(n.t));
        m = mul(rs, m);
        if n.parent < 0 {
            return Ok(Affine { m, t });
        }
        at = n.parent as usize;
    }
    Err(Error::Format(format!(
        "node {i} has a parent chain that never reaches the root"
    )))
}

/// The rotation part of the world transform of node `i`, without scale.
pub fn world_rotation(nodes: &[Node], i: usize) -> Result<M3> {
    let mut r = IDENTITY;
    let mut at = i;
    for _ in 0..=nodes.len() {
        let n = nodes
            .get(at)
            .ok_or_else(|| Error::Format(format!("node {at} is not in the car model")))?;
        r = mul(quat_matrix(n.q), r);
        if n.parent < 0 {
            return Ok(r);
        }
        at = n.parent as usize;
    }
    Err(Error::Format(format!(
        "node {i} has a parent chain that never reaches the root"
    )))
}

pub fn diag(s: [f32; 3]) -> M3 {
    [
        [s[0] as f64, 0.0, 0.0],
        [0.0, s[1] as f64, 0.0],
        [0.0, 0.0, s[2] as f64],
    ]
}

pub fn to_f64(v: [f32; 3]) -> V3 {
    [v[0] as f64, v[1] as f64, v[2] as f64]
}

impl Affine {
    pub fn apply(&self, p: V3) -> V3 {
        add(mulv(self.m, p), self.t)
    }

    /// Takes a world point back to this node's own space.
    pub fn invert(&self, p: V3) -> Result<V3> {
        let inv = inverse(self.m)
            .ok_or_else(|| Error::Format("a bone has a flat transform, so it cannot hold a vertex".into()))?;
        Ok(mulv(inv, sub(p, self.t)))
    }
}

/// A rotation of `deg` degrees about each axis, applied about x, then y, then z.
pub fn euler(deg: [f32; 3]) -> M3 {
    let (sx, cx) = (deg[0] as f64).to_radians().sin_cos();
    let (sy, cy) = (deg[1] as f64).to_radians().sin_cos();
    let (sz, cz) = (deg[2] as f64).to_radians().sin_cos();
    let rx = [[1.0, 0.0, 0.0], [0.0, cx, -sx], [0.0, sx, cx]];
    let ry = [[cy, 0.0, sy], [0.0, 1.0, 0.0], [-sy, 0.0, cy]];
    let rz = [[cz, -sz, 0.0], [sz, cz, 0.0], [0.0, 0.0, 1.0]];
    mul(rz, mul(ry, rx))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn inverse_undoes_a_matrix() {
        let a = [[2.0, 0.5, 0.0], [0.0, 1.5, 0.25], [0.1, 0.0, 3.0]];
        let id = mul(a, inverse(a).unwrap());
        for (i, row) in id.iter().enumerate() {
            for (j, &got) in row.iter().enumerate() {
                let want = if i == j { 1.0 } else { 0.0 };
                assert!((got - want).abs() < 1e-12, "cell {i},{j} = {got}");
            }
        }
    }

    #[test]
    fn quaternion_turns_x_towards_y_like_the_game() {
        let s = (std::f32::consts::FRAC_PI_4).sin();
        let c = (std::f32::consts::FRAC_PI_4).cos();
        let r = quat_matrix([0.0, 0.0, s, c]);
        let p = mulv(r, [1.0, 0.0, 0.0]);
        assert!(p[1] > 0.99 && p[0].abs() < 1e-6, "{p:?}");
    }

    #[test]
    fn euler_order_is_x_then_y_then_z() {
        let e = euler([0.0, 0.0, 90.0]);
        let p = mulv(e, [1.0, 0.0, 0.0]);
        assert!((p[1] - 1.0).abs() < 1e-9);
    }
}
