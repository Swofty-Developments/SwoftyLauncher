//! Cooked zen packages as UE 5.1 writes them: the package summary, name map, import map, export map and export bundles,
//! enough to read one export's serialized bytes and to swap them for bytes of another length.

use crate::bytes::Reader;
use crate::unreal::iostore::StoreEntry;
use crate::{Error, Result};

const SUMMARY_SIZE: usize = 44;
const EXPORT_SIZE: usize = 72;
const BUNDLE_SIZE: usize = 16;
const COMMAND_SERIALIZE: u32 = 1;

/// One entry of the export map. `serial_offset` is as stored: UE counts it in the cooked package, so the first
/// export starts at the summary's cooked header size, while some mod tools count it from the end of the zen header.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Export {
    pub serial_offset: u64,
    pub serial_size: u64,
    pub name: String,
    pub class_index: u64,
    pub public_export_hash: u64,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
struct Bundle {
    serial_offset: u64,
    first: u32,
    count: u32,
}

#[derive(Debug, Clone)]
pub struct Package<'a> {
    data: &'a [u8],
    pub header_size: usize,
    pub flags: u32,
    pub name: String,
    pub names: Vec<String>,
    pub imports: Vec<u64>,
    exports: Vec<Export>,
    serial_base: u64,
    export_map: usize,
    commands: Vec<(u32, u32)>,
    bundles: Vec<Bundle>,
    graph: usize,
}

fn names(r: &mut Reader) -> Result<Vec<String>> {
    let n = r.u32()? as usize;
    if n == 0 {
        return Ok(Vec::new());
    }
    let string_bytes = r.u32()? as usize;
    let _hash_version = r.u64()?;
    if n > r.data.len() / 10 {
        return Err(Error::Format(format!("the name map count {n} is out of range")));
    }
    r.take(8 * n)?;
    let headers = r.take(2 * n)?.to_vec();
    let start = r.pos;
    let mut out = Vec::with_capacity(n);
    for h in headers.chunks_exact(2) {
        let wide = h[0] & 0x80 != 0;
        let len = ((h[0] & 0x7f) as usize) << 8 | h[1] as usize;
        if wide {
            if (r.pos - start) % 2 == 1 {
                r.take(1)?;
            }
            let units: Vec<u16> = r
                .take(2 * len)?
                .chunks_exact(2)
                .map(|c| u16::from_le_bytes([c[0], c[1]]))
                .collect();
            out.push(String::from_utf16_lossy(&units));
        } else {
            out.push(r.take(len)?.iter().map(|&b| b as char).collect());
        }
    }
    if r.pos - start > string_bytes {
        return Err(Error::Format("the name map strings overrun their size".into()));
    }
    Ok(out)
}

