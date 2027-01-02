//! Block compressors for the BC1, BC3 and BC5 surfaces a texture can keep. BC7 is in `bc7_enc`. Each block takes its
//! two end colours (or two end values) from the extremes of its texels, and every texel takes the nearest entry of
//! the palette the decoder builds from those ends.

use crate::{Error, Result};

type Block = [[u8; 4]; 16];

fn c565(rgb: [u8; 3]) -> u16 {
    (u16::from(rgb[0] >> 3) << 11) | (u16::from(rgb[1] >> 2) << 5) | u16::from(rgb[2] >> 3)
}

fn expand(c: u16) -> [i32; 3] {
    let r = i32::from((c >> 11) & 31);
    let g = i32::from((c >> 5) & 63);
    let b = i32::from(c & 31);
    [(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)]
}

fn mix(a: [i32; 3], b: [i32; 3], wa: i32, wb: i32) -> [i32; 3] {
    std::array::from_fn(|k| (wa * a[k] + wb * b[k]) / 3)
}

fn dist(p: [u8; 4], c: [i32; 3]) -> i32 {
    (0..3).map(|k| (i32::from(p[k]) - c[k]).pow(2)).sum()
}

/// One BC1 colour block in its four-colour form, which BC3 uses too.
fn colour_block(px: &Block) -> [u8; 8] {
    let mut lo = [255u8; 3];
    let mut hi = [0u8; 3];
    for p in px {
        for k in 0..3 {
            lo[k] = lo[k].min(p[k]);
            hi[k] = hi[k].max(p[k]);
        }
    }
    let (mut c0, mut c1) = (c565(hi), c565(lo));
    if c0 < c1 {
        std::mem::swap(&mut c0, &mut c1);
    }
    if c0 == c1 {
        if c0 > 0 {
            c1 -= 1;
        } else {
            c0 = 1;
        }
    }
    let (a, b) = (expand(c0), expand(c1));
    let palette = [a, b, mix(a, b, 2, 1), mix(a, b, 1, 2)];
    let mut bits = 0u32;
    for (i, p) in px.iter().enumerate() {
        let k = (0..4).min_by_key(|&k| dist(*p, palette[k])).unwrap_or(0);
        bits |= (k as u32) << (2 * i);
    }
    let mut out = [0u8; 8];
    out[..2].copy_from_slice(&c0.to_le_bytes());
    out[2..4].copy_from_slice(&c1.to_le_bytes());
    out[4..].copy_from_slice(&bits.to_le_bytes());
    out
}

/// One BC4 block: a channel's two end values and the 3-bit index of each texel, in the eight-value form.
fn channel_block(v: [u8; 16]) -> [u8; 8] {
    let mut a0 = v.iter().copied().max().unwrap_or(0);
    let mut a1 = v.iter().copied().min().unwrap_or(0);
    if a0 == a1 {
        if a0 < 255 {
            a0 += 1;
        } else {
            a1 -= 1;
        }
    }
    let (x0, x1) = (i32::from(a0), i32::from(a1));
    let palette: [i32; 8] = std::array::from_fn(|k| match k {
        0 => x0,
        1 => x1,
        k => ((8 - k as i32) * x0 + (k as i32 - 1) * x1) / 7,
    });
    let mut bits = 0u64;
    for (i, &x) in v.iter().enumerate() {
        let k = (0..8)
            .min_by_key(|&k| (i32::from(x) - palette[k]).abs())
            .unwrap_or(0);
        bits |= (k as u64) << (3 * i);
    }
    let mut out = [0u8; 8];
    out[0] = a0;
    out[1] = a1;
    out[2..].copy_from_slice(&bits.to_le_bytes()[..6]);
    out
}

fn blocks(rgba: &[u8], w: usize, h: usize, mut each: impl FnMut(&Block, &mut Vec<u8>)) -> Result<Vec<u8>> {
    if w == 0 || h == 0 || !w.is_multiple_of(4) || !h.is_multiple_of(4) || rgba.len() != w * h * 4 {
        return Err(Error::Format(format!(
            "{w}x{h} RGBA must have sides that are multiples of 4 and {} bytes",
            w * h * 4
        )));
    }
    let mut out = Vec::new();
    for by in 0..h / 4 {
        for bx in 0..w / 4 {
            let mut block: Block = [[0; 4]; 16];
            for (i, texel) in block.iter_mut().enumerate() {
                let at = ((by * 4 + i / 4) * w + bx * 4 + i % 4) * 4;
                texel.copy_from_slice(&rgba[at..at + 4]);
            }
            each(&block, &mut out);
        }
    }
    Ok(out)
}

