//! A two-row layout for the stock team carousel and the GT3 model controls.

use std::path::PathBuf;

use swofty_formats::pkg::{Node, Pkg, Val};

use super::archives::{Added, read_frag};
use super::era::{first_root, place, set_layout, template_mut};
use super::node::*;
use super::{Patch, check, idf, track_select_gp, ui_file};
use crate::Result;

const SCREEN: &str = "solo_team_select";
const CAROUSEL: &str = "carousel";
const GRID: &str = "gt3_grid";
const GRID_GATE: &str = "gt3_grid_gate";
const GRID_SCENE: &str = "gt3_item_container";
const COLUMNS: usize = 7;
const ROWS: usize = 2;
// The stock carousel offsets its list and the summary's sibling anchor differently.
const TILE_CENTER_X: f64 = -3.53;
const TILE_COLUMN_SPACING: f64 = 1.16;
const TILE_FIRST_ROW_Y: f64 = 0.78;
const SUMMARY_CENTER_X: f64 = 3.80;
const LIVERY_PANEL: &str = "special_liveries_descriptions";
const LIVERY_LISTENER: &str = "select_next_tile";
const CONFIRM_LISTENER: &str = "gt3_confirm_input";
const CONFIRM_GATE: &str = "gt3_confirm_gate";
const STOCK_POINTER_BUTTON: &str = "invitational_event_tile";
const MODEL_LISTENER: &str = "gt3_next_model_input";
const MODEL_TOOLTIP: &str = "gt3_next_model_tooltip";
const MODEL_SUMMARY: &str = "gt3_model_summary";
const FOOTER: &str = "tool_tip_interface";
const MODEL_SUMMARY_LABELS: [(&str, &str); 3] = [
    ("manufacturer", "group_manufacturer_name"),
    ("model", "group_model_name"),
    ("count", "group_model_count"),
];
const CAROUSEL_SCENE: &str = "eaid://ui_package/art/components/team_select/ts_carousel.idf";
const LIVERY_SCENE: &str = "eaid://ui_package/art/components/team_select/ts_livery_info.idf";
const STOCK_TILE: &str =
    "eaid://ui_package/art/components/tiles/tiles_general/1x1_sqr_carousel_team_item.idf";
const GT3_TILE: &str = "eaid://ui_package/art/components/tiles/tiles_general/swofty_gt3_team_item.idf";

fn route_input(wrapper: &mut Node, parent: &str) -> Result<()> {
    let stock = format!("{parent}.{CAROUSEL}");
    let grid = format!("{parent}.{GRID}");
    let gate = format!("{parent}.{GRID_GATE}");
    for name in ["focus", "inputAllow", "inputDisallow"] {
        let signals = super::era::named(wrapper, COMMANDS, "commandName", name)?
            .at_mut("signals")?
            .a_mut()?;
        if name == "focus" {
            *signals = vec![sig(&gate, "query", name)];
        } else {
            signals.push(sig(&grid, name, name));
        }
    }
    let focus = |active: &str, inactive: &str, from: &str| {
        [sig(inactive, "unfocus", from), sig(inactive, "disable", from)]
            .into_iter()
            .chain(["activate", "refreshHighlights", "enable", "focus"].map(|pin| sig(active, pin, from)))
            .collect()
    };
    wrapper.slot_mut(CHILDREN)?.push(svcd_node(
        GRID_GATE,
        *b"bool",
        "true",
        "team_groups",
        vec![
            event("yes", focus(&grid, &stock, "yes")),
            event("no", focus(&stock, &grid, "no")),
        ],
    ));
    Ok(())
}

