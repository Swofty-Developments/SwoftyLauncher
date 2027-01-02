//! A design zip as the server takes and gives it: `design.json`, `thumbnail.png` and `images/<name>.png`, nothing else.

use std::io::{Cursor, Read, Write};

use serde_json::Value;

use super::{
    DESCRIPTION_MAX, DESIGN_FILE, DESIGN_LIMIT, IMAGES_DIR, MAX_ENTRIES, NAME_MAX, SCHEMA, THUMBNAIL_FILE,
    UNPACKED_LIMIT, ZIP_LIMIT, valid_id,
};
use crate::{Error, Result};

/// What a checked zip says about itself: the identity and text of its `design.json`.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Checked {
    pub id: String,
    pub version: u32,
    pub name: String,
    pub description: String,
    pub design: Value,
}

const PNG: &[u8] = b"\x89PNG\r\n\x1a\n";

/// The entry name `name` is, when the zip may hold it: `design.json`, `thumbnail.png` or one PNG in `images/`.
pub fn allowed(name: &str) -> bool {
    if name == DESIGN_FILE || name == THUMBNAIL_FILE {
        return true;
    }
    name.strip_prefix(IMAGES_DIR).is_some_and(|file| {
        file.len() > 4
            && file.ends_with(".png")
            && !file.contains('/')
            && !file.contains(['\\', ':', '\0'])
            && file != ".png"
            && !file.starts_with('.')
    })
}

/// Checks the design zip `bytes`, against `want` when the caller knows the id and version it must be.
pub fn check(bytes: &[u8], want: Option<(&str, u32)>) -> Result<Checked> {
    if bytes.len() as u64 > ZIP_LIMIT {
        return Err(Error::Other(format!(
            "the design is {} bytes, over the {ZIP_LIMIT}-byte limit",
            bytes.len()
        )));
    }
    let mut archive = zip::ZipArchive::new(Cursor::new(bytes))
        .map_err(|_| Error::Other("the design isn't a zip file".into()))?;
    if archive.len() > MAX_ENTRIES {
        return Err(Error::Other(format!(
            "the design holds more than {MAX_ENTRIES} files"
        )));
    }
    let mut seen: Vec<String> = Vec::new();
    let mut unpacked = 0u64;
    let mut design = None;
    let mut thumbnail = false;
    for i in 0..archive.len() {
        let mut entry = archive.by_index(i)?;
        let name = entry.name()?.into_owned();
        if entry.is_dir() {
            if name == IMAGES_DIR || name.is_empty() {
                continue;
            }
            return Err(Error::Other(format!(
                "the design has a folder {name} it may not hold"
            )));
        }
        if !allowed(&name) {
            return Err(Error::Other(format!(
                "the design holds {name}, which a design may not hold"
            )));
        }
        if seen.contains(&name) {
            return Err(Error::Other(format!("the design holds {name} twice")));
        }
        let limit = if name == DESIGN_FILE {
            DESIGN_LIMIT
        } else {
            UNPACKED_LIMIT
        };
        let mut data = Vec::new();
        (&mut entry)
            .take(limit + 1)
            .read_to_end(&mut data)
            .map_err(|e| Error::Other(format!("reading {name} from the design: {e}")))?;
        unpacked += data.len() as u64;
        if data.len() as u64 > limit || unpacked > UNPACKED_LIMIT {
            return Err(Error::Other(format!(
                "the design unpacks to more than the {UNPACKED_LIMIT}-byte limit"
            )));
        }
        if name != DESIGN_FILE && !data.starts_with(PNG) {
            return Err(Error::Other(format!("{name} in the design is not a PNG")));
        }
        if name == THUMBNAIL_FILE {
            thumbnail = true;
        }
        if name == DESIGN_FILE {
            design = Some(data);
        }
        seen.push(name);
    }
    let design = design.ok_or_else(|| Error::Other(format!("the design has no {DESIGN_FILE}")))?;
    if !thumbnail {
        return Err(Error::Other(format!("the design has no {THUMBNAIL_FILE}")));
    }
    let checked = read_design(&design)?;
    if let Some((id, version)) = want
        && (checked.id != id || checked.version != version)
    {
        return Err(Error::Other(format!(
            "the design says it is {} version {}, not {id} version {version}",
            checked.id, checked.version
        )));
    }
    Ok(checked)
}

