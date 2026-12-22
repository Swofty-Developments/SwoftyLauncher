//! What the game's own SQLite can read. F1 Manager 2024 has 3.40.1 built in and the launcher a newer one, so SQL
//! that runs here can leave a trigger, view, table or index the game can't parse. SQLite reads the whole schema
//! before its first query, so one such entry stops the game from opening the career at all.
//!
//! The rules are the differences between the grammar and the functions of 3.40.1 and of [`BUNDLED`]. When that
//! changes, compare the two again; the tests hold the rules against a real 3.40.1 in CI.

use std::collections::BTreeSet;

use rusqlite::Connection;

pub const GAME: &str = "3.40.1";
#[cfg(test)]
pub const BUNDLED: &str = "3.55.0";

const NEWER_FUNCTIONS: &[&str] = &[
    "concat",
    "concat_ws",
    "if",
    "json_array_insert",
    "json_error_position",
    "json_pretty",
    "median",
    "octet_length",
    "percentile",
    "percentile_cont",
    "percentile_disc",
    "string_agg",
    "timediff",
    "unhex",
    "unistr",
    "unistr_quote",
];

/// The tables, indexes, views and triggers of a database, each with its definition.
pub type Schema = BTreeSet<(String, String, String)>;

pub fn schema(conn: &Connection) -> rusqlite::Result<Schema> {
    conn.prepare("SELECT type, name, sql FROM main.sqlite_master WHERE sql IS NOT NULL")?
        .query_map([], |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?)))?
        .collect()
}

/// Why the game could not open a database with the entries `conn` has beyond `before`; none when it can.
pub fn unreadable(conn: &Connection, before: &Schema) -> rusqlite::Result<Option<String>> {
    Ok(schema(conn)?.difference(before).find_map(|(kind, name, sql)| {
        newer(sql).map(|what| {
            format!(
                "its {kind} {name} uses {what}, which the SQLite in F1 Manager 2024 ({GAME}) can't read, so the game \
                 could not open a career with it"
            )
        })
    }))
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum Kind {
    Word,
    Quoted,
    Number,
    Mark,
}

#[derive(Debug, Clone, Copy)]
struct Token<'a> {
    kind: Kind,
    text: &'a str,
}

impl Token<'_> {
    fn is(&self, word: &str) -> bool {
        self.kind != Kind::Quoted && self.text.eq_ignore_ascii_case(word)
    }

    fn any(&self, words: &[&str]) -> bool {
        words.iter().any(|w| self.is(w))
    }
}

fn tokens(sql: &str) -> Vec<Token<'_>> {
    let mut out = Vec::new();
    let mut rest = sql;
    while let Some(c) = rest.chars().next() {
        let word = |c: char| c.is_alphanumeric() || c == '_' || c == '$' || !c.is_ascii();
        let (kind, len) = match c {
            _ if c.is_whitespace() => (None, c.len_utf8()),
            '-' if rest.starts_with("--") => (None, rest.find('\n').unwrap_or(rest.len())),
            '/' if rest.starts_with("/*") => (None, rest[2..].find("*/").map_or(rest.len(), |n| n + 4)),
            '\'' | '"' | '`' | '[' => (Some(Kind::Quoted), quoted(rest, if c == '[' { ']' } else { c })),
            '0'..='9' => (
                Some(Kind::Number),
                rest.find(|c: char| !word(c) && c != '.').unwrap_or(rest.len()),
            ),
            _ if word(c) => (
                Some(Kind::Word),
                rest.find(|c: char| !word(c)).unwrap_or(rest.len()),
            ),
            _ => (Some(Kind::Mark), c.len_utf8()),
        };
        if let Some(kind) = kind {
            out.push(Token {
                kind,
                text: &rest[..len],
            });
        }
        rest = &rest[len..];
    }
    out
}

fn quoted(text: &str, end: char) -> usize {
    let mut at = 1;
    while let Some(n) = text[at..].find(end) {
        at += n + 1;
        if end == ']' || !text[at..].starts_with(end) {
            return at;
        }
        at += 1;
    }
    text.len()
}

