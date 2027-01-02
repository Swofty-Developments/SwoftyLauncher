//! What the community servers share for the items they list (levels, car designs): who uploaded one, and how an id
//! goes into a path.

use serde::{Deserialize, Serialize};

/// Who uploaded a listed item.
#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize)]
pub struct Uploader {
    #[serde(default)]
    pub id: String,
    #[serde(default)]
    pub name: String,
    #[serde(default)]
    pub avatar: Option<String>,
}

/// `text` with every byte outside the unreserved set of a URL percent-encoded.
pub fn percent(text: &str) -> String {
    text.bytes()
        .map(|b| match b {
            b'A'..=b'Z' | b'a'..=b'z' | b'0'..=b'9' | b'-' | b'_' | b'.' | b'~' => (b as char).to_string(),
            _ => format!("%{b:02X}"),
        })
        .collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn only_unreserved_bytes_stay_plain() {
        assert_eq!(percent("a b/ü"), "a%20b%2F%C3%BC");
        assert_eq!(percent("Abc-9_.~"), "Abc-9_.~");
    }
}