/// BC1 of straight RGBA; the alpha is dropped.
pub fn bc1(rgba: &[u8], w: usize, h: usize) -> Result<Vec<u8>> {
    blocks(rgba, w, h, |px, out| out.extend_from_slice(&colour_block(px)))
}

/// BC3: the alpha as a channel block, then the colour as a four-colour block.
pub fn bc3(rgba: &[u8], w: usize, h: usize) -> Result<Vec<u8>> {
    blocks(rgba, w, h, |px, out| {
        out.extend_from_slice(&channel_block(std::array::from_fn(|i| px[i][3])));
        out.extend_from_slice(&colour_block(px));
    })
}

/// BC5: the red channel, then the green, each a channel block.
pub fn bc5(rgba: &[u8], w: usize, h: usize) -> Result<Vec<u8>> {
    blocks(rgba, w, h, |px, out| {
        out.extend_from_slice(&channel_block(std::array::from_fn(|i| px[i][0])));
        out.extend_from_slice(&channel_block(std::array::from_fn(|i| px[i][1])));
    })
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::texture::{Codec, decode_pixels};

    fn gradient(w: usize, h: usize) -> Vec<u8> {
        (0..w * h)
            .flat_map(|i| {
                let (x, y) = (i % w, i / w);
                [
                    (x * 255 / (w - 1)) as u8,
                    (y * 255 / (h - 1)) as u8,
                    ((x + y) * 127 / (w + h - 2)) as u8,
                    255 - (x * 200 / (w - 1)) as u8,
                ]
            })
            .collect()
    }

    fn mean_error(a: &[u8], b: &[u8], channels: &[usize]) -> f64 {
        let mut sum = 0u64;
        let mut n = 0u64;
        for (p, q) in a.chunks_exact(4).zip(b.chunks_exact(4)) {
            for &c in channels {
                sum += u64::from(p[c].abs_diff(q[c]));
                n += 1;
            }
        }
        sum as f64 / n as f64
    }

    #[test]
    fn a_flat_block_decodes_to_its_colour() {
        let flat: Vec<u8> = [200, 120, 40, 255].repeat(16);
        let bc1 = bc1(&flat, 4, 4).unwrap();
        let out = decode_pixels(Codec::Bc1, 4, 4, &bc1).unwrap();
        assert!(mean_error(&out, &flat, &[0, 1, 2]) <= 4.0);
    }

    #[test]
    fn a_gradient_survives_each_format() {
        let (w, h) = (32, 16);
        let rgba = gradient(w, h);
        let bc1 = decode_pixels(Codec::Bc1, w as u32, h as u32, &bc1(&rgba, w, h).unwrap()).unwrap();
        assert!(mean_error(&bc1, &rgba, &[0, 1, 2]) < 8.0, "bc1");
        let bc3 = decode_pixels(Codec::Bc3, w as u32, h as u32, &bc3(&rgba, w, h).unwrap()).unwrap();
        assert!(mean_error(&bc3, &rgba, &[0, 1, 2]) < 8.0, "bc3 colour");
        assert!(mean_error(&bc3, &rgba, &[3]) < 4.0, "bc3 alpha");
        let bc5 = decode_pixels(Codec::Bc5, w as u32, h as u32, &bc5(&rgba, w, h).unwrap()).unwrap();
        assert!(mean_error(&bc5, &rgba, &[0]) < 4.0, "bc5 red");
        assert!(mean_error(&bc5, &rgba, &[1]) < 4.0, "bc5 green");
    }

    #[test]
    fn sizes_must_be_whole_blocks() {
        assert!(bc1(&[0; 6 * 4 * 4], 6, 4).is_err());
        assert!(bc5(&[0; 4], 1, 1).is_err());
    }
}