struct Open {
    at: usize,
    name: String,
    commas: Vec<usize>,
}

/// What the definition `sql` uses that the game's SQLite doesn't have.
fn newer(sql: &str) -> Option<String> {
    let t = tokens(sql);
    if let Some(what) = aliased(&t) {
        return Some(what);
    }
    let mut open: Vec<Open> = Vec::new();
    for (i, token) in t.iter().enumerate() {
        if token.kind == Kind::Number && token.text.contains('_') {
            return Some(format!("the number {}", token.text));
        }
        if token.is("(") {
            let name = i
                .checked_sub(1)
                .filter(|&p| t[p].kind == Kind::Word)
                .map(|p| t[p].text.to_ascii_lowercase())
                .unwrap_or_default();
            open.push(Open {
                at: i,
                name,
                commas: Vec::new(),
            });
        } else if token.is(",")
            && let Some(o) = open.last_mut()
        {
            o.commas.push(i);
        } else if token.is("order")
            && let Some(o) = open.last()
            && !matches!(o.name.as_str(), "" | "over" | "as")
            && !t[o.at + 1].any(&["select", "with", "values"])
        {
            return Some(format!("ORDER BY inside {}()", o.name));
        } else if token.is(")")
            && let Some(o) = open.pop()
        {
            let given = o.commas.len() + 1;
            let new = NEWER_FUNCTIONS.contains(&o.name.as_str())
                || o.name.starts_with("jsonb")
                || (o.name == "iif" && given != 3)
                || (o.name == "json_valid" && given == 2);
            if new {
                return Some(format!("{}() with {given} argument(s)", o.name));
            }
            if o.name == "raise" && o.commas.first().is_some_and(|c| i - c != 2) {
                return Some("RAISE() with a message that is worked out".into());
            }
        }
    }
    None
}