impl<'a> Package<'a> {
    pub fn parse(data: &'a [u8]) -> Result<Self> {
        let mut r = Reader::new(data, 0);
        let has_versioning = r.u32()? != 0;
        let header_size = r.u32()? as usize;
        let name_index = r.u32()? as usize;
        let _name_number = r.u32()?;
        let flags = r.u32()?;
        let cooked_header_size = r.u32()? as u64;
        let mut offsets = [0usize; 5];
        for o in &mut offsets {
            *o = r.u32()? as usize;
        }
        let [hashes_at, imports_at, exports_at, bundle_entries_at, graph_at] = offsets;
        let ordered = SUMMARY_SIZE <= hashes_at
            && hashes_at <= imports_at
            && imports_at <= exports_at
            && exports_at <= bundle_entries_at
            && bundle_entries_at <= graph_at
            && graph_at <= header_size
            && header_size <= data.len();
        if !ordered {
            return Err(Error::Format(
                "the zen package summary offsets are out of order or past the data, so this is not a UE 5.1 cooked package"
                    .into(),
            ));
        }
        if has_versioning {
            r.take(4 + 4 + 4 + 4)?;
            let n = r.u32()? as usize;
            r.take(n.checked_mul(20).ok_or(Error::Eof(r.pos))?)?;
        }
        let names = names(&mut r)?;
        if r.pos > hashes_at {
            return Err(Error::Format("the name map runs into the import map".into()));
        }
        let name = names.get(name_index).cloned().ok_or_else(|| {
            Error::Format(format!(
                "the package name is name {name_index}, past the name map"
            ))
        })?;

        let mut r = Reader::new(data, imports_at);
        let imports = (0..(exports_at - imports_at) / 8)
            .map(|_| r.u64())
            .collect::<Result<Vec<_>>>()?;

        let mut exports = Vec::new();
        for i in 0..(bundle_entries_at - exports_at) / EXPORT_SIZE {
            let mut r = Reader::new(data, exports_at + i * EXPORT_SIZE);
            let serial_offset = r.u64()?;
            let serial_size = r.u64()?;
            let name_at = r.u32()? as usize;
            r.u32()?;
            let _outer = r.u64()?;
            let class_index = r.u64()?;
            r.u64()?;
            r.u64()?;
            let public_export_hash = r.u64()?;
            let name = names.get(name_at).cloned().unwrap_or_default();
            exports.push(Export {
                serial_offset,
                serial_size,
                name,
                class_index,
                public_export_hash,
            });
        }

        let mut r = Reader::new(data, bundle_entries_at);
        let commands = (0..(graph_at - bundle_entries_at) / 8)
            .map(|_| Ok((r.u32()?, r.u32()?)))
            .collect::<Result<Vec<_>>>()?;
        let mut bundles = Vec::new();
        let mut covered = 0usize;
        let mut r = Reader::new(data, graph_at);
        while covered < commands.len() {
            if r.pos + BUNDLE_SIZE > header_size {
                return Err(Error::Format(
                    "the export bundle headers run past the package header".into(),
                ));
            }
            let b = Bundle {
                serial_offset: r.u64()?,
                first: r.u32()?,
                count: r.u32()?,
            };
            if b.first as usize != covered || b.count == 0 {
                return Err(Error::Format(format!(
                    "export bundle {} covers commands {}..{}, expected to start at {covered}",
                    bundles.len(),
                    b.first,
                    b.first as u64 + b.count as u64
                )));
            }
            covered += b.count as usize;
            bundles.push(b);
        }
        if covered != commands.len() {
            return Err(Error::Format(
                "the export bundles do not cover the bundle entries".into(),
            ));
        }
        for &(export, _) in &commands {
            if export as usize >= exports.len() {
                return Err(Error::Format(format!(
                    "a bundle entry names export {export}, past the export map"
                )));
            }
        }

        let serial_base = if exports.iter().all(|e| e.serial_offset >= cooked_header_size) {
            cooked_header_size
        } else {
            0
        };
        let data_len = (data.len() - header_size) as u64;
        for (i, e) in exports.iter().enumerate() {
            let end = (e.serial_offset - serial_base).checked_add(e.serial_size);
            if end.is_none_or(|end| end > data_len) {
                return Err(Error::Format(format!(
                    "export {i} ({}) lies outside the package's {data_len} bytes of export data",
                    e.name
                )));
            }
        }
        Ok(Self {
            data,
            header_size,
            flags,
            name,
            names,
            imports,
            exports,
            serial_base,
            export_map: exports_at,
            commands,
            bundles,
            graph: graph_at,
        })
    }

    pub fn exports(&self) -> &[Export] {
        &self.exports
    }

    pub fn export_bundle_count(&self) -> usize {
        self.bundles.len()
    }

