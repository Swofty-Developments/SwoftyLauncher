//! The game's localisation expressions, the form every text of the career database takes: `[KEY]`, or
//! `[KEY:Param=Value:...]` where a value is another expression, `{number}`, `(number)` or `|literal text|`. The game
//! resolves them itself; the editor reads them as near-enough plain text and writes text as literals.

use super::names;

/// One parsed expression.
#[derive(Debug, Clone, PartialEq)]
pub enum Expr {
    Key(String, Vec<(String, Expr)>),
    Literal(String),
    Number(String),
    Text(String),
}

/// Parses `text` as an expression; text that isn't one comes back as [`Expr::Text`].
pub fn parse(text: &str) -> Expr {
    let chars: Vec<char> = text.chars().collect();
    let mut at = 0;
    match value(&chars, &mut at) {
        Some(e) if at == chars.len() => e,
        _ => Expr::Text(text.to_owned()),
    }
}

/// Whether `text` is a whole expression the game can resolve, such as `[TeamName_F1_McLaren]`.
pub fn is_expr(text: &str) -> bool {
    text.starts_with('[') && matches!(parse(text), Expr::Key(..))
}

fn value(chars: &[char], at: &mut usize) -> Option<Expr> {
    match chars.get(*at)? {
        '[' => key(chars, at),
        '|' => enclosed(chars, at, '|').map(Expr::Literal),
        '{' => enclosed(chars, at, '}').map(Expr::Number),
        '(' => enclosed(chars, at, ')').map(Expr::Number),
        _ => {
            let start = *at;
            while *at < chars.len() && !matches!(chars[*at], ':' | ']') {
                *at += 1;
            }
            Some(Expr::Text(chars[start..*at].iter().collect()))
        }
    }
}

fn enclosed(chars: &[char], at: &mut usize, close: char) -> Option<String> {
    let start = *at + 1;
    let end = start + chars.get(start..)?.iter().position(|c| *c == close)?;
    *at = end + 1;
    Some(chars[start..end].iter().collect())
}

fn key(chars: &[char], at: &mut usize) -> Option<Expr> {
    *at += 1;
    let start = *at;
    while *at < chars.len() && !matches!(chars[*at], ':' | ']' | '[' | '|') {
        *at += 1;
    }
    let name: String = chars[start..*at].iter().collect();
    if name.is_empty() {
        return None;
    }
    let mut params = Vec::new();
    loop {
        match chars.get(*at)? {
            ']' => {
                *at += 1;
                return Some(Expr::Key(name, params));
            }
            ':' => {
                *at += 1;
                let p = *at;
                while *at < chars.len() && chars[*at] != '=' && chars[*at] != ']' {
                    *at += 1;
                }
                if chars.get(*at) != Some(&'=') {
                    return None;
                }
                let param: String = chars[p..*at].iter().collect();
                *at += 1;
                params.push((param, value(chars, at)?));
            }
            _ => return None,
        }
    }
}

/// `text` as the game shows it, as near as the editor can without the game's string tables: literals as their
/// text, people's names as names, team names spaced, other keys as their words with their values.
pub fn plain(text: &str) -> String {
    render(&parse(text))
}

fn render(e: &Expr) -> String {
    match e {
        Expr::Literal(t) | Expr::Number(t) | Expr::Text(t) => t.clone(),
        Expr::Key(name, params) => {
            let param = |p: &str| params.iter().find(|(k, _)| k == p).map(|(_, v)| render(v));
            if name == "STRING_LITERAL" {
                return param("Value").unwrap_or_default();
            }
            if name.starts_with("StaffName_FullName") {
                let parts: Vec<String> = ["Forename", "Surname"].iter().filter_map(|p| param(p)).collect();
                return parts.join(" ");
            }
            if name.starts_with("StaffName_") || name.starts_with("DriverCode_") {
                return names::pretty(&format!("[{name}]"));
            }
            if let Some(team) = name
                .strip_prefix("TeamName_")
                .map(|t| t.split_once('_').map_or(t, |(_, rest)| rest))
            {
                return names::spaced(team);
            }
            let words = words(name);
            let values: Vec<String> = params
                .iter()
                .filter(|(k, _)| !k.ends_with("Gender"))
                .map(|(_, v)| render(v))
                .filter(|v| !v.trim().is_empty())
                .collect();
            match values.is_empty() {
                true => words,
                false => format!("{words}: {}", values.join(", ")),
            }
        }
    }
}