/// A trigger's `DELETE FROM t AS x`, `UPDATE t AS x` or `INSERT INTO t AS x`: 3.40.1 knows no alias there.
fn aliased(t: &[Token<'_>]) -> Option<String> {
    if !t.iter().take(3).any(|t| t.is("trigger")) {
        return None;
    }
    let begin = t.iter().position(|t| t.is("begin"))?;
    t[begin + 1..].split(|t| t.is(";")).find_map(|s| {
        let verb = s
            .first()
            .filter(|v| v.any(&["delete", "update", "insert", "replace"]))?;
        let mut at = 1;
        if s.get(at)?.is("or") {
            at += 2;
        }
        if s.get(at)?.any(&["from", "into"]) {
            at += 1;
        }
        let table = s.get(at)?;
        s.get(at + 1)?
            .is("as")
            .then(|| format!("\"{} {} AS\"", verb.text.to_ascii_uppercase(), table.text))
    })
}

#[cfg(test)]
pub(crate) mod tests {
    use std::path::{Path, PathBuf};
    use std::process::Command;

    use super::*;

    /// The `sqlite3` program of [`GAME`] that CI builds; the tests that ask it are only skipped outside CI's Linux job.
    fn real() -> Option<PathBuf> {
        let at = std::env::var_os("SWOFTY_SQLITE_3401").map(PathBuf::from);
        assert!(
            at.is_some() || !cfg!(target_os = "linux") || std::env::var_os("GITHUB_ACTIONS").is_none(),
            "SWOFTY_SQLITE_3401 is not set"
        );
        at
    }

    /// What the game's SQLite says to `sql` on the database at `path`.
    pub(crate) fn asked(path: &Path, sql: &str) -> Option<Result<String, String>> {
        let out = Command::new(real()?)
            .arg("-bail")
            .arg(path)
            .arg(sql)
            .output()
            .unwrap();
        let text = |b: &[u8]| String::from_utf8_lossy(b).trim().to_owned();
        Some(match out.status.success() {
            true => Ok(text(&out.stdout)),
            false => Err(text(&out.stderr)),
        })
    }

    #[test]
    fn the_rules_are_for_the_sqlite_the_launcher_has() {
        assert_eq!(
            rusqlite::version(),
            BUNDLED,
            "compare the grammar and functions with {GAME} again"
        );
    }

    #[test]
    fn the_real_one_is_the_games_version() {
        if let Some(said) = asked(Path::new(":memory:"), "SELECT sqlite_version()") {
            assert_eq!(said.unwrap(), GAME);
        }
    }

    #[test]
    fn what_the_game_cannot_read_is_told_from_what_it_can() {
        let on_day = |body: &str| format!("CREATE TRIGGER z AFTER UPDATE OF d ON p BEGIN {body}; END");
        let refused = [
            on_day("DELETE FROM a AS q WHERE q.x = 1"),
            on_day("SELECT 1; delete from \"a\" as q"),
            on_day("UPDATE a AS q SET x = 1"),
            on_day("UPDATE OR IGNORE a AS q SET x = 1"),
            on_day("INSERT INTO a AS q VALUES (1, 2)"),
            on_day("INSERT OR IGNORE INTO a AS q VALUES (1, 2)"),
            on_day("REPLACE INTO a AS q VALUES (1, 2)"),
            on_day("UPDATE a SET y = (SELECT group_concat(x ORDER BY y) FROM a)"),
            on_day("UPDATE a SET y = concat(x, 1)"),
            on_day("UPDATE a SET y = if(x, 1, 2)"),
            on_day("UPDATE a SET y = iif(x, 1)"),
            on_day("UPDATE a SET y = octet_length(x)"),
            on_day("UPDATE a SET y = jsonb('{}')"),
            on_day("UPDATE a SET y = 1_000"),
            on_day("SELECT RAISE(ABORT, 'a' || 'b')"),
            "CREATE VIEW z AS SELECT string_agg(x, ',') FROM a".to_owned(),
        ];
        let read = [
            on_day("DELETE FROM a WHERE x = 1"),
            on_day("DELETE FROM a WHERE x IN (SELECT q.x FROM a AS q ORDER BY q.y)"),
            on_day("UPDATE a SET y = q.y FROM a AS q WHERE q.x = a.x"),
            on_day("INSERT OR IGNORE INTO a SELECT q.x, q.y FROM a AS q"),
            on_day("INSERT INTO a SELECT x, sum(y) OVER (PARTITION BY x ORDER BY y) FROM a"),
            on_day("INSERT INTO a SELECT x, sum(y) OVER w FROM a WINDOW w AS (ORDER BY y)"),
            on_day("UPDATE a SET y = iif(x, 1, 2), x = 1.5e3 -- concat(x)\n"),
            on_day("UPDATE a SET y = 'DELETE FROM a AS q; concat(1)' /* 1_000 */"),
            on_day("SELECT RAISE(IGNORE)"),
            on_day("SELECT RAISE(ABORT, 'it''s off') WHERE 0"),
            "CREATE VIEW z AS SELECT q.x FROM a AS q ORDER BY q.y".to_owned(),
            "CREATE TABLE z (n INTEGER PRIMARY KEY, \"order\" TEXT DEFAULT (upper('a')))".to_owned(),
        ];
        let dir = std::env::temp_dir().join(format!("swofty-game-sqlite-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let path = dir.join("t.db");
        for (sql, bad) in refused
            .iter()
            .map(|s| (s, true))
            .chain(read.iter().map(|s| (s, false)))
        {
            std::fs::remove_file(&path).ok();
            let c = Connection::open(&path).unwrap();
            c.execute_batch("CREATE TABLE a (x, y); CREATE TABLE p (d); INSERT INTO p VALUES (1)")
                .unwrap();
            let before = schema(&c).unwrap();
            c.execute_batch(sql).unwrap_or_else(|e| panic!("{sql}: {e}"));
            assert_eq!(unreadable(&c, &before).unwrap().is_some(), bad, "{sql}");
            drop(c);
            let view = if sql.starts_with("CREATE VIEW") {
                "SELECT * FROM z"
            } else {
                "SELECT 1"
            };
            if let Some(said) = asked(&path, &format!("UPDATE p SET d = 2; {view}")) {
                assert_eq!(said.is_err(), bad, "{sql}: {said:?}");
            }
        }
        std::fs::remove_dir_all(&dir).ok();
    }
}