fn model_input(team: &mut Node) -> Result<()> {
    let panel = team.child_mut(LIVERY_PANEL)?;
    let context = panel.props()?.at("dataContext")?.clone();
    panel.props_mut()?.drop_key("dataContext");
    set_prop(panel.child_mut("description_content")?, "dataContext", context)?;
    let stock = panel.child_mut(LIVERY_LISTENER)?;
    let template = stock.clone();
    set_prop(stock, "enabled", bool_prop(true, Some("team_groups"), true))?;

    let raise = |pin: &str, command: &str| {
        sig_with(
            SCREEN,
            "raise_command",
            pin,
            &[("command", Attr::Map(vec![("name".into(), command.into())]))],
        )
    };
    let confirm_path = format!("{SCREEN}.{CONFIRM_GATE}");
    for (name, action, command, gate) in [
        (
            MODEL_LISTENER,
            "Menu Extra1",
            "next_pip",
            "group_can_switch_model",
        ),
        ("gt3_row_up", "Menu Up", "gt3_row_up", "team_groups"),
        ("gt3_row_down", "Menu Down", "gt3_row_down", "team_groups"),
        (CONFIRM_LISTENER, "Menu Accept", "select_pressed", "team_groups"),
    ] {
        let mut listener = template.clone();
        rename(&mut listener, name)?;
        set_prop_value(&mut listener, "action_name", Val::str(action))?;
        for prop in ["enabled", "visible"] {
            set_prop(&mut listener, prop, bool_prop(false, Some(gate), false))?;
        }
        let pressed = if name == CONFIRM_LISTENER {
            sig(&confirm_path, "query", "pressed")
        } else {
            raise("pressed", command)
        };
        *listener.slot_mut(EVENTS)? = vec![event("pressed", vec![pressed])];
        fix_ids(&mut listener, Some(SCREEN));
        team.slot_mut(CHILDREN)?.push(listener);
        let target = format!("{SCREEN}.{name}");
        for (command, pin) in [("enable_input", "inputAllow"), ("disable_input", "inputDisallow")] {
            wire_command(team, command, &target, pin)?;
        }
    }
    let mut confirm = svcd_node(
        CONFIRM_GATE,
        *b"bool",
        "true",
        "can_select",
        vec![event("yes", vec![raise("yes", "select_pressed")])],
    );
    fix_ids(&mut confirm, Some(SCREEN));
    team.slot_mut(CHILDREN)?.push(confirm);

    let footer = team.child_mut(FOOTER)?;
    let mut tooltip = clone_node(
        footer.child("advance")?,
        &format!("{SCREEN}.{FOOTER}"),
        MODEL_TOOLTIP,
    )?;
    set_prop(
        &mut tooltip,
        "visible",
        bool_prop(false, Some("group_can_switch_model"), false),
    )?;
    set_prop_value(&mut tooltip, "tooltipsName", Val::str("special_livery_select"))?;
    let text = tooltip.child_mut("text")?;
    set_prop(text, "text", prop(s("Next model"), None))?;
    set_prop_value(text, "localise", Val::bool(false))?;
    footer.slot_mut(CHILDREN)?.push(tooltip);
    Ok(())
}

fn pointer_command(index: usize) -> String {
    // A fixed prefix followed by one ASCII character lets native match these indexed command hashes.
    format!("gt3_pointer_{}", char::from(b'a' + index as u8))
}

fn tile_pointer(template: &Node, index: usize) -> Result<Node> {
    let name = pointer_command(index);
    let mut button = template.clone();
    rename(&mut button, &name)?;
    set_layout(&mut button, &["bg_1"])?;
    button.props_mut()?.drop_key("animData");
    for slot in [CHILDREN, COMMANDS, COMPONENT] {
        button.slot_mut(slot)?.clear();
    }
    set_prop_value(&mut button, "supportMouse", Val::bool(true))?;
    set_prop_value(&mut button, "supportJoystick", Val::bool(false))?;
    *button.slot_mut(EVENTS)? = vec![event(
        "pressed",
        vec![sig_with(
            SCREEN,
            "raise_command",
            "pressed",
            &[("command", Attr::Map(vec![("name".into(), name.into())]))],
        )],
    )];
    Ok(button)
}

