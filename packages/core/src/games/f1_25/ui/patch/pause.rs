//! Addon Settings as a normal pause-menu button, sharing the stock option list's navigation.
use swofty_formats::pkg::{Node, Pkg, Val};

use super::{SESSION_MENU, home::event_mut};
use crate::Result;
use crate::ui::{idf, node::*};

pub const PAUSE_UI: &str = "eaid://ui_package/screens/pause.ui";
pub const PAUSE_SCENE: &str = "eaid://ui_package/art/screens/options/options_pause.idf";
const BUTTON_SCENE: &str = "eaid://ui_package/art/components/options/options_spawned/o_button.idf";
const ROW: &str = "swofty_session_settings";
const ROW_PATH: &str = "pause.content.swofty_session_settings";
const STOCK: &str = "pause.content.options_spawner";
const ROW_HEIGHT: f64 = 0.4;

fn content_command<'a>(content: &'a mut Node, name: &str) -> Result<&'a mut Vec<Node>> {
    content
        .slot_mut(COMMANDS)?
        .iter_mut()
        .find(|c| c.as_obj().and_then(|o| o.str_at("commandName").ok()) == Some(name))
        .ok_or_else(|| err(format!("pause content has no {name} command")))?
        .o_mut()?
        .at_mut("signals")?
        .a_mut()
}

/// The additional button is the first visible option. The game's dynamic options still use their
/// original VM and template spawner; the two widgets transfer focus at the list boundary.
pub fn pause_menu(data: &[u8], templates: &[u8]) -> Result<Vec<u8>> {
    let templates = Pkg::parse(templates)?;
    let template = templates
        .root
        .o()?
        .at("Templates")?
        .a()?
        .iter()
        .find(|t| t.is_node() && t.name() == "pause_options_button")
        .ok_or_else(|| err("pause has no stock options button template"))?;
    edit(data, |p| {
        let screen = first_screen(p)?;
        if screen.name() != "pause" {
            return Err(err("the pause screen file does not hold pause"));
        }
        let content = screen.child_mut("content")?;
        let mut button = instance(
            template,
            "pause.content",
            ROW,
            &[("label", "Addon Settings")],
            true,
        )?;
        button.a_mut()?[LAYOUT] = layout_path(&[ROW]);
        button.slot_mut(EVENTS)?.extend([
            event(
                "focused",
                vec![
                    sig(ROW_PATH, "highlight", "focused"),
                    sig("pause.current_description", "hide", "focused"),
                ],
            ),
            event(
                "unfocused",
                vec![
                    sig(ROW_PATH, "unhighlight", "unfocused"),
                    sig("pause.current_description_text_valid", "query", "unfocused"),
                ],
            ),
            event(
                "pressed",
                vec![
                    sig("pause.audio_theme_trigger", "confirm", "pressed"),
                    sig_with(
                        "pause.Action",
                        "route",
                        "pressed",
                        &[("key", SESSION_MENU.into())],
                    ),
                ],
            ),
            event(
                "navDown",
                vec![
                    sig(ROW_PATH, "unfocus", "navDown"),
                    sig(STOCK, "focusFirstAvailable", "navDown"),
                    sig("pause.audio_theme_trigger", "navigate", "navDown"),
                ],
            ),
        ]);
        fix_ids(&mut button, Some("pause.content"));
        let stock = content.child_mut("options_spawner")?;
        set_prop_value(stock, "wrapSelection", Val::bool(false))?;
        stock.slot_mut(EVENTS)?.push(event(
            "navigate_up_failed",
            vec![
                sig(STOCK, "unfocus", "navigate_up_failed"),
                sig(ROW_PATH, "focus", "navigate_up_failed"),
                sig("pause.audio_theme_trigger", "navigate", "navigate_up_failed"),
            ],
        ));
        event_mut(stock, "spawned")?.extend([
            sig(ROW_PATH, "unfocus", "spawned"),
            sig(ROW_PATH, "unhighlight", "spawned"),
        ]);
        stock.slot_mut(EVENTS)?.push(event(
            "focused",
            vec![
                sig(ROW_PATH, "unhighlight", "focused"),
                sig("pause.current_description_text_valid", "query", "focused"),
            ],
        ));
        for (command, pin) in [
            ("disable_navigation", "inputDisallow"),
            ("enable_navigation", "inputAllow"),
            ("focus", "unfocus"),
            ("reset", "unfocus"),
        ] {
            content_command(content, command)?.push(sig(ROW_PATH, pin, command));
        }
        content.slot_mut(CHILDREN)?.push(button);
        // The stock scene's default animation frame is highlighted. Initialise the static
        // instance to its unselected button state after the screen has transitioned in.
        event_mut(screen.child_mut("Action")?, "finishedTranIn")?.extend([
            sig(ROW_PATH, "reset_button", "finishedTranIn"),
            sig(ROW_PATH, "unhighlight", "finishedTranIn"),
        ]);
        Ok(())
    })
}

