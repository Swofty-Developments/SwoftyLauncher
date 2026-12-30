use super::*;

use crate::erp::decoders::{frame_len, unpacked};

#[test]
fn a_kept_decoder_reads_every_frame_as_a_new_one_does() {
    let small = b"track asset ".repeat(40);
    let large = b"livery ".repeat(1 << 19);
    let frames: Vec<(Vec<u8>, &[u8])> = [&small[..], &large, b""]
        .map(|data| (compress(data).unwrap(), data))
        .into();
    let (good, data) = &frames[0];
    let mut torn = good.clone();
    let end = torn.len() - 5;
    torn[end] ^= 0xff;
    for _ in 0..3 {
        for (raw, data) in &frames {
            assert_eq!(frame_len(raw).unwrap(), data.len() as u64);
            assert_eq!(unpacked(raw, data.len() as u64).unwrap(), *data);
        }
        for bad in [&torn[..], &good[..good.len() / 2], b"no frame"] {
            assert!(frame_len(bad).is_err());
            assert!(unpacked(bad, data.len() as u64).is_err());
        }
    }
}

#[test]
fn a_frame_unpacks_only_to_the_size_the_index_declares() {
    let data = b"track asset ".repeat(40);
    let raw = compress(&data).unwrap();
    let n = data.len() as u64;
    for size in [0, n - 1, n + 1, 1 << 20, u64::MAX] {
        let e = unpacked(&raw, size).unwrap_err().to_string();
        assert!(
            e.contains(&format!("does not decode to the {size} byte(s)")),
            "{e}"
        );
    }
    let two = [raw.clone(), raw].concat();
    assert_eq!(unpacked(&two, 2 * n).unwrap(), data.repeat(2));
}
