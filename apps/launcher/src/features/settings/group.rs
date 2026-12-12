//! A settings section before it is drawn, and the search that picks rows out of it.

use gpui_kit::*;

use crate::ui::form::{SettingRow, SettingsSection};

/// A titled section of rows, each with the text the Settings search matches against.
pub(super) struct Group {
    title: SharedString,
    action: Option<AnyElement>,
    entries: Vec<Entry>,
}

struct Entry {
    text: String,
    row: AnyElement,
}

impl Group {
    pub(super) fn new(title: impl Into<SharedString>) -> Self {
        Self {
            title: title.into(),
            action: None,
            entries: Vec::new(),
        }
    }

    pub(super) fn action(mut self, action: impl IntoElement) -> Self {
        self.action = Some(action.into_any_element());
        self
    }

    pub(super) fn row(mut self, row: SettingRow) -> Self {
        self.entries.push(Entry {
            text: row.search_text(),
            row: row.into_any_element(),
        });
        self
    }

    pub(super) fn maybe(self, row: Option<SettingRow>) -> Self {
        match row {
            Some(row) => self.row(row),
            None => self,
        }
    }

    /// A row that isn't a `SettingRow`, found by `text`.
    pub(super) fn item(mut self, text: impl Into<String>, row: impl IntoElement) -> Self {
        self.entries.push(Entry {
            text: text.into(),
            row: row.into_any_element(),
        });
        self
    }

    pub(super) fn section(self) -> SettingsSection {
        let section = SettingsSection::new(self.title);
        let section = match self.action {
            Some(action) => section.action(action),
            None => section,
        };
        self.entries
            .into_iter()
            .fold(section, |section, entry| section.row(entry.row))
    }

    /// The rows that match `query`, where `context` (the category's name) counts as part of every row.
    pub(super) fn matching(self, query: &Query, context: &str) -> Vec<AnyElement> {
        let title = self.title;
        self.entries
            .into_iter()
            .filter(|e| query.matches(&format!("{context} {title} {}", e.text)))
            .map(|e| e.row)
            .collect()
    }
}

/// What the player typed in the Settings search: lower-case words that must all appear.
#[derive(Debug, Clone, PartialEq, Eq)]
pub(super) struct Query {
    words: Vec<String>,
}

impl Query {
    /// `None` for a blank search, which shows the chosen category.
    pub(super) fn parse(text: &str) -> Option<Self> {
        let words: Vec<String> = text.split_whitespace().map(str::to_lowercase).collect();
        (!words.is_empty()).then_some(Self { words })
    }

    pub(super) fn matches(&self, text: &str) -> bool {
        let text = text.to_lowercase();
        self.words.iter().all(|w| text.contains(w.as_str()))
    }
}

#[cfg(test)]
mod tests {
    use super::Query;

    #[test]
    fn a_blank_search_is_no_search() {
        assert_eq!(Query::parse(""), None);
        assert_eq!(Query::parse("   \t "), None);
        assert!(Query::parse(" Steam ").is_some());
    }

    #[test]
    fn every_word_must_appear_in_any_case_and_order() {
        let q = Query::parse("STEAM start").unwrap();
        assert!(q.matches("Game Start Steam automatically When you press Play"));
        assert!(!q.matches("Start the EA app automatically"));
        let q = Query::parse("log").unwrap();
        assert!(q.matches("Storage Logs Clear old logs automatically"));
        assert!(q.matches("Account Log out"));
        assert!(!q.matches("Appearance Language"));
    }
}
