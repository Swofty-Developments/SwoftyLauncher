//! F1 25's HUD layout file, which the game keeps in the player's Documents folder, not in its own.

use std::path::{Path, PathBuf};

use crate::store::Store;

pub(super) const ENTRY: &str = "hud_customisation/hud_customisation.xml";
pub(super) const CAP: u64 = 1 << 20;
const IN_DOCUMENTS: &str = "My Games/F1 25/hud_customisation/hud_customisation.xml";
const DIAL_F1: (u32, &str) = (1952319071, "dial_f1");
const LINKED: [(u32, &str); 3] = [
    (1952319072, "dial_f2"),
    (383200926, "dial_f1_om_xm"),
    (2199815463, "dial_f2_26"),
];

pub(super) fn find(store: &Store, game: Option<&Path>) -> Option<PathBuf> {
    documents(store, game)
        .into_iter()
        .map(|d| d.join(IN_DOCUMENTS))
        .find(|p| p.is_file())
}

/// Windows' own Documents folder, which OneDrive may have moved.
#[cfg(windows)]
fn documents(_: &Store, _: Option<&Path>) -> Vec<PathBuf> {
    use crate::platform::registry;

    registry::read(
        r"HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Shell Folders",
        registry::Ask::default(),
    )
    .and_then(|k| k.text("Personal"))
    .map(PathBuf::from)
    .into_iter()
    .collect()
}

/// The Documents folders in the prefix the game runs in: Steam's for this copy, else the EA app's.
#[cfg(not(windows))]
fn documents(store: &Store, game: Option<&Path>) -> Vec<PathBuf> {
    use crate::platform::steam;

    let steam = game
        .and_then(|g| steam::copy_in(crate::STEAM_APP_ID, g, &steam::steam_roots()))
        .and_then(|i| i.prefix());
    let ea = store
        .config()
        .launch
        .ea_prefix
        .as_deref()
        .and_then(crate::platform::ea_app::prefix_user_reg)
        .and_then(|reg| reg.parent().map(Path::to_path_buf));
    steam
        .into_iter()
        .chain(ea)
        .flat_map(|pfx| {
            std::fs::read_dir(pfx.join("drive_c/users"))
                .into_iter()
                .flatten()
                .flatten()
                .map(|user| user.path().join("Documents"))
                .collect::<Vec<_>>()
        })
        .collect()
}

/// What to say when a speed dial the game links to `dial_f1` differs from it in visibility or opacity.
pub(super) fn split_dials(xml: &str) -> Option<String> {
    let doc = roxmltree::Document::parse(xml.trim_start_matches('\u{feff}')).ok()?;
    let mut split = Vec::new();
    for set in doc.descendants().filter(|n| n.has_tag_name("HudConfigSet")) {
        let state = |key: u32| {
            let e = set.descendants().find(|n| {
                n.has_tag_name("HudElement") && n.attribute("key").and_then(|k| k.parse().ok()) == Some(key)
            })?;
            let on = e.attribute("enabled")? == "true";
            let opacity: f32 = e.attribute("opacity")?.parse().ok()?;
            Some((on, opacity))
        };
        let Some(lead) = state(DIAL_F1.0) else {
            continue;
        };
        let text = |(on, opacity): (bool, f32)| format!("{} at {opacity:.2}", if on { "on" } else { "off" });
        let differ: Vec<String> = LINKED
            .iter()
            .filter_map(|&(key, name)| {
                let at = state(key)?;
                (at.0 != lead.0 || (at.1 - lead.1).abs() > 0.001).then(|| format!("{name} {}", text(at)))
            })
            .collect();
        if !differ.is_empty() {
            split.push(format!("{} {}, but {}", DIAL_F1.1, text(lead), differ.join(", ")));
        }
    }
    (!split.is_empty()).then(|| format!("linked speed dials differ: {}", split.join("; ")))
}

#[cfg(test)]
mod tests {
    use super::*;

    fn set(dials: &[(u32, bool, &str)]) -> String {
        let elements: String = dials
            .iter()
            .map(|(key, on, opacity)| {
                format!(r#"<HudElement key="{key}" enabled="{on}" opacity="{opacity}" scale="1.000000" />"#)
            })
            .collect();
        format!("<HudConfigSet><HudElements>{elements}</HudElements></HudConfigSet>")
    }

    fn file(sets: &[String]) -> String {
        format!(
            "<?xml version=\"1.0\" encoding=\"UTF-8\" ?>\n<HudConfigSets version=\"1\">{}</HudConfigSets>",
            sets.concat()
        )
    }

    #[test]
    fn dials_alike_say_nothing() {
        let alike = set(&[
            (1952319071, true, "1.000000"),
            (1952319072, true, "1.000000"),
            (383200926, true, "1.000000"),
        ]);
        assert_eq!(split_dials(&file(&[alike])), None);
        assert_eq!(
            split_dials(&file(&[set(&[(1952319072, false, "0.000000")])])),
            None
        );
        assert_eq!(split_dials("<HudConfigSets"), None);
    }

    #[test]
    fn a_dial_off_or_see_through_on_its_own_is_named() {
        let split = set(&[
            (1952319071, true, "1.000000"),
            (1952319072, false, "1.000000"),
            (383200926, true, "1.000000"),
            (2199815463, true, "0.000000"),
        ]);
        assert_eq!(
            split_dials(&file(&[split])).unwrap(),
            "linked speed dials differ: dial_f1 on at 1.00, but dial_f2 off at 1.00, dial_f2_26 on at 0.00"
        );
    }
}
