//! A pak v11 writer for the build's own files: uncompressed, unencrypted, with the path hash index and the full
//! directory index UnrealPak writes, so the game mounts it like any of its patch paks. Stands in for
//! `swofty_formats::unreal::pak::PakWriter` under the same names until that lands.

use std::collections::BTreeMap;
use std::path::Path;

use sha1::{Digest, Sha1};

use crate::{Result, io_err};

const MAGIC: u32 = 0x5A6F_12E1;
const VERSION: u32 = 11;
const COMPRESSION_SLOTS: usize = 5;
const COMPRESSION_NAME: usize = 32;

/// The files of one pak under its mount point, by their paths below it.
#[derive(Debug, Clone, Default)]
pub struct PakWriter {
    mount: String,
    files: BTreeMap<String, Vec<u8>>,
}

impl PakWriter {
    pub fn new(mount: &str) -> Self {
        Self {
            mount: mount.to_owned(),
            files: BTreeMap::new(),
        }
    }

    /// Adds `bytes` as `path` below the mount point; a second file at the same path replaces the first.
    pub fn add(&mut self, path: &str, bytes: Vec<u8>) -> &mut Self {
        self.files.insert(path.trim_start_matches('/').to_owned(), bytes);
        self
    }

    pub fn len(&self) -> usize {
        self.files.len()
    }

    pub fn is_empty(&self) -> bool {
        self.files.is_empty()
    }

    pub fn to_bytes(&self) -> Vec<u8> {
        let mut out = Vec::new();
        let mut encoded = Vec::new();
        let mut at = BTreeMap::new();
        for (path, bytes) in &self.files {
            let offset = out.len() as u64;
            let hash: [u8; 20] = Sha1::digest(bytes).into();
            entry_header(&mut out, 0, bytes.len() as u64, &hash);
            out.extend_from_slice(bytes);
            at.insert(path.as_str(), encoded.len() as u32);
            encode_entry(&mut encoded, offset, bytes.len() as u64);
        }
        let seed = u64::from(crc32(self.mount.to_lowercase().as_bytes()));
        let path_hashes = path_hash_index(&at, seed);
        let directories = directory_index(&at);

        let index_at = out.len() as u64;
        let mut index = Vec::new();
        fstring(&mut index, &self.mount);
        index.extend_from_slice(&(self.files.len() as u32).to_le_bytes());
        index.extend_from_slice(&seed.to_le_bytes());
        let path_hashes_at = index_at + index_len(&self.mount, encoded.len());
        let directories_at = path_hashes_at + path_hashes.len() as u64;
        for (offset, blob) in [(path_hashes_at, &path_hashes), (directories_at, &directories)] {
            index.extend_from_slice(&1u32.to_le_bytes());
            index.extend_from_slice(&offset.to_le_bytes());
            index.extend_from_slice(&(blob.len() as u64).to_le_bytes());
            index.extend_from_slice(&Sha1::digest(blob));
        }
        index.extend_from_slice(&(encoded.len() as u32).to_le_bytes());
        index.extend_from_slice(&encoded);
        index.extend_from_slice(&0u32.to_le_bytes());
        debug_assert_eq!(index.len() as u64, index_len(&self.mount, encoded.len()));

        out.extend_from_slice(&index);
        out.extend_from_slice(&path_hashes);
        out.extend_from_slice(&directories);
        out.extend_from_slice(&[0; 16]);
        out.push(0);
        out.extend_from_slice(&MAGIC.to_le_bytes());
        out.extend_from_slice(&VERSION.to_le_bytes());
        out.extend_from_slice(&index_at.to_le_bytes());
        out.extend_from_slice(&(index.len() as u64).to_le_bytes());
        out.extend_from_slice(&Sha1::digest(&index));
        out.extend_from_slice(&[0; COMPRESSION_SLOTS * COMPRESSION_NAME]);
        out
    }

    pub fn write(&self, out: &Path) -> Result<()> {
        std::fs::write(out, self.to_bytes()).map_err(io_err(out))
    }
}

/// The primary index's length for a mount point and an encoded entries blob, both path indexes present.
fn index_len(mount: &str, encoded: usize) -> u64 {
    let mut probe = Vec::new();
    fstring(&mut probe, mount);
    (probe.len() + 4 + 8 + 2 * (4 + 8 + 8 + 20) + 4 + encoded + 4) as u64
}

