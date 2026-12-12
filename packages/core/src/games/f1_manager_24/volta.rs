//! The game database: `Content/Database/Volta.uasset` holds the whole of it as an SQLite file, which new careers
//! copy. A build reads the player's own copy, runs every addon's operations on it in load order and packages the
//! result as a new Volta.uasset for the generated container.

use std::collections::BTreeMap;
use std::ops::Range;
use std::path::Path;

use rusqlite::fallible_iterator::FallibleIterator as _;
use rusqlite::{Connection, types::Value as Sql};
use serde::Deserialize;
use serde_json::Value;

use super::build::stock::{Paks, Stock};
use crate::{Error, Result, io_err};

/// The package below the mount root.
pub const PACKAGE: &str = "F1Manager24/Content/Database/Volta.uasset";
const SQLITE_MAGIC: &[u8; 16] = b"SQLite format 3\0";

/// Where the SQLite file sits in a Volta package: from its magic, as long as its header says.
pub fn sqlite_range(package: &[u8]) -> Result<Range<usize>> {
    let start = memchr::memmem::find(package, SQLITE_MAGIC)
        .ok_or_else(|| Error::Other(format!("{PACKAGE} holds no SQLite database")))?;
    let header = package
        .get(start..start + 100)
        .ok_or_else(|| Error::Other(format!("{PACKAGE}: the database header is cut short")))?;
    let page = match u16::from_be_bytes([header[16], header[17]]) {
        1 => 65536,
        n => usize::from(n),
    };
    let pages = u32::from_be_bytes(header[28..32].try_into().expect("4 bytes")) as usize;
    let end = start + page * pages;
    if page < 512 || pages == 0 || end > package.len() {
        return Err(Error::Other(format!(
            "{PACKAGE}: the database header gives {pages} pages of {page} bytes, more than the package holds"
        )));
    }
    Ok(start..end)
}

/// The player's own Volta package.
pub fn stock_package(game_dir: &Path) -> Result<Vec<u8>> {
    Paks::new(game_dir).package(PACKAGE)
}

/// The SQLite bytes of the player's own game database.
pub fn stock_db(game_dir: &Path) -> Result<Vec<u8>> {
    let package = stock_package(game_dir)?;
    let range = sqlite_range(&package)?;
    Ok(package[range].to_vec())
}

/// A Volta package like `stock` with the database `db` in place of its own. A database no larger than the stock
/// one goes in its place with the rest zeroed, which SQLite ignores past the page count in its header.
pub fn package(stock: &[u8], db: &[u8]) -> Result<Vec<u8>> {
    let range = sqlite_range(stock)?;
    if db.len() > range.len() {
        return Err(Error::Other(format!(
            "the changed database is {} bytes, more than the {} the game's own holds; a larger one needs swofty_formats::unreal::zen",
            db.len(),
            range.len()
        )));
    }
    let mut out = stock.to_vec();
    out[range.start..range.start + db.len()].copy_from_slice(db);
    out[range.start + db.len()..range.end].fill(0);
    Ok(out)
}

/// One `db.set`: the field (or fields) to give a value, in the rows of `table` whose columns hold `where`'s values.
#[derive(Debug, Clone, PartialEq, Deserialize)]
pub struct Set {
    pub table: String,
    #[serde(rename = "where")]
    pub matching: BTreeMap<String, Value>,
    #[serde(default)]
    pub field: Option<String>,
    #[serde(default)]
    pub value: Option<Value>,
    #[serde(default)]
    pub values: BTreeMap<String, Value>,
}

/// One JSON operation of a `database/*.json` file.
#[derive(Debug, Clone, PartialEq, Deserialize)]
#[serde(tag = "op")]
pub enum Op {
    #[serde(rename = "db.set")]
    Set(Set),
}

/// One step of an addon's database changes, named for its error.
#[derive(Debug, Clone, PartialEq)]
pub enum Step {
    /// The statements of one SQL file.
    Sql { file: String, text: String },
    /// One JSON operation, the `n`th of its file from 1.
    Op { file: String, n: usize, op: Op },
}

/// One addon's database changes, in order.
#[derive(Debug, Clone, PartialEq)]
pub struct Ops {
    pub addon: String,
    pub steps: Vec<Step>,
}

/// An addon whose changes were left out, and why.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Failed {
    pub addon: String,
    pub error: String,
}

#[derive(Debug, Clone, PartialEq)]
pub struct Applied {
    pub db: Vec<u8>,
    /// The addons that changed the database.
    pub applied: Vec<String>,
    pub failed: Vec<Failed>,
}

/// The `database/` files of an addon in `dir`: `*.sql` and `*.json`, in name order.
pub fn read_ops(addon: &str, dir: &Path) -> Result<Ops> {
    let mut files: Vec<_> = std::fs::read_dir(dir)
        .map_err(io_err(dir))?
        .flatten()
        .map(|e| e.path())
        .filter(|p| p.is_file())
        .collect();
    files.sort();
    let mut steps = Vec::new();
    for path in files {
        let name = path
            .file_name()
            .unwrap_or_default()
            .to_string_lossy()
            .into_owned();
        let file = format!("database/{name}");
        match path
            .extension()
            .and_then(|e| e.to_str())
            .map(str::to_ascii_lowercase)
            .as_deref()
        {
            Some("sql") => {
                let text = std::fs::read_to_string(&path).map_err(io_err(&path))?;
                steps.push(Step::Sql { file, text });
            }
            Some("json") => {
                let ops: OpFile = crate::read_json(&path)?;
                steps.extend(ops.ops().into_iter().enumerate().map(|(i, op)| Step::Op {
                    file: file.clone(),
                    n: i + 1,
                    op,
                }));
            }
            _ => {}
        }
    }
    Ok(Ops {
        addon: addon.to_owned(),
        steps,
    })
}

