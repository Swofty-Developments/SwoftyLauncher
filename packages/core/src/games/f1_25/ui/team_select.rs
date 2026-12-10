//! The GT3 manufacturer's 7-by-2 tile grid, driven by the solo team select view model.

use std::path::PathBuf;

use swofty_formats::pkg::{Node, Pkg, Val};

use super::archives::{Added, read_frag};
use super::era::{place, set_dbentry, set_layout, template_mut};
use super::node::*;
use super::{Patch, check, idf, track_select_gp, ui_file};
use crate::Result;

const SCREEN: &str = "solo_team_select";
const DRIVER_SCREEN: &str = "solo_custom_driver_select";
const CAROUSEL: &str = "carousel";
const GRID: &str = "gt3_grid";
const GRID_GATE: &str = "gt3_grid_gate";
const GRID_SCENE: &str = "gt3_item_container";
const COLUMNS: usize = 7;
const ROWS: usize = 2;
const PIPS: usize = 9;
const LIVERY_PIPS: &str = "special_livery_pips";
const LIVERY_PANEL: &str = "special_liveries_descriptions";
const LIVERY_LISTENER: &str = "select_next_tile";
const MODEL_LISTENER: &str = "gt3_next_model_input";
const MODEL_TOOLTIP: &str = "gt3_next_model_tooltip";
const FOOTER: &str = "tool_tip_interface";
const PIP_STATES: [(&str, [u8; 4]); 2] = [
    ("inactive", [151, 151, 151, 255]),
    ("selected", [255, 255, 255, 255]),
];
const CAROUSEL_SCENE: &str = "eaid://ui_package/art/components/team_select/ts_carousel.idf";
const STOCK_TILE: &str =
    "eaid://ui_package/art/components/tiles/tiles_general/1x1_sqr_carousel_team_item.idf";
const STOCK_PIPS: &str = "eaid://ui_package/art/components/tiles/tiles_general/tile_pagination.idf";
const GT3_TILE: &str = "eaid://ui_package/art/components/tiles/tiles_general/swofty_gt3_team_item.idf";
const GT3_PIPS: &str = "eaid://ui_package/art/components/tiles/tiles_general/swofty_gt3_team_pips.idf";