/// The legacy header an uncompressed entry carries before its data: offset, size, uncompressed size, compression
/// method, SHA-1, flags and compression block size.
fn entry_header(out: &mut Vec<u8>, offset: u64, size: u64, hash: &[u8; 20]) {
    out.extend_from_slice(&offset.to_le_bytes());
    out.extend_from_slice(&size.to_le_bytes());
    out.extend_from_slice(&size.to_le_bytes());
    out.extend_from_slice(&0u32.to_le_bytes());
    out.extend_from_slice(hash);
    out.push(0);
    out.extend_from_slice(&0u32.to_le_bytes());
}

/// An uncompressed entry the v10 way: flags, then the offset and size, 32 bits each when they fit.
fn encode_entry(out: &mut Vec<u8>, offset: u64, size: u64) {
    let offset32 = u32::try_from(offset).ok();
    let size32 = u32::try_from(size).ok();
    let flags = (u32::from(size32.is_some()) << 29)
        | (u32::from(size32.is_some()) << 30)
        | (u32::from(offset32.is_some()) << 31);
    out.extend_from_slice(&flags.to_le_bytes());
    match offset32 {
        Some(o) => out.extend_from_slice(&o.to_le_bytes()),
        None => out.extend_from_slice(&offset.to_le_bytes()),
    }
    match size32 {
        Some(s) => out.extend_from_slice(&s.to_le_bytes()),
        None => out.extend_from_slice(&size.to_le_bytes()),
    }
}

fn path_hash_index(at: &BTreeMap<&str, u32>, seed: u64) -> Vec<u8> {
    let mut out = Vec::new();
    out.extend_from_slice(&(at.len() as u32).to_le_bytes());
    for (path, offset) in at {
        out.extend_from_slice(&path_hash(path, seed).to_le_bytes());
        out.extend_from_slice(&offset.to_le_bytes());
    }
    out.extend_from_slice(&0u32.to_le_bytes());
    out
}

/// Every folder from the root down, each with its files, folders named with a trailing `/` and the root `/`.
fn directory_index(at: &BTreeMap<&str, u32>) -> Vec<u8> {
    let mut dirs: BTreeMap<String, BTreeMap<&str, u32>> = BTreeMap::new();
    dirs.entry("/".into()).or_default();
    for (path, offset) in at {
        let (dir, name) = match path.rfind('/') {
            Some(i) => (format!("{}/", &path[..i]), &path[i + 1..]),
            None => ("/".to_owned(), *path),
        };
        let mut parent = dir.trim_end_matches('/');
        while let Some(i) = parent.rfind('/') {
            parent = &parent[..i];
            dirs.entry(format!("{parent}/")).or_default();
        }
        dirs.entry(dir).or_default().insert(name, *offset);
    }
    let mut out = Vec::new();
    out.extend_from_slice(&(dirs.len() as u32).to_le_bytes());
    for (dir, files) in &dirs {
        fstring(&mut out, dir);
        out.extend_from_slice(&(files.len() as u32).to_le_bytes());
        for (name, offset) in files {
            fstring(&mut out, name);
            out.extend_from_slice(&offset.to_le_bytes());
        }
    }
    out
}

/// The 64-bit FNV-1a of the lowercased path as UTF-16, offset by the pak's seed, as `FPakFile::HashPath` takes it.
pub fn path_hash(path: &str, seed: u64) -> u64 {
    let mut hash = 0xcbf2_9ce4_8422_2325u64.wrapping_add(seed);
    for unit in path.to_lowercase().encode_utf16() {
        for b in unit.to_le_bytes() {
            hash ^= u64::from(b);
            hash = hash.wrapping_mul(0x0000_0100_0000_01b3);
        }
    }
    hash
}

/// An `FString`: its length with the terminator, then ASCII, or a negative length and UTF-16 when it has more.
fn fstring(out: &mut Vec<u8>, s: &str) {
    if s.is_empty() {
        out.extend_from_slice(&0i32.to_le_bytes());
    } else if s.is_ascii() {
        out.extend_from_slice(&(s.len() as i32 + 1).to_le_bytes());
        out.extend_from_slice(s.as_bytes());
        out.push(0);
    } else {
        let units: Vec<u16> = s.encode_utf16().chain([0]).collect();
        out.extend_from_slice(&(-(units.len() as i32)).to_le_bytes());
        for u in units {
            out.extend_from_slice(&u.to_le_bytes());
        }
    }
}