    pub fn export_data(&self, export: usize) -> Result<&'a [u8]> {
        let e = self
            .exports
            .get(export)
            .ok_or_else(|| Error::Format(format!("the package has no export {export}")))?;
        let start = self.data_at(e);
        Ok(&self.data[start..start + e.serial_size as usize])
    }

    fn data_at(&self, e: &Export) -> usize {
        self.header_size + (e.serial_offset - self.serial_base) as usize
    }

    /// The store entry a container header needs for this package, when it imports no other packages. A package
    /// that does needs the imported package ids from the container it was cooked into.
    pub fn standalone_store_entry(&self) -> Result<StoreEntry> {
        const PACKAGE_IMPORT: u64 = 2;
        if self.imports.iter().any(|&i| i >> 62 == PACKAGE_IMPORT) {
            return Err(Error::Format(format!(
                "{} imports other packages, so its store entry has to come from the container it was cooked into",
                self.name
            )));
        }
        Ok(StoreEntry {
            export_count: self.exports.len() as i32,
            export_bundle_count: self.bundles.len() as i32,
            imported_packages: Vec::new(),
            shader_map_hashes: Vec::new(),
        })
    }

    fn bundle_offsets(&self, sizes: &[u64]) -> Vec<u64> {
        let mut at = 0;
        self.bundles
            .iter()
            .map(|b| {
                let start = at;
                for &(export, command) in &self.commands[b.first as usize..(b.first + b.count) as usize] {
                    if command == COMMAND_SERIALIZE {
                        at += sizes[export as usize];
                    }
                }
                start
            })
            .collect()
    }

    /// The package with export `export`'s serialized bytes replaced by `bytes`, of any length. The exports after
    /// it move, so their offsets, and the export bundles' serial offsets, are rewritten.
    pub fn replace_export(&self, export: usize, bytes: &[u8]) -> Result<Vec<u8>> {
        let old = self
            .exports
            .get(export)
            .ok_or_else(|| Error::Format(format!("the package has no export {export}")))?;
        let sizes: Vec<u64> = self.exports.iter().map(|e| e.serial_size).collect();
        let bundles_follow_sizes = self
            .bundle_offsets(&sizes)
            .iter()
            .zip(&self.bundles)
            .all(|(&want, b)| want == b.serial_offset);
        let old_end = old.serial_offset + old.serial_size;
        for (i, e) in self.exports.iter().enumerate() {
            let overlaps = e.serial_offset < old_end && e.serial_offset + e.serial_size > old.serial_offset;
            if i != export && overlaps && e.serial_size > 0 {
                return Err(Error::Format(format!(
                    "export {i} overlaps export {export}, so the package cannot be resized"
                )));
            }
        }

        let start = self.data_at(old);
        let end = start + old.serial_size as usize;
        let mut out = Vec::with_capacity(self.data.len() - (end - start) + bytes.len());
        out.extend_from_slice(&self.data[..start]);
        out.extend_from_slice(bytes);
        out.extend_from_slice(&self.data[end..]);

        let new_size = bytes.len() as u64;
        let mut new_sizes = sizes;
        new_sizes[export] = new_size;
        for (i, e) in self.exports.iter().enumerate() {
            let at = self.export_map + i * EXPORT_SIZE;
            if i == export {
                out[at + 8..at + 16].copy_from_slice(&new_size.to_le_bytes());
            } else if e.serial_offset > old.serial_offset
                || (e.serial_offset == old.serial_offset && i > export)
            {
                let moved = e.serial_offset - old.serial_size + new_size;
                out[at..at + 8].copy_from_slice(&moved.to_le_bytes());
            }
        }
        if bundles_follow_sizes {
            for (i, offset) in self.bundle_offsets(&new_sizes).into_iter().enumerate() {
                let at = self.graph + i * BUNDLE_SIZE;
                out[at..at + 8].copy_from_slice(&offset.to_le_bytes());
            }
        }
        Ok(out)
    }

    /// Where in export `export` a byte array (an `i32` count and that many bytes) starting with `prefix` begins:
    /// the offset of its count, from the start of the export's bytes.
    pub fn find_byte_array(&self, export: usize, prefix: &[u8]) -> Result<Option<usize>> {
        let data = self.export_data(export)?;
        let mut from = 0;
        while let Some(i) = find(&data[from..], prefix).map(|i| i + from) {
            if i >= 4 {
                let n = u32::from_le_bytes(data[i - 4..i].try_into().expect("4 bytes")) as usize;
                if n >= prefix.len() && i + n <= data.len() {
                    return Ok(Some(i - 4));
                }
            }
            from = i + 1;
        }
        Ok(None)
    }

    /// The bytes of the byte array whose count is at `at` in export `export` (see [`Package::find_byte_array`]).
    pub fn byte_array(&self, export: usize, at: usize) -> Result<&'a [u8]> {
        let data = self.export_data(export)?;
        let (start, n) = array_at(data, at)?;
        Ok(&data[start..start + n])
    }

    /// The package with the byte array at `at` in export `export` replaced by `bytes`, its count and the export's
    /// size updated.
    pub fn replace_byte_array(&self, export: usize, at: usize, bytes: &[u8]) -> Result<Vec<u8>> {
        let data = self.export_data(export)?;
        let (start, n) = array_at(data, at)?;
        let count = i32::try_from(bytes.len())
            .map_err(|_| Error::Format(format!("{} bytes do not fit a byte array", bytes.len())))?;
        let mut new = Vec::with_capacity(data.len() - n + bytes.len());
        new.extend_from_slice(&data[..at]);
        new.extend_from_slice(&count.to_le_bytes());
        new.extend_from_slice(bytes);
        new.extend_from_slice(&data[start + n..]);
        self.replace_export(export, &new)
    }
}