fn stock_carousel(stock: &Node, pointer: &Node, wrapper_path: &str) -> Result<Node> {
    let mut grid = clone_node(stock, wrapper_path, GRID)?;
    set_layout(&mut grid, &[GRID_SCENE])?;
    // Keep the stock UILA responsible for data, list entries, mouse input and selection.
    // Its non-scrolling slots are placed in two physical rows by the scene.
    let slots = (COLUMNS * ROWS) as u32;
    for key in ["viewWidth", "focusWidth", "scrollMinWidth"] {
        set_prop_value(&mut grid, key, Val::raw(*b"ui32", slots.to_le_bytes()))?;
    }
    set_prop_value(&mut grid, "centeredScrollX", Val::bool(false))?;
    set_prop(&mut grid, "visible", bool_prop(false, Some("team_groups"), false))?;
    // Input handling is configured when the list is initialized. The focus gate enables
    // just the visible carousel. Confirm is handled once at the grouped screen root.
    for (key, enabled) in [
        ("handleInput", true),
        ("canPressSelect", false),
        ("canPressBack", true),
    ] {
        set_prop(&mut grid, key, prop(boolv(enabled), None))?;
    }

    let grid_path = format!("{wrapper_path}.{GRID}");
    grid.slot_mut(CHILDREN)?
        .retain(|child| child.name() != "select_listener");
    let select_listener = format!("{grid_path}.select_listener");
    super::era::named(&mut grid, COMMANDS, "commandName", "activate")?
        .at_mut("signals")?
        .a_mut()?
        .retain(|sig| {
            sig.as_obj().and_then(|obj| obj.str_at("to_object_name").ok()) != Some(select_listener.as_str())
        });
    grid.slot_mut(EVENTS)?.retain(|event| {
        event.as_obj().and_then(|obj| obj.str_at("eventName").ok()) != Some("selectedPressed")
    });
    let existing = grid
        .slot(CHILDREN)?
        .iter()
        .filter(|child| child.type_code() == "UILE")
        .count();
    if existing > COLUMNS * ROWS {
        return Err(err("stock team carousel has more entries than the GT3 layout"));
    }
    for i in existing..COLUMNS * ROWS {
        let tile = clone_node(grid.child("entry_0")?, &grid_path, &format!("entry_{i}"))?;
        grid.slot_mut(CHILDREN)?.push(tile);
    }
    for i in 0..COLUMNS * ROWS {
        let stock_name = format!("entry_{i}");
        let name = format!("gt3_entry_{i}");
        // The stock carousel stays instantiated when hidden. Give the grouped entries
        // distinct local name hashes and layout names as well as distinct full path IDs.
        rename_refs(
            &mut grid,
            &format!("{grid_path}.{stock_name}"),
            &format!("{grid_path}.{name}"),
        );
        let tile = grid.child_mut(&stock_name)?;
        rename(tile, &name)?;
        set_layout(tile, &[&format!("gt3_item_{i}")])?;
        let content = tile.child_mut("content")?;
        content
            .slot_mut(CHILDREN)?
            .retain(|child| !matches!(child.name(), "special_livery_pips" | "notifications_hide"));
        content.slot_mut(CHILDREN)?.push(tile_pointer(pointer, i)?);
    }
    Ok(grid)
}