fn shift_y(node: &mut Node, dy: f64) -> Result<()> {
    let [x, y, z] = idf::position(node).ok_or_else(|| err("pause scene element has no position"))?;
    node.o_mut()?
        .set("position", Node::Val(idf::vec3([x, y + dy, z, 0.0])));
    Ok(())
}

fn element<'a>(root: &'a mut Node, name: &str) -> Result<&'a mut Node> {
    idf::find_mut(root, name).ok_or_else(|| err(format!("pause scene has no {name}")))
}

/// Reserve one stock-height row at the head of the pause options viewport; leave the bottom edge
/// and its scrolling/magnet layout intact. The added row uses the original pause-button scene.
pub fn pause_scene(data: &[u8]) -> Result<Vec<u8>> {
    let mut doc = Pkg::parse(data)?;
    let entry = idf::scenes_mut(&mut doc)?
        .first_mut()
        .ok_or_else(|| err("pause layout has no scene"))?;
    let root = entry.o_mut()?.at_mut("scene")?;
    let content = element(root, "content_holder_transition")?;
    let mut row = idf::detached(idf::expect(content, "scroll_bar")?);
    idf::rename(&mut row, ROW)?;
    idf::retarget(&mut row, BUTTON_SCENE)?;
    idf::set_param(&mut row, "guid", Val::str("cfd98690-858d-47bd-8825-39a5ab851ae8"))?;
    let mask = idf::expect(content, "list_mask")?;
    let holder = idf::expect(mask, "list_holder_transition")?;
    let spawner = idf::expect(holder, "list_spawner")?;
    let pos = |n: &Node| idf::position(n).ok_or_else(|| err("pause layout has no position"));
    let [mx, my, mz] = pos(mask)?;
    let [hx, hy, hz] = pos(holder)?;
    let [sx, sy, sz] = pos(spawner)?;
    idf::set_transform(
        &mut row,
        [mx + hx + sx, my + hy + sy - ROW_HEIGHT / 2.0, mz + hz + sz],
        [0.0, 0.0, 0.0, -1.0],
        [1.0, 1.0, 1.0],
    )?;
    idf::recompute_ids(
        &mut row,
        &format!("transition_holder.content_holder_transition.{ROW}"),
    )?;
    idf::children_mut(content)?.push(row);

    let mask = element(content, "list_mask")?;
    let height = idf::param(mask, "length")
        .and_then(Val::as_u32)
        .map(f32::from_bits)
        .ok_or_else(|| err("pause mask has no length"))? as f64;
    let width = idf::param(mask, "width")
        .and_then(Val::as_u32)
        .map(f32::from_bits)
        .ok_or_else(|| err("pause mask has no width"))? as f64;
    let half = (height - ROW_HEIGHT) / 2.0;
    idf::set_param(mask, "length", idf::fp32(height - ROW_HEIGHT))?;
    idf::set_param(mask, "minExtents", idf::vec3([-width / 2.0, -half, 0.00005, 0.0]))?;
    idf::set_param(mask, "maxExtents", idf::vec3([width / 2.0, half, 0.00005, 0.0]))?;
    shift_y(mask, -ROW_HEIGHT / 2.0)?;
    shift_y(element(mask, "list_holder_transition")?, -ROW_HEIGHT / 2.0)?;
    shift_y(element(mask, "magnet_full_centre")?, ROW_HEIGHT / 2.0)?;
    shift_y(element(mask, "magnet_full_bottom")?, ROW_HEIGHT)?;
    shift_y(element(content, "scrollbar_boundless")?, -ROW_HEIGHT)?;
    idf::relookup(entry)?;
    doc.to_bytes().map_err(Into::into)
}