fn array_at(data: &[u8], at: usize) -> Result<(usize, usize)> {
    let n = Reader::new(data, at).u32()? as i32;
    let start = at + 4;
    if n < 0 || start + n as usize > data.len() {
        return Err(Error::Format(format!(
            "the byte array at {at:#x} claims {n} bytes, past the export's {} bytes",
            data.len()
        )));
    }
    Ok((start, n as usize))
}

fn find(hay: &[u8], needle: &[u8]) -> Option<usize> {
    if needle.is_empty() {
        return Some(0);
    }
    hay.windows(needle.len()).position(|w| w == needle)
}

#[cfg(test)]
pub(crate) mod tests {
    use super::*;
    use crate::unreal::archive::{put_u32, put_u64};
    use crate::unreal::cityhash::city_hash64;

    const SCRIPT_IMPORT: u64 = 0x4000_0000_0000_0001;
    const COOKED_HEADER_SIZE: u64 = 0x300;

    pub(crate) fn export_bytes(i: usize, size: usize) -> Vec<u8> {
        (0..size).map(|b| (b as u8).wrapping_mul(13) ^ i as u8).collect()
    }

    pub(crate) fn package_with(
        name: &str,
        exports: &[Vec<u8>],
        bundles: &[&[(u32, u32)]],
        imports: &[u64],
    ) -> Vec<u8> {
        let mut names: Vec<String> = (0..exports.len()).map(|i| format!("Export{i}")).collect();
        names.push(name.to_owned());
        let mut name_map = Vec::new();
        put_u32(&mut name_map, names.len() as u32);
        put_u32(&mut name_map, names.iter().map(String::len).sum::<usize>() as u32);
        put_u64(&mut name_map, 0xc164_0000);
        for n in &names {
            put_u64(&mut name_map, city_hash64(n.to_lowercase().as_bytes()));
        }
        for n in &names {
            name_map.extend_from_slice(&(n.len() as u16).to_be_bytes());
        }
        for n in &names {
            name_map.extend_from_slice(n.as_bytes());
        }

        let imports_at = SUMMARY_SIZE + name_map.len();
        let exports_at = imports_at + 8 * imports.len();
        let entries_at = exports_at + EXPORT_SIZE * exports.len();
        let commands: Vec<(u32, u32)> = bundles.iter().flat_map(|b| b.iter().copied()).collect();
        let graph_at = entries_at + 8 * commands.len();
        let header_size = graph_at + BUNDLE_SIZE * bundles.len() + 4;

        let mut out = Vec::new();
        for v in [
            0,
            header_size as u32,
            names.len() as u32 - 1,
            0,
            0x8000_2200,
            COOKED_HEADER_SIZE as u32,
        ] {
            put_u32(&mut out, v);
        }
        for v in [imports_at, imports_at, exports_at, entries_at, graph_at] {
            put_u32(&mut out, v as u32);
        }
        out.extend_from_slice(&name_map);
        for &i in imports {
            put_u64(&mut out, i);
        }
        let mut at = COOKED_HEADER_SIZE;
        for (i, e) in exports.iter().enumerate() {
            put_u64(&mut out, at);
            put_u64(&mut out, e.len() as u64);
            put_u32(&mut out, i as u32);
            put_u32(&mut out, 0);
            put_u64(&mut out, u64::MAX);
            put_u64(&mut out, SCRIPT_IMPORT);
            put_u64(&mut out, u64::MAX);
            put_u64(&mut out, SCRIPT_IMPORT + 1);
            put_u64(&mut out, 0x1000 + i as u64);
            put_u32(&mut out, 0xb);
            put_u32(&mut out, 0);
            at += e.len() as u64;
        }
        for &(e, c) in &commands {
            put_u32(&mut out, e);
            put_u32(&mut out, c);
        }
        let mut first = 0;
        let mut serial = 0u64;
        for b in bundles {
            put_u64(&mut out, serial);
            put_u32(&mut out, first);
            put_u32(&mut out, b.len() as u32);
            first += b.len() as u32;
            for &(e, c) in b.iter() {
                if c == COMMAND_SERIALIZE {
                    serial += exports[e as usize].len() as u64;
                }
            }
        }
        put_u32(&mut out, 0);
        assert_eq!(out.len(), header_size);
        for e in exports {
            out.extend_from_slice(e);
        }
        out
    }

