//! Route the native pause-list entry to the opted-in addon settings pages.
use swofty_formats::pkg::Pkg;

use super::{SESSION_MENU, home::event_mut};
use crate::Result;
use crate::ui::node::*;

pub const PAUSE_UI: &str = "eaid://ui_package/screens/pause.ui";
const ROW: &str = "swofty_session_settings";
const TEMPLATE: &str = "swofty_pause_options_button";
const SELECT: &str = "swofty_addon_select";
const FOCUS: &str = "swofty_addon_focus";

// The native list builder appends a view-model row. Its label uses the stock pause
// button template with only the label's localisation flag changed.
pub fn pause_templates(data: &[u8]) -> Result<Vec<u8>> {
    let mut pkg = Pkg::parse(data)?;
    let templates = pkg.root.o_mut()?.at_mut("Templates")?.a_mut()?;
    let mut button = templates
        .iter()
        .find(|t| t.is_node() && t.name() == "pause_options_button")
        .ok_or_else(|| err("pause has no options button template"))?
        .clone();
    rename_refs(&mut button, "pause_options_button", TEMPLATE);
    rename(&mut button, TEMPLATE)?;
    literal_label(button.child_mut("label")?, "Addon Settings")?;
    fix_ids(&mut button, None);
    templates.push(button);
    Ok(pkg.to_bytes()?)
}

pub fn pause_menu(data: &[u8]) -> Result<Vec<u8>> {
    edit(data, |p| {
        let screen = first_screen(p)?;
        if screen.name() != "pause" {
            return Err(err("the pause screen file does not hold pause"));
        }
        let content = screen.child_mut("content")?;
        let stock = content.child_mut("options_spawner")?;
        *event_mut(stock, "select_pressed")? =
            vec![sig(&format!("pause.content.{SELECT}"), "query", "select_pressed")];
        let focus = format!("pause.content.{FOCUS}");
        stock.slot_mut(EVENTS)?.push(event(
            "child_focus_changed",
            vec![sig(&focus, "query", "child_focus_changed")],
        ));
        event_mut(stock, "spawned")?.push(sig(&focus, "query", "spawned"));
        let stock_select = sig_with(
            "pause.content",
            "raise_command",
            "no",
            &[(
                "command",
                Attr::Map(vec![("name".into(), "select_pressed".into())]),
            )],
        );
        let props = || {
            vec![
                ("value", prop(s(ROW), None)),
                ("dbEntry", prop(s("selected_option.context_path"), None)),
            ]
        };
        let mut select = node(
            SELECT,
            "SVCD",
            props(),
            vec![
                event(
                    "yes",
                    vec![
                        sig("pause.audio_theme_trigger", "confirm", "yes"),
                        sig_with("pause.Action", "route", "yes", &[("key", SESSION_MENU.into())]),
                    ],
                ),
                event("no", vec![stock_select]),
            ],
            &[],
            &[],
        );
        let mut focus = node(
            FOCUS,
            "SVCD",
            props(),
            vec![
                event("yes", vec![sig("pause.current_description", "hide", "yes")]),
                event(
                    "no",
                    vec![sig("pause.current_description_text_valid", "query", "no")],
                ),
            ],
            &[],
            &[],
        );
        fix_ids(&mut select, Some("pause.content"));
        fix_ids(&mut focus, Some("pause.content"));
        content.slot_mut(CHILDREN)?.extend([select, focus]);
        Ok(())
    })
}