fn build_ui(data: &[u8]) -> Result<Vec<u8>> {
    let mut pkg = Pkg::parse(data)?;
    let root = pkg.root.o_mut()?;
    let pointer = template_mut(root, STOCK_POINTER_BUTTON)?.clone();
    let team = template_mut(root, SCREEN)?;
    let parent = team.child_mut(CAROUSEL)?;
    let stock = parent.child_mut(CAROUSEL)?;
    let wrapper_path = format!("{SCREEN}.{CAROUSEL}");
    let grid = stock_carousel(stock, &pointer, &wrapper_path)?;

    set_prop(stock, "visible", bool_prop(true, Some("team_stock"), false))?;
    let mut summary = visible_node(MODEL_SUMMARY, MODEL_SUMMARY, false, Some("team_groups"), false);
    for (label, binding) in MODEL_SUMMARY_LABELS {
        let mut node = label_node(label, label, *b"stri", Some(binding), "", None);
        set_prop_value(&mut node, "localise", Val::bool(false))?;
        summary.slot_mut(CHILDREN)?.push(node);
    }
    parent.slot_mut(CHILDREN)?.extend([grid, summary]);
    route_input(parent, &wrapper_path)?;
    fix_ids(parent, Some(SCREEN));
    let gate = format!("{wrapper_path}.{GRID_GATE}");
    wire_command(team, "been_shown", &gate, "register")?;
    wire_command(team, "been_hidden", &gate, "unregister")?;
    model_input(team)?;

    let out = pkg.to_bytes()?;
    let (_, _, problems) = check::integrity(&out)?;
    if !problems.is_empty() {
        return Err(err(format!("the GT3 manufacturer grid: {}", problems.join("; "))));
    }
    Ok(out)
}

fn element_copy(template: &Node, name: &str, guid: u32) -> Result<Node> {
    let mut new = idf::detached(template);
    idf::rename(&mut new, name)?;
    idf::set_param(
        &mut new,
        "guid",
        Val::str(format!("07c71ec0-0571-4534-88bb-{guid:012x}")),
    )?;
    Ok(new)
}

fn retarget_preserving_material(e: &mut Node, scene: &str) -> Result<()> {
    let material = idf::param_str(e, "XrefMaterialBinding").map(str::to_owned);
    idf::retarget(e, scene)?;
    if let Some(material) = material {
        idf::set_param(e, "XrefMaterialBinding", Val::str(material))?;
    }
    Ok(())
}

fn model_summary(livery: &Node) -> Result<Node> {
    let original = idf::expect(livery, "scaler_bg")?;
    let mut summary = element_copy(original, MODEL_SUMMARY, 30)?;
    place(&mut summary, SUMMARY_CENTER_X, 1.20, None, None)?;
    for (name, size) in [
        ("topmargin", 0.08),
        ("bottommargin", 0.08),
        ("leftmargin", 0.24),
        ("rightmargin", 0.24),
    ] {
        idf::set_param(&mut summary, name, idf::floats(*b"fp32", &[size]))?;
    }

    let children = idf::children_mut(&mut summary)?;
    children.clear();
    children.push(element_copy(idf::expect(original, "panel_bg")?, "panel_bg", 31)?);
    for (i, ((label, _), sample, x, width, align)) in [
        (MODEL_SUMMARY_LABELS[0], "header", -3.95, 2.15, "left"),
        (MODEL_SUMMARY_LABELS[1], "description", -1.43, 4.8, "left"),
        (MODEL_SUMMARY_LABELS[2], "header", 4.03, 0.9, "right"),
    ]
    .into_iter()
    .enumerate()
    {
        let mut text = element_copy(idf::expect(original, sample)?, label, 32 + i as u32)?;
        place(&mut text, x, 0.0, None, None)?;
        idf::set_param_like(&mut text, "halign", Val::str(align))?;
        idf::set_param_like(&mut text, "wrapping", Val::str("clampwidth"))?;
        idf::set_param(&mut text, "boxWidth", idf::floats(*b"fp32", &[width]))?;
        children.push(text);
    }
    idf::recompute_ids(&mut summary, &format!("transition_null.{MODEL_SUMMARY}"))?;
    Ok(summary)
}