    /// A package with exports of the given sizes: one bundle creates them all, a second serializes them in `order`.
    pub(crate) fn sample_package(name: &str, sizes: &[usize], order: &[u32]) -> Vec<u8> {
        let exports: Vec<Vec<u8>> = sizes
            .iter()
            .enumerate()
            .map(|(i, &n)| export_bytes(i, n))
            .collect();
        let creates: Vec<(u32, u32)> = (0..sizes.len() as u32).map(|e| (e, 0)).collect();
        let serializes: Vec<(u32, u32)> = order.iter().map(|&e| (e, COMMAND_SERIALIZE)).collect();
        package_with(name, &exports, &[&creates, &serializes], &[SCRIPT_IMPORT])
    }

    fn volta(db: &[u8]) -> Vec<u8> {
        let mut e = vec![0x00, 0x05];
        e.extend_from_slice(&0x150u32.to_le_bytes());
        e.extend_from_slice(&(db.len() as u32).to_le_bytes());
        e.extend_from_slice(db);
        e.extend_from_slice(&[0; 4]);
        package_with(
            "/Game/Database/Volta",
            &[e],
            &[&[(0, 0)], &[(0, 1)]],
            &[SCRIPT_IMPORT],
        )
    }

    fn db(n: usize, salt: u8) -> Vec<u8> {
        let mut d = b"SQLite format 3\0".to_vec();
        d.extend((0..n).map(|i| (i as u8) ^ salt));
        d
    }

    #[test]
    fn reads_the_summary_names_and_exports() {
        let data = sample_package("/Game/Things/Thing", &[5, 0, 300], &[2, 0, 1]);
        let p = Package::parse(&data).unwrap();
        assert_eq!(p.name, "/Game/Things/Thing");
        assert_eq!(p.names.len(), 4);
        assert_eq!(p.imports, [SCRIPT_IMPORT]);
        assert_eq!(p.exports().len(), 3);
        assert_eq!(p.exports()[2].name, "Export2");
        assert_eq!(p.exports()[2].serial_offset, COOKED_HEADER_SIZE + 5);
        assert_eq!(p.export_bundle_count(), 2);
        assert_eq!(p.export_data(2).unwrap(), export_bytes(2, 300));
        assert_eq!(p.export_data(1).unwrap(), b"");
        assert!(p.export_data(3).is_err());
    }

