use super::Vertex;
use crate::{Error, Result};

/// Usage codes of the declaration table of a mesh level.
pub const POSITION: u32 = 1;
pub const NORMAL: u32 = 2;
pub const TANGENT: u32 = 3;
pub const TEXCOORD: u32 = 5;
pub const BONE: u32 = 7;

/// The stride of a vertex stream's position, which decides its format: 12 bytes is three floats, 8 is four halves.
pub const POSITION_F32: usize = 12;
pub const HALF4: usize = 8;
pub const UNORM16X2: usize = 4;
pub const BYTE4: usize = 4;

pub fn f16_to_f32(h: u16) -> f32 {
    let sign = (h as u32 >> 15) << 31;
    let exp = (h as u32 >> 10) & 0x1f;
    let mant = h as u32 & 0x3ff;
    let bits = if exp == 0 {
        if mant == 0 {
            sign
        } else {
            let mut e = 113u32;
            let mut m = mant;
            while m & 0x400 == 0 {
                m <<= 1;
                e -= 1;
            }
            sign | (e << 23) | ((m & 0x3ff) << 13)
        }
    } else if exp == 31 {
        sign | (0xff << 23) | (mant << 13)
    } else {
        sign | ((exp + 112) << 23) | (mant << 13)
    };
    f32::from_bits(bits)
}

pub fn f32_to_f16(v: f32) -> u16 {
    let x = v.to_bits();
    let sign = ((x >> 16) & 0x8000) as u16;
    let exp = ((x >> 23) & 0xff) as i32;
    let mant = x & 0x007f_ffff;
    if exp == 0xff {
        return sign | 0x7c00 | if mant != 0 { 0x200 } else { 0 };
    }
    let e = exp - 127 + 15;
    if e >= 31 {
        return sign | 0x7c00;
    }
    if e <= 0 {
        if e < -10 {
            return sign;
        }
        let m = mant | 0x0080_0000;
        let shift = (14 - e) as u32;
        let mut h = (m >> shift) as u16;
        let rem = m & ((1 << shift) - 1);
        let half = 1 << (shift - 1);
        if rem > half || (rem == half && h & 1 == 1) {
            h += 1;
        }
        return sign | h;
    }
    let mut h = ((e as u32) << 10 | (mant >> 13)) as u16;
    let rem = mant & 0x1fff;
    if rem > 0x1000 || (rem == 0x1000 && h & 1 == 1) {
        h += 1;
    }
    sign | h
}

fn unorm16(v: f32) -> u16 {
    (v.clamp(0.0, 1.0) * 65535.0).round() as u16
}

fn unsupported(usage: u32, index: u32, stride: usize) -> Error {
    Error::Format(format!(
        "vertex stream with usage {usage}, index {index} and stride {stride} is not one this model reads"
    ))
}

fn half(b: &[u8], at: usize) -> f32 {
    f16_to_f32(u16::from_le_bytes([b[at], b[at + 1]]))
}

fn u16_at(b: &[u8], at: usize) -> u16 {
    u16::from_le_bytes([b[at], b[at + 1]])
}

fn f32_at(b: &[u8], at: usize) -> f32 {
    f32::from_le_bytes([b[at], b[at + 1], b[at + 2], b[at + 3]])
}