/// `MAIL_RACE_PREP_SUBJECT` as `Mail race prep subject`.
fn words(key: &str) -> String {
    let spaced = names::spaced(key).replace('_', " ");
    let lower = spaced.to_lowercase();
    let mut chars = lower.chars();
    match chars.next() {
        Some(c) => c.to_uppercase().chain(chars).collect(),
        None => String::new(),
    }
}

/// Text in a literal: `[STRING_LITERAL:Value=|text|]`, or None when the text has a `|`, `[` or `]`, which a literal
/// can't hold.
pub fn literal(text: &str) -> Option<String> {
    (!text.contains(['|', '[', ']'])).then(|| names::literal(text))
}

/// `text` safe inside the game's HTML: `&`, `<` and `>` as entities.
pub fn escape_html(text: &str) -> String {
    text.replace('&', "&amp;")
        .replace('<', "&lt;")
        .replace('>', "&gt;")
}

/// A body text as the game's mail HTML: paragraphs split on blank lines, line breaks inside them kept. One line comes
/// back as it is.
pub fn paragraphs(text: &str) -> String {
    let text = text.replace("\r\n", "\n");
    let paras: Vec<String> = text
        .split("\n\n")
        .map(str::trim)
        .filter(|p| !p.is_empty())
        .map(|p| {
            p.lines()
                .map(|l| escape_html(l.trim()))
                .collect::<Vec<_>>()
                .join("<br>")
        })
        .collect();
    match paras.as_slice() {
        [one] if !one.contains("<br>") => one.clone(),
        _ => paras.iter().map(|p| format!("<p>{p}</p>")).collect(),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn expressions_parse_with_nested_values() {
        let e = parse("[MAIL_RACE_PREP_SUBJECT:TrackName=[RACE_NAME_19]]");
        assert_eq!(
            e,
            Expr::Key(
                "MAIL_RACE_PREP_SUBJECT".into(),
                vec![("TrackName".into(), Expr::Key("RACE_NAME_19".into(), vec![]))]
            )
        );
        assert!(is_expr("[TeamName_F1_McLaren]"));
        assert!(is_expr("[PERCENTAGE:Value={75.0}]"));
        assert!(!is_expr("[unclosed"));
        assert!(!is_expr("plain text"));
        assert!(!is_expr("[a] and [b]"));
    }

    #[test]
    fn expressions_read_as_plain_text() {
        assert_eq!(plain("[STRING_LITERAL:Value=|Hello there|]"), "Hello there");
        assert_eq!(
            plain(
                "[StaffName_FullName:Forename=[StaffName_Forename_Male_Lando]:Surname=[StaffName_Surname_Norris]]"
            ),
            "Lando Norris"
        );
        assert_eq!(plain("[TeamName_F1_RedBullRacing]"), "Red Bull Racing");
        assert_eq!(
            plain("[MAIL_WELCOME_TO_SEASON:Year=|2024|]"),
            "Mail welcome to season: 2024"
        );
        assert_eq!(
            plain(
                "[MAIL_DRIVER_CONTRACT_RENEWAL:StaffName=[StaffName_FullName:Forename=[STRING_LITERAL:Value=|Swofty|]:Surname=[StaffName_Surname_Launcher]]:Gender={0}]"
            ),
            "Mail driver contract renewal: Swofty Launcher"
        );
        assert_eq!(plain("not a key"), "not a key");
    }

    #[test]
    fn text_goes_in_literals_and_html_paragraphs() {
        assert_eq!(
            literal("Big news").as_deref(),
            Some("[STRING_LITERAL:Value=|Big news|]")
        );
        assert_eq!(literal("a | b"), None);
        assert_eq!(literal("[x]"), None);
        assert_eq!(paragraphs("One line"), "One line");
        assert_eq!(
            paragraphs("First.\n\nSecond, & more."),
            "<p>First.</p><p>Second, &amp; more.</p>"
        );
        assert_eq!(paragraphs("a\nb"), "<p>a<br>b</p>");
        assert_eq!(paragraphs("x < y"), "x &lt; y");
    }
}