#[derive(Debug, Clone, Deserialize)]
#[serde(untagged)]
enum OpFile {
    List(Vec<Op>),
    Object { ops: Vec<Op> },
}

impl OpFile {
    fn ops(self) -> Vec<Op> {
        match self {
            Self::List(ops) | Self::Object { ops } => ops,
        }
    }
}

/// Runs each addon's changes on `db` in order, each in a savepoint of its own, so an addon whose change fails is left
/// out whole and the rest still apply. `work` is a folder for the database file while it changes.
pub fn apply(db: &[u8], ops: &[Ops], work: &Path) -> Result<Applied> {
    std::fs::create_dir_all(work).map_err(io_err(work))?;
    let path = work.join("volta.db");
    for leftover in [path.clone(), path.with_extension("db-journal")] {
        if leftover.exists() {
            std::fs::remove_file(&leftover).map_err(io_err(&leftover))?;
        }
    }
    std::fs::write(&path, db).map_err(io_err(&path))?;
    let mut applied = Vec::new();
    let mut failed = Vec::new();
    {
        let mut conn = Connection::open(&path).map_err(sql_err(&path))?;
        for addon in ops.iter().filter(|o| !o.steps.is_empty()) {
            let sp = conn.savepoint().map_err(sql_err(&path))?;
            match addon.steps.iter().try_for_each(|s| run_step(&sp, s)) {
                Ok(()) => {
                    sp.commit().map_err(sql_err(&path))?;
                    applied.push(addon.addon.clone());
                }
                Err(error) => {
                    drop(sp);
                    failed.push(Failed {
                        addon: addon.addon.clone(),
                        error,
                    });
                }
            }
        }
        if !applied.is_empty() {
            conn.execute_batch("VACUUM").map_err(sql_err(&path))?;
        }
        conn.close().map_err(|(_, e)| sql_err(&path)(e))?;
    }
    let db = std::fs::read(&path).map_err(io_err(&path))?;
    std::fs::remove_file(&path).map_err(io_err(&path))?;
    Ok(Applied { db, applied, failed })
}

fn sql_err(path: &Path) -> impl FnOnce(rusqlite::Error) -> Error + '_ {
    move |e| Error::Other(format!("{}: {e}", path.display()))
}

fn run_step(conn: &Connection, step: &Step) -> std::result::Result<(), String> {
    match step {
        Step::Sql { file, text } => run_sql(conn, text).map_err(|e| format!("{file}: {e}")),
        Step::Op { file, n, op } => run_op(conn, op).map_err(|e| format!("{file}: operation {n}: {e}")),
    }
}

/// Every statement of `text` in turn, stepped to its end; an error names the statement.
fn run_sql(conn: &Connection, text: &str) -> std::result::Result<(), String> {
    let mut batch = rusqlite::Batch::new(conn, text);
    let mut n = 0;
    loop {
        n += 1;
        let mut stmt = match batch.next() {
            Ok(Some(s)) => s,
            Ok(None) => return Ok(()),
            Err(e) => return Err(format!("statement {n}: {e}")),
        };
        let mut rows = stmt.raw_query();
        loop {
            match rows.next() {
                Ok(Some(_)) => {}
                Ok(None) => break,
                Err(e) => {
                    drop(rows);
                    let shown = stmt.expanded_sql().unwrap_or_default();
                    return Err(format!("statement {n} ({}): {e}", shown.trim()));
                }
            }
        }
    }
}

fn quote(name: &str) -> String {
    format!("\"{}\"", name.replace('"', "\"\""))
}

fn sql_value(v: &Value) -> std::result::Result<Sql, String> {
    Ok(match v {
        Value::Null => Sql::Null,
        Value::Bool(b) => Sql::Integer(i64::from(*b)),
        Value::Number(n) => match n.as_i64() {
            Some(i) => Sql::Integer(i),
            None => Sql::Real(n.as_f64().unwrap_or_default()),
        },
        Value::String(s) => Sql::Text(s.clone()),
        other => return Err(format!("{other} is not a value a column holds")),
    })
}

fn run_op(conn: &Connection, op: &Op) -> std::result::Result<(), String> {
    let Op::Set(set) = op;
    let mut values: Vec<(&String, &Value)> = set.values.iter().collect();
    match (&set.field, &set.value) {
        (Some(f), Some(v)) => values.push((f, v)),
        (Some(f), None) => return Err(format!("db.set of {f} has no value")),
        (None, Some(_)) => return Err("db.set has a value but no field".into()),
        (None, None) => {}
    }
    if values.is_empty() {
        return Err("db.set sets no field".into());
    }
    if set.matching.is_empty() {
        return Err(format!("db.set on {} has no where to pick its rows", set.table));
    }
    let assign: Vec<String> = values.iter().map(|(f, _)| format!("{} = ?", quote(f))).collect();
    let pick: Vec<String> = set.matching.keys().map(|k| format!("{} = ?", quote(k))).collect();
    let sql = format!(
        "UPDATE {} SET {} WHERE {}",
        quote(&set.table),
        assign.join(", "),
        pick.join(" AND ")
    );
    let params = values
        .iter()
        .map(|(_, v)| sql_value(v))
        .chain(set.matching.values().map(sql_value))
        .collect::<std::result::Result<Vec<_>, _>>()?;
    let changed = conn
        .execute(&sql, rusqlite::params_from_iter(params))
        .map_err(|e| format!("{sql}: {e}"))?;
    if changed == 0 {
        return Err(format!(
            "db.set on {} matches no row where {}",
            set.table,
            serde_json::to_string(&set.matching).unwrap_or_default()
        ));
    }
    Ok(())
}