fn carousel_scene(stock: &[u8], livery: &[u8]) -> Result<Vec<u8>> {
    let doc = Pkg::parse(livery)?;
    let summary = model_summary(first_root(&doc)?)?;
    idf::renamed_scene(stock, CAROUSEL_SCENE, CAROUSEL_SCENE, |root| {
        let original = idf::expect(root, "item_container")?;
        let sample = idf::expect(original, "item_1")?;
        let mut container = element_copy(original, GRID_SCENE, 1)?;
        place(&mut container, 0.0, 0.0, None, None)?;
        let children = idf::children_mut(&mut container)?;
        children.clear();
        for i in 0..COLUMNS * ROWS {
            let mut item = element_copy(sample, &format!("gt3_item_{i}"), 10 + i as u32)?;
            retarget_preserving_material(&mut item, GT3_TILE)?;
            let x = TILE_CENTER_X + ((i % COLUMNS) as f64 - (COLUMNS - 1) as f64 / 2.0) * TILE_COLUMN_SPACING;
            let y = TILE_FIRST_ROW_Y - (i / COLUMNS) as f64 * 0.97;
            place(&mut item, x, y, Some(0.72), None)?;
            children.push(item);
        }
        idf::recompute_ids(&mut container, &format!("transition_null.{GRID_SCENE}"))?;
        let transition =
            idf::find_mut(root, "transition_null").ok_or_else(|| err("missing team carousel transition"))?;
        idf::children_mut(transition)?.extend([summary, container]);
        Ok(())
    })
}