/// Sets the attribute that the stream `usage`/`index` holds from its `stride`-byte element at the start of `b`.
pub fn decode(v: &mut Vertex, usage: u32, index: u32, stride: usize, b: &[u8]) -> Result<()> {
    match (usage, index, stride) {
        (POSITION, _, POSITION_F32) => v.pos = [f32_at(b, 0), f32_at(b, 4), f32_at(b, 8)],
        (POSITION, _, HALF4) => v.pos = [half(b, 0), half(b, 2), half(b, 4)],
        (NORMAL, _, HALF4) => v.normal = [half(b, 0), half(b, 2), half(b, 4)],
        (TANGENT, _, HALF4) => v.tangent = [half(b, 0), half(b, 2), half(b, 4), half(b, 6)],
        (TEXCOORD, 0, HALF4) => v.uv = [half(b, 0), half(b, 2), half(b, 4), half(b, 6)],
        (TEXCOORD, 1, UNORM16X2) => {
            v.uv1 = [
                u16_at(b, 0) as f32 / 65535.0,
                u16_at(b, 2) as f32 / 65535.0,
                0.0,
                0.0,
            ];
        }
        (TEXCOORD, 1, HALF4) => v.uv1 = [half(b, 0), half(b, 2), half(b, 4), half(b, 6)],
        (BONE, _, HALF4) => {
            v.bone = u16_at(b, 0);
            v.extra = [u16_at(b, 2), u16_at(b, 4), u16_at(b, 6)];
        }
        (BONE, _, BYTE4) => {
            v.bone = b[0] as u16;
            v.extra = [b[1] as u16, b[2] as u16, b[3] as u16];
        }
        _ => return Err(unsupported(usage, index, stride)),
    }
    Ok(())
}