fn crc32(bytes: &[u8]) -> u32 {
    let mut crc = !0u32;
    for &b in bytes {
        crc ^= u32::from(b);
        for _ in 0..8 {
            crc = (crc >> 1) ^ (0xEDB8_8320 & (crc & 1).wrapping_neg());
        }
    }
    !crc
}

#[cfg(test)]
mod tests {
    use super::*;

    const ENTRY_HEADER: usize = 8 + 8 + 8 + 4 + 20 + 1 + 4;

    fn read_fstring(b: &[u8], i: &mut usize) -> String {
        let n = i32::from_le_bytes(b[*i..*i + 4].try_into().unwrap());
        *i += 4;
        let n = n as usize;
        let s = String::from_utf8(b[*i..*i + n - 1].to_vec()).unwrap();
        *i += n;
        s
    }

    fn u32_at(b: &[u8], i: usize) -> u32 {
        u32::from_le_bytes(b[i..i + 4].try_into().unwrap())
    }

    fn u64_at(b: &[u8], i: usize) -> u64 {
        u64::from_le_bytes(b[i..i + 8].try_into().unwrap())
    }

    #[test]
    fn path_hash_matches_a_pak_unrealpak_wrote() {
        assert_eq!(
            path_hash("minimapBahrainBackground.svg", 0xba72_b38c),
            0x8e74_fc2e_2b16_c83b
        );
    }

    #[test]
    fn a_written_pak_reads_back_through_its_footer_index_and_directory_index() {
        let mut w = PakWriter::new("../../../");
        w.add(
            "F1Manager24/Content/UIGameface/swofty/core.js",
            b"define([], 1);".to_vec(),
        );
        w.add(
            "F1Manager24/Content/UIGameface/swofty/registry.json",
            b"{}".to_vec(),
        );
        w.add("F1Manager24/Content/UIGameface/js/a.js", b"a".to_vec());
        let b = w.to_bytes();

        let footer = b.len() - 221;
        assert_eq!(u32_at(&b, footer + 17), MAGIC);
        assert_eq!(u32_at(&b, footer + 21), VERSION);
        let index_at = u64_at(&b, footer + 25) as usize;
        let index_len = u64_at(&b, footer + 33) as usize;
        let index = &b[index_at..index_at + index_len];
        assert_eq!(&b[footer + 41..footer + 61], Sha1::digest(index).as_slice());

        let mut i = 0;
        assert_eq!(read_fstring(index, &mut i), "../../../");
        assert_eq!(u32_at(index, i), 3);
        i += 12;
        assert_eq!(u32_at(index, i), 1);
        i += 4 + 8 + 8 + 20;
        assert_eq!(u32_at(index, i), 1);
        let dir_at = u64_at(index, i + 4) as usize;
        let dir_len = u64_at(index, i + 12) as usize;
        let dirs = &b[dir_at..dir_at + dir_len];
        assert_eq!(&index[i + 20..i + 40], Sha1::digest(dirs).as_slice());
        i += 4 + 8 + 8 + 20;
        let encoded_len = u32_at(index, i) as usize;
        let encoded = &index[i + 4..i + 4 + encoded_len];

        let mut j = 0;
        let ndirs = u32_at(dirs, j);
        j += 4;
        let mut found = BTreeMap::new();
        for _ in 0..ndirs {
            let dir = read_fstring(dirs, &mut j);
            let nfiles = u32_at(dirs, j);
            j += 4;
            for _ in 0..nfiles {
                let name = read_fstring(dirs, &mut j);
                found.insert(format!("{dir}{name}"), u32_at(dirs, j) as usize);
                j += 4;
            }
        }
        let core = found["F1Manager24/Content/UIGameface/swofty/core.js"];
        assert_eq!(u32_at(encoded, core), 0xE000_0000);
        let offset = u32_at(encoded, core + 4) as usize;
        let size = u32_at(encoded, core + 8) as usize;
        let data = offset + ENTRY_HEADER;
        assert_eq!(&b[data..data + size], b"define([], 1);");
        assert_eq!(u64_at(&b, offset), 0);
        assert_eq!(u64_at(&b, offset + 8), size as u64);
        assert_eq!(found.len(), 3);
    }

    #[test]
    fn non_ascii_names_are_utf16() {
        let mut out = Vec::new();
        fstring(&mut out, "é");
        assert_eq!(out, [0xfe, 0xff, 0xff, 0xff, 0xe9, 0, 0, 0]);
    }
}