fn tile_pips(tile: &mut Node) -> Result<()> {
    let panel = tile.child_mut("content")?.child_mut(LIVERY_PIPS)?;
    panel.props_mut()?.drop_key("dataContext");
    let group_sample = panel.child("livery_1")?.clone();
    let pip_sample = group_sample.child("pip")?;
    let pips = panel.slot_mut(CHILDREN)?;
    pips.clear();
    for k in 0..PIPS {
        let slot = format!("pip_{}", k + 1);
        let mut group = group_sample.clone();
        rename(&mut group, &slot)?;
        group.props_mut()?.drop_key("dataContext");
        set_prop(
            &mut group,
            "visible",
            bool_prop(false, Some(&format!("group_pip_{k}")), false),
        )?;
        let children = group.slot_mut(CHILDREN)?;
        children.clear();
        for (state, colour) in PIP_STATES {
            let name = format!("{slot}_{state}");
            let binding = format!("group_pip_{k}_{state}");
            let mut pip = pip_sample.clone();
            rename(&mut pip, state)?;
            set_layout(&mut pip, &[&name])?;
            set_prop(&mut pip, "visible", bool_prop(false, Some(&binding), false))?;
            set_prop_value(&mut pip, "colourOverride", Val::raw(*b"rgba", colour))?;
            pip.props_mut()?.drop_key("animData");
            children.push(pip);
        }
        pips.push(group);
    }
    Ok(())
}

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
    let focus = |target: &str, from: &str, refresh: &str| {
        ["activate", refresh, "enable", "focus"]
            .into_iter()
            .map(|pin| sig(target, pin, from))
            .collect()
    };
    wrapper.slot_mut(CHILDREN)?.push(svcd_node(
        GRID_GATE,
        *b"bool",
        "true",
        "team_groups",
        vec![
            event("yes", focus(&grid, "yes", "refreshSelection")),
            event("no", focus(&stock, "no", "refreshHighlights")),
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
    let mut listener = stock.clone();
    set_prop(stock, "enabled", bool_prop(true, Some("team_groups"), true))?;

    rename(&mut listener, MODEL_LISTENER)?;
    for prop in ["enabled", "visible"] {
        set_prop(&mut listener, prop, bool_prop(false, Some("team_groups"), false))?;
    }
    *listener.slot_mut(EVENTS)? = vec![event(
        "pressed",
        vec![
            sig(&format!("{SCREEN}.audio_theme_trigger"), "confirm", "pressed"),
            sig_with(
                SCREEN,
                "raise_command",
                "pressed",
                &[("command", Attr::Map(vec![("name".into(), "next_pip".into())]))],
            ),
        ],
    )];
    fix_ids(&mut listener, Some(SCREEN));
    team.slot_mut(CHILDREN)?.push(listener);
    let target = format!("{SCREEN}.{MODEL_LISTENER}");
    for (command, pin) in [("enable_input", "inputAllow"), ("disable_input", "inputDisallow")] {
        wire_command(team, command, &target, pin)?;
    }

    let footer = team.child_mut(FOOTER)?;
    let mut tooltip = clone_node(
        footer.child("advance")?,
        &format!("{SCREEN}.{FOOTER}"),
        MODEL_TOOLTIP,
    )?;
    set_prop(
        &mut tooltip,
        "visible",
        bool_prop(false, Some("team_groups"), false),
    )?;
    set_prop_value(&mut tooltip, "tooltipsName", Val::str("special_livery_select"))?;
    let text = tooltip.child_mut("text")?;
    set_prop(text, "text", prop(s("Next model"), None))?;
    set_prop_value(text, "localise", Val::bool(false))?;
    footer.slot_mut(CHILDREN)?.push(tooltip);
    Ok(())
}

fn build_ui(data: &[u8]) -> Result<Vec<u8>> {
    let mut pkg = Pkg::parse(data)?;
    let root = pkg.root.o_mut()?;
    let mut grid = template_mut(root, DRIVER_SCREEN)?.find_mut("grid.grid")?.clone();
    let team = template_mut(root, SCREEN)?;
    let parent = team.child_mut(CAROUSEL)?;
    let stock = parent.child_mut(CAROUSEL)?;
    let wrapper_path = format!("{SCREEN}.{CAROUSEL}");
    let grid_path = format!("{wrapper_path}.{GRID}");
    let source = clone_node(stock, &wrapper_path, GRID)?;

    set_prop(stock, "visible", bool_prop(true, Some("team_stock"), false))?;
    set_prop(stock, "handleInput", bool_prop(true, Some("team_stock"), false))?;
    rename(&mut grid, GRID)?;
    set_layout(&mut grid, &[GRID_SCENE])?;
    for prop_name in ["data", "dataContext"] {
        set_dbentry(&mut grid, prop_name, "teams")?;
    }
    set_dbentry(&mut grid, "selection", "selected_team")?;
    for (key, value) in [
        ("dataStride", COLUMNS),
        ("viewWidth", COLUMNS),
        ("viewHeight", ROWS),
    ] {
        set_prop(&mut grid, key, prop(u32v(value as u32), None))?;
    }
    set_prop(&mut grid, "visible", bool_prop(false, Some("team_groups"), false))?;
    set_prop(
        &mut grid,
        "handleInput",
        bool_prop(false, Some("team_groups"), false),
    )?;
    set_prop(&mut grid, "canPressSelect", prop(boolv(true), None))?;
    set_prop(&mut grid, "canPressBack", prop(boolv(true), None))?;
    *grid.slot_mut(EVENTS)? = source.slot(EVENTS)?.clone();
    grid.slot_mut(COMMANDS)?.clear();
    let original_tile = source.child("entry_0")?;
    let children = grid.slot_mut(CHILDREN)?;
    children.clear();
    for i in 0..COLUMNS * ROWS {
        let name = format!("entry_{i}");
        let mut tile = clone_node(original_tile, &grid_path, &name)?;
        set_layout(&mut tile, &[&format!("item_{}", i + 1)])?;
        tile_pips(&mut tile)?;
        children.push(tile);
    }
    for (name, pin) in [("activate", "initialise"), ("reset", "unfocus")] {
        let signals = (0..COLUMNS * ROWS)
            .map(|i| sig(&format!("{grid_path}.entry_{i}"), pin, name))
            .collect();
        grid.slot_mut(COMMANDS)?.push(command(name, signals));
    }
    parent.slot_mut(CHILDREN)?.push(grid);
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

fn carousel_scene(stock: &[u8]) -> Result<Vec<u8>> {
    idf::renamed_scene(stock, CAROUSEL_SCENE, CAROUSEL_SCENE, |root| {
        let original = idf::expect(root, "item_container")?;
        let sample = idf::expect(original, "item_1")?;
        let mut container = element_copy(original, GRID_SCENE, 1)?;
        place(&mut container, 0.0, 0.0, None, None)?;
        let children = idf::children_mut(&mut container)?;
        children.clear();
        for i in 0..COLUMNS * ROWS {
            let mut item = element_copy(sample, &format!("item_{}", i + 1), 10 + i as u32)?;
            retarget_preserving_material(&mut item, GT3_TILE)?;
            let x = ((i % COLUMNS) as f64 - (COLUMNS - 1) as f64 / 2.0) * 1.45;
            let y = 0.27 - (i / COLUMNS) as f64 * 1.17;
            place(&mut item, x, y, Some(0.82), None)?;
            children.push(item);
        }
        idf::recompute_ids(&mut container, &format!("transition_null.{GRID_SCENE}"))?;
        let transition =
            idf::find_mut(root, "transition_null").ok_or_else(|| err("missing team carousel transition"))?;
        idf::children_mut(transition)?.push(container);
        Ok(())
    })
}

fn pips_scene(stock: &[u8]) -> Result<Vec<u8>> {
    idf::renamed_scene(stock, STOCK_PIPS, GT3_PIPS, |root| {
        let sample = idf::detached(idf::expect(root, "pip_1")?);
        let stacker = idf::find_mut(root, "stacker").ok_or_else(|| err("missing team pips stacker"))?;
        let pips = idf::children_mut(stacker)?;
        pips.clear();
        for k in 0..PIPS {
            for (i, (state, _)) in PIP_STATES.into_iter().enumerate() {
                let slot = format!("pip_{}_{state}", k + 1);
                let mut pip = element_copy(&sample, &slot, 40 + (2 * k + i) as u32)?;
                place(&mut pip, 0.05 + k as f64 * 0.14, 0.0, Some(0.65), None)?;
                idf::recompute_ids(&mut pip, &format!("centre.stacker.{slot}"))?;
                pips.push(pip);
            }
        }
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
        let pips = idf::find_mut(root, "tile_pips").ok_or_else(|| err("missing team tile pips"))?;
        retarget_preserving_material(pips, GT3_PIPS)
    })?;
    let pips = pips_scene(&read_frag(&stock, STOCK_PIPS, 0)?)?;
    let carousel = carousel_scene(&read_frag(&input(&ui_file(rel)), CAROUSEL_SCENE, 0)?)?;
    patches.push((track_select_gp::UI, track_select_gp::FRAGMENT, Box::new(build_ui)));
    patches.push((CAROUSEL_SCENE, 0, Box::new(move |_| Ok(carousel))));
    added.push((GT3_TILE.to_owned(), "UILayout", vec![tile]));
    added.push((GT3_PIPS.to_owned(), "UILayout", vec![pips]));
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::super::archives::{ArchiveWriter, write_archive};
    use super::*;
    use swofty_formats::erp::Packer;

    #[test]
    #[ignore = "needs SWOFTY_STOCK_GAME, a stock F1 25 folder"]
    fn manufacturer_grid_and_pips_match_both_scene_archives() {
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
            let tooltip = template.child(FOOTER).unwrap().child(MODEL_TOOLTIP).unwrap();
            assert!(canonical(tooltip).contains("Next model"));
            let grid = template.find_mut("carousel.gt3_grid").unwrap();
            assert_eq!(grid.type_code(), "UITB");
            let tiles = grid.slot(CHILDREN).unwrap();
            assert_eq!(tiles.len(), COLUMNS * ROWS);
            for tile in tiles {
                let pips = tile.child("content").unwrap().child(LIVERY_PIPS).unwrap();
                let children = pips.slot(CHILDREN).unwrap();
                assert_eq!(children.len(), PIPS);
                for (i, pip) in children.iter().enumerate() {
                    assert_eq!(pip.slot(CHILDREN).unwrap().len(), PIP_STATES.len());
                    for (state, _) in PIP_STATES {
                        let shape = pip.child(state).unwrap();
                        let props = shape.props().unwrap();
                        let visible = props.at("visible").unwrap().as_obj().unwrap();
                        assert_eq!(
                            visible.str_at("dbentry").unwrap(),
                            format!("group_pip_{i}_{state}")
                        );
                        let colour = props.at("colourOverride").unwrap().as_obj().unwrap();
                        assert!(
                            colour.get("dbentry").is_none(),
                            "{rel}: pip {i} colour binds to the VM"
                        );
                    }
                }
            }
            for name in [CAROUSEL_SCENE, GT3_TILE, GT3_PIPS] {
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