/// Appends the `stride`-byte element of the stream `usage`/`index` for `v` to `out`.
pub fn encode(out: &mut Vec<u8>, usage: u32, index: u32, stride: usize, v: &Vertex) -> Result<()> {
    let half4 = |out: &mut Vec<u8>, a: [f32; 4]| {
        for x in a {
            out.extend_from_slice(&f32_to_f16(x).to_le_bytes());
        }
    };
    match (usage, index, stride) {
        (POSITION, _, POSITION_F32) => {
            for x in v.pos {
                out.extend_from_slice(&x.to_le_bytes());
            }
        }
        (POSITION, _, HALF4) => half4(out, [v.pos[0], v.pos[1], v.pos[2], 1.0]),
        (NORMAL, _, HALF4) => half4(out, [v.normal[0], v.normal[1], v.normal[2], 1.0]),
        (TANGENT, _, HALF4) => half4(out, v.tangent),
        (TEXCOORD, 0, HALF4) => half4(out, v.uv),
        (TEXCOORD, 1, UNORM16X2) => {
            out.extend_from_slice(&unorm16(v.uv1[0]).to_le_bytes());
            out.extend_from_slice(&unorm16(v.uv1[1]).to_le_bytes());
        }
        (TEXCOORD, 1, HALF4) => half4(out, v.uv1),
        (BONE, _, HALF4) => {
            for x in [v.bone, v.extra[0], v.extra[1], v.extra[2]] {
                out.extend_from_slice(&x.to_le_bytes());
            }
        }
        (BONE, _, BYTE4) => {
            let bytes = [v.bone, v.extra[0], v.extra[1], v.extra[2]];
            if bytes.iter().any(|&x| x > 255) {
                return Err(Error::Format(format!(
                    "bone {} does not fit a byte stream",
                    v.bone
                )));
            }
            out.extend(bytes.iter().map(|&x| x as u8));
        }
        _ => return Err(unsupported(usage, index, stride)),
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn half_floats_round_trip_every_finite_value() {
        for bits in 0..=u16::MAX {
            let f = f16_to_f32(bits);
            if f.is_finite() {
                assert_eq!(f32_to_f16(f), bits, "value {bits:#x} = {f}");
            }
        }
    }

    #[test]
    fn half_conversion_rounds_to_nearest() {
        let one_and_a_bit = 1.0 + 1.0 / 1024.0;
        assert_eq!(f16_to_f32(f32_to_f16(one_and_a_bit)), one_and_a_bit);
        assert_eq!(f32_to_f16(65520.0), 0x7c00);
        assert_eq!(f32_to_f16(0.1), 0x2e66);
    }

    #[test]
    fn stream_elements_round_trip() {
        let v = Vertex {
            pos: [1.5, -2.25, 3.0],
            normal: [0.0, 1.0, 0.0],
            tangent: [1.0, 0.0, 0.0, -1.0],
            uv: [0.25, 0.5, 0.75, 1.0],
            uv1: [0.0, 1.0, 0.5, 0.25],
            bone: 17,
            extra: [127, 0, 1],
        };
        for (usage, index, stride) in [
            (POSITION, 0, POSITION_F32),
            (POSITION, 0, HALF4),
            (NORMAL, 0, HALF4),
            (TANGENT, 0, HALF4),
            (TEXCOORD, 0, HALF4),
            (TEXCOORD, 1, UNORM16X2),
            (TEXCOORD, 1, HALF4),
            (BONE, 0, HALF4),
            (BONE, 0, BYTE4),
        ] {
            let mut bytes = Vec::new();
            encode(&mut bytes, usage, index, stride, &v).unwrap();
            assert_eq!(bytes.len(), stride);
            let mut back = Vertex::default();
            decode(&mut back, usage, index, stride, &bytes).unwrap();
            match usage {
                POSITION => assert_eq!(back.pos, v.pos),
                NORMAL => assert_eq!(back.normal, v.normal),
                TANGENT => assert_eq!(back.tangent, v.tangent),
                TEXCOORD if index == 0 => assert_eq!(back.uv, v.uv),
                TEXCOORD if index == 1 && stride == UNORM16X2 => assert_eq!(back.uv1[..2], v.uv1[..2]),
                TEXCOORD if index == 1 => assert_eq!(back.uv1, v.uv1),
                TEXCOORD => assert_eq!(back.uv, v.uv),
                _ => assert_eq!((back.bone, back.extra), (v.bone, v.extra)),
            }
        }
    }

    #[test]
    fn unknown_stream_is_refused() {
        let mut v = Vertex::default();
        assert!(decode(&mut v, 9, 0, 8, &[0; 8]).is_err());
        assert!(encode(&mut Vec::new(), POSITION, 0, 16, &v).is_err());
    }

    #[test]
    fn bone_too_big_for_a_byte_stream_is_refused() {
        let v = Vertex {
            bone: 300,
            ..Vertex::default()
        };
        assert!(encode(&mut Vec::new(), BONE, 0, BYTE4, &v).is_err());
    }

    #[test]
    fn texcoord_one_takes_the_format_of_the_stream_it_is_written_to() {
        let unorm = Vertex {
            uv1: [0.25, 0.75, 0.0, 0.0],
            ..Vertex::default()
        };
        let mut bytes = Vec::new();
        encode(&mut bytes, TEXCOORD, 1, UNORM16X2, &unorm).unwrap();
        assert_eq!(bytes.len(), UNORM16X2);
        let mut half = Vec::new();
        encode(&mut half, TEXCOORD, 1, HALF4, &unorm).unwrap();
        assert_eq!(half.len(), HALF4);
        let mut back = Vertex::default();
        decode(&mut back, TEXCOORD, 1, HALF4, &half).unwrap();
        assert_eq!(back.uv1, [0.25, 0.75, 0.0, 0.0]);
    }

    #[test]
    fn texcoord_one_from_half_floats_keeps_two_components_in_unorm() {
        let four = Vertex {
            uv1: [0.25, 0.75, 0.5, 1.0],
            ..Vertex::default()
        };
        let mut half = Vec::new();
        encode(&mut half, TEXCOORD, 1, HALF4, &four).unwrap();
        let mut decoded = Vertex::default();
        decode(&mut decoded, TEXCOORD, 1, HALF4, &half).unwrap();
        let mut unorm = Vec::new();
        encode(&mut unorm, TEXCOORD, 1, UNORM16X2, &decoded).unwrap();
        assert_eq!(unorm.len(), UNORM16X2);
        let mut back = Vertex::default();
        decode(&mut back, TEXCOORD, 1, UNORM16X2, &unorm).unwrap();
        assert!((back.uv1[0] - 0.25).abs() < 1e-4 && (back.uv1[1] - 0.75).abs() < 1e-4);
    }
}