    #[test]
    fn resizes_an_export_and_moves_the_rest() {
        let exports: Vec<Vec<u8>> = [40, 7, 0, 90, 12]
            .iter()
            .enumerate()
            .map(|(i, &n)| export_bytes(i, n))
            .collect();
        let bundles: &[&[(u32, u32)]] = &[
            &[(3, 0), (4, 0)],
            &[(3, 1)],
            &[(0, 0), (1, 0), (2, 0)],
            &[(4, 1), (1, 1)],
            &[(0, 1), (2, 1)],
        ];
        let data = package_with("/Game/P", &exports, bundles, &[]);
        let p = Package::parse(&data).unwrap();
        for (target, size) in [(1, 1000), (1, 0), (3, 3), (0, 41), (2, 5), (4, 0)] {
            let new = vec![0xa5; size];
            let out = p.replace_export(target, &new).unwrap();
            let q = Package::parse(&out).unwrap();
            assert_eq!(out.len(), data.len() - exports[target].len() + size);
            for (i, export) in exports.iter().enumerate() {
                let want = if i == target { &new } else { export };
                assert_eq!(
                    q.export_data(i).unwrap(),
                    &want[..],
                    "export {i} after resizing {target}"
                );
            }
            let mut rebuilt = exports.clone();
            rebuilt[target] = new.clone();
            assert_eq!(
                out,
                package_with("/Game/P", &rebuilt, bundles, &[]),
                "resizing {target}"
            );
        }
        assert!(p.replace_export(9, b"").is_err());
    }

    #[test]
    fn reads_offsets_counted_from_the_header_end_like_mod_tools_write() {
        let sizes = [30, 0, 70];
        let data = sample_package("/Game/Mod", &sizes, &[0, 1, 2]);
        let p = Package::parse(&data).unwrap();
        let mut modded = data.clone();
        for i in 0..sizes.len() {
            let at = p.export_map + i * EXPORT_SIZE;
            let offset = p.exports()[i].serial_offset - COOKED_HEADER_SIZE;
            modded[at..at + 8].copy_from_slice(&offset.to_le_bytes());
        }
        let q = Package::parse(&modded).unwrap();
        assert_eq!(q.exports()[2].serial_offset, 30);
        for (i, &n) in sizes.iter().enumerate() {
            assert_eq!(q.export_data(i).unwrap(), export_bytes(i, n));
        }
        let out = q.replace_export(0, &[7; 3]).unwrap();
        let r = Package::parse(&out).unwrap();
        assert_eq!(r.exports()[2].serial_offset, 3);
        assert_eq!(r.export_data(0).unwrap(), [7; 3]);
        assert_eq!(r.export_data(2).unwrap(), export_bytes(2, 70));
    }

    #[test]
    fn swaps_the_database_in_a_volta_like_package() {
        let old = db(5000, 1);
        let data = volta(&old);
        let p = Package::parse(&data).unwrap();
        let at = p.find_byte_array(0, b"SQLite format 3\0").unwrap().unwrap();
        assert_eq!(at, 6);
        assert_eq!(p.byte_array(0, at).unwrap(), old);
        for n in [10, 5000, 123_456] {
            let new = db(n, 2);
            let out = p.replace_byte_array(0, at, &new).unwrap();
            assert_eq!(out, volta(&new));
            let q = Package::parse(&out).unwrap();
            assert_eq!(q.byte_array(0, at).unwrap(), new);
        }
        assert!(p.find_byte_array(0, b"nothing like it").unwrap().is_none());
        assert!(p.byte_array(0, 0).is_err());
    }

    #[test]
    fn refuses_packages_that_do_not_add_up() {
        let data = sample_package("/Game/A", &[10, 10], &[0, 1]);
        assert!(Package::parse(&data[..data.len() - 1]).is_err());
        let mut bad = data.clone();
        bad[4..8].copy_from_slice(&(data.len() as u32 + 1).to_le_bytes());
        assert!(Package::parse(&bad).is_err());
        assert!(Package::parse(&[0; 20]).is_err());

        let p = Package::parse(&data).unwrap();
        let mut overlapping = data.clone();
        let at = p.export_map + EXPORT_SIZE;
        overlapping[at..at + 8].copy_from_slice(&(COOKED_HEADER_SIZE + 5).to_le_bytes());
        let q = Package::parse(&overlapping).unwrap();
        assert!(q.replace_export(0, b"x").is_err());

        let imports = package_with(
            "/Game/B",
            &[vec![1]],
            &[&[(0, 0), (0, 1)]],
            &[0x8000_0000_0000_0000],
        );
        assert!(
            Package::parse(&imports)
                .unwrap()
                .standalone_store_entry()
                .is_err()
        );
    }
}