fn read_design(bytes: &[u8]) -> Result<Checked> {
    let design: Value =
        serde_json::from_slice(bytes).map_err(|e| Error::Other(format!("{DESIGN_FILE} isn't JSON: {e}")))?;
    let text = |k: &str| {
        design
            .get(k)
            .and_then(Value::as_str)
            .unwrap_or_default()
            .trim()
            .to_owned()
    };
    let schema = design.get("schema").and_then(Value::as_u64).unwrap_or(0);
    if schema == 0 || schema > SCHEMA as u64 {
        return Err(Error::Other(format!(
            "the design's schema is {schema}; this launcher reads schema {SCHEMA}, so update the launcher"
        )));
    }
    let game = text("game");
    if game != swofty_addon::game::F1_25.id {
        return Err(Error::Other(format!("the design is for {game}, not F1 25")));
    }
    let id = text("id");
    if !valid_id(&id) {
        return Err(Error::Other(format!(
            "the design's id {id:?} isn't 12 hex digits"
        )));
    }
    let version = design.get("version").and_then(Value::as_u64).unwrap_or(0);
    if version == 0 {
        return Err(Error::Other("the design has no version".into()));
    }
    let name = text("name");
    if name.is_empty() {
        return Err(Error::Other("the design has no name".into()));
    }
    if name.chars().count() > NAME_MAX {
        return Err(Error::Other(format!(
            "the design's name is over {NAME_MAX} characters"
        )));
    }
    let description = text("description");
    if description.chars().count() > DESCRIPTION_MAX {
        return Err(Error::Other(format!(
            "the design's description is over {DESCRIPTION_MAX} characters"
        )));
    }
    Ok(Checked {
        id,
        version: version as u32,
        name,
        description,
        design,
    })
}

/// The thumbnail of the design zip `bytes`, when it has one.
pub fn thumbnail_of(bytes: &[u8]) -> Option<Vec<u8>> {
    let mut archive = zip::ZipArchive::new(Cursor::new(bytes)).ok()?;
    let mut entry = archive.by_name(THUMBNAIL_FILE).ok()?;
    let mut data = Vec::new();
    (&mut entry).take(UNPACKED_LIMIT).read_to_end(&mut data).ok()?;
    Some(data)
}

/// The design zip `bytes` again, with its name and description replaced and every other file copied as it is.
pub fn with_text(bytes: &[u8], name: &str, description: &str) -> Result<Vec<u8>> {
    let checked = check(bytes, None)?;
    let mut design = checked.design;
    let Some(object) = design.as_object_mut() else {
        return Err(Error::Other(format!("{DESIGN_FILE} isn't a JSON object")));
    };
    object.insert("name".into(), Value::String(name.trim().to_owned()));
    object.insert("description".into(), Value::String(description.trim().to_owned()));
    let design = serde_json::to_vec_pretty(&design).map_err(|e| Error::Other(e.to_string()))?;
    let mut archive = zip::ZipArchive::new(Cursor::new(bytes))?;
    let mut out = zip::ZipWriter::new(Cursor::new(Vec::new()));
    let options =
        zip::write::SimpleFileOptions::default().compression_method(zip::CompressionMethod::Deflated);
    out.start_file(DESIGN_FILE, options)?;
    out.write_all(&design).map_err(|e| Error::Other(e.to_string()))?;
    for i in 0..archive.len() {
        let mut entry = archive.by_index(i)?;
        let name = entry.name()?.into_owned();
        if entry.is_dir() || name == DESIGN_FILE {
            continue;
        }
        let mut data = Vec::new();
        entry
            .read_to_end(&mut data)
            .map_err(|e| Error::Other(e.to_string()))?;
        out.start_file(name, options)?;
        out.write_all(&data).map_err(|e| Error::Other(e.to_string()))?;
    }
    let bytes = out.finish()?.into_inner();
    if bytes.len() as u64 > ZIP_LIMIT {
        return Err(Error::Other(format!(
            "the design zips to {} bytes, over the {ZIP_LIMIT}-byte limit",
            bytes.len()
        )));
    }
    Ok(bytes)
}