pub(super) fn add<'a>(
    input: &dyn Fn(&str) -> PathBuf,
    rel: &str,
    patches: &mut Vec<(&'static str, usize, Patch<'a>)>,
    added: &mut Vec<Added>,
) -> Result<()> {
    let stock = input(&ui_file(track_select_gp::ARCHIVES[1]));
    let tile = idf::renamed_scene(&read_frag(&stock, STOCK_TILE, 0)?, STOCK_TILE, GT3_TILE, |root| {
        let content =
            idf::find_mut(root, "reaction_anim_null").ok_or_else(|| err("missing team tile layout"))?;
        idf::children_mut(content)?.retain(|e| !matches!(idf::elem_name(e), "tile_pips" | "notification"));
        Ok(())
    })?;
    let archive = input(&ui_file(rel));
    let carousel = carousel_scene(
        &read_frag(&archive, CAROUSEL_SCENE, 0)?,
        &read_frag(&archive, LIVERY_SCENE, 0)?,
    )?;
    patches.push((track_select_gp::UI, track_select_gp::FRAGMENT, Box::new(build_ui)));
    patches.push((CAROUSEL_SCENE, 0, Box::new(move |_| Ok(carousel))));
    added.push((GT3_TILE.to_owned(), "UILayout", vec![tile]));
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::super::archives::{ArchiveWriter, write_archive};
    use super::*;
    use swofty_formats::{erp::Packer, pkg::Value};

    #[test]
    #[ignore = "needs SWOFTY_STOCK_GAME, a stock F1 25 folder"]
    fn manufacturer_carousel_and_summary_match_both_scene_archives() {
        let stock = PathBuf::from(std::env::var_os("SWOFTY_STOCK_GAME").expect("set"));
        let out = std::env::temp_dir().join(format!("swofty-manufacturer-grid-{}", std::process::id()));
        let input = |path: &str| stock.join(path);
        let packer = Packer::default();
        let archive_writer = ArchiveWriter::new(&packer);
        for rel in track_select_gp::ARCHIVES {
            let mut patches = Vec::new();
            let mut added = Vec::new();
            add(&input, rel, &mut patches, &mut added).unwrap();
            let archive = out.join(ui_file(rel));
            write_archive(&input(&ui_file(rel)), &archive, patches, added, &archive_writer).unwrap();
            let bytes = read_frag(&archive, track_select_gp::UI, track_select_gp::FRAGMENT).unwrap();
            let mut doc = Pkg::parse(&bytes).unwrap();
            let template = template_mut(doc.root.o_mut().unwrap(), SCREEN).unwrap();
            let listener = template.child(MODEL_LISTENER).unwrap();
            assert!(canonical(listener).contains("next_pip"));
            assert!(canonical(listener).contains("Menu Extra1"));
            let confirm = template.child(CONFIRM_LISTENER).unwrap();
            assert!(canonical(confirm).contains("Menu Accept"));
            assert!(canonical(confirm).contains(CONFIRM_GATE));
            let gate = canonical(template.child(CONFIRM_GATE).unwrap());
            assert!(gate.contains("can_select") && gate.contains("select_pressed"));
            let tooltip = template.child(FOOTER).unwrap().child(MODEL_TOOLTIP).unwrap();
            assert!(canonical(tooltip).contains("Next model"));
            let wrapper = template.child(CAROUSEL).unwrap();
            let grid = wrapper.child(GRID).unwrap();
            let stock = wrapper.child(CAROUSEL).unwrap();
            let props = grid.props().unwrap();
            assert_eq!(grid.type_code(), "UILA");
            assert!(grid.child("select_listener").is_err());
            for (key, enabled) in [
                ("handleInput", true),
                ("canPressSelect", false),
                ("canPressBack", true),
            ] {
                let setting = props.at(key).unwrap().as_obj().unwrap();
                let value = setting.at("value").unwrap().as_val().unwrap();
                assert_eq!(value.ty, *b"bool");
                assert!(
                    matches!(&value.value, Value::Raw(bytes) if bytes.first() == Some(&u8::from(enabled))),
                    "{rel}: {key} must initialize as {enabled}"
                );
                assert!(setting.get("dbentry").is_none(), "{rel}: {key} must be static");
            }
            for (prop, dbentry) in [
                ("data", "teams"),
                ("dataContext", "teams"),
                ("selection", "selected_team"),
            ] {
                assert_eq!(
                    props
                        .at(prop)
                        .unwrap()
                        .as_obj()
                        .unwrap()
                        .str_at("dbentry")
                        .unwrap(),
                    dbentry
                );
            }
            let tiles = grid.slot(CHILDREN).unwrap();
            assert_eq!(
                tiles.iter().filter(|n| n.type_code() == "UILE").count(),
                COLUMNS * ROWS
            );
            for i in 0..COLUMNS * ROWS {
                let t = grid.child(&format!("gt3_entry_{i}")).unwrap();
                if let Ok(stock_tile) = stock.child(&format!("entry_{i}")) {
                    for id in ["id", "nameId"] {
                        let hash = |node: &Node| {
                            node.props()
                                .unwrap()
                                .at(id)
                                .unwrap()
                                .as_val()
                                .unwrap()
                                .as_u32()
                                .unwrap()
                        };
                        assert_ne!(hash(t), hash(stock_tile), "{rel}: tile {i} shares a stock {id}");
                    }
                }
                let content = t.child("content").unwrap();
                let click = content.child(&pointer_command(i)).unwrap();
                assert_eq!(click.type_code(), "UIBT");
                let text = canonical(click);
                for binding in [
                    "supportMouse",
                    "supportJoystick",
                    "bg_1",
                    "pressed",
                    "raise_command",
                ] {
                    assert!(text.contains(binding), "{rel}: tile {i} lacks pointer {binding}");
                }
                assert!(
                    content.child("badge").is_ok(),
                    "{rel}: tile {i} has no stock badge"
                );
                assert!(
                    content.child("special_livery_pips").is_err(),
                    "{rel}: tile {i} still has pips"
                );
            }
            let summary = wrapper.child(MODEL_SUMMARY).unwrap();
            for (label, binding) in MODEL_SUMMARY_LABELS {
                let text = summary.child(label).unwrap().props().unwrap().at("text").unwrap();
                assert_eq!(text.as_obj().unwrap().str_at("dbentry").unwrap(), binding);
            }
            for name in [CAROUSEL_SCENE, GT3_TILE] {
                let scene = Pkg::parse(&read_frag(&archive, name, 0).unwrap()).unwrap();
                assert!(idf::id_problems(&scene).unwrap().is_empty(), "{rel}: {name}");
                assert!(idf::xref_mismatches(&scene).unwrap().is_empty(), "{rel}: {name}");
            }
        }
        super::super::track_select::loader_check(
            &input,
            &out,
            &track_select_gp::ARCHIVES,
            "the GT3 manufacturer grid",
        )
        .unwrap();
        std::fs::remove_dir_all(out).unwrap();
    }
}
