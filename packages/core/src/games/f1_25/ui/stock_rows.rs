//! The addon rows of the race MFD's pit and car settings pages: clones of the pit page's front wing
//! repair row whose texts and flags the core writes under `ui_menu_data.swofty.mfd_r<slot>`, and whose
//! left and right raise the view-model commands `swofty_mfd_<slot>_left` and `_right`.

use swofty_addon::manifest::MfdRowPage;
use swofty_formats::pkg::{Node, Val};

use super::addons_page::PageRow;
use super::mfd::{drop_signals_to_missing, node_paths, template_mut};
use super::node::*;
use crate::Result;

const TEMPLATE: &str = "hud_mfd_dynamic";
const PANELS: &str = "mfd.attacher";
const LIST: &str = "settings_list";
const STOCK_PANEL: &str = "pit_settings_panel";
const STOCK_ROW: &str = "repair";
const DROPPED: &[&str] = &[
    "is_slider_min",
    "is_slider_min_unhighlighted",
    "is_slider_max",
    "is_slider_max_unhighlighted",
    "repair_toggle",
];
/// The addon page: a copy of the pit page with the owner's title in place of the pit window and the
/// addon page rows in place of the game's, its list reading the list the core builds in the UI data.
pub const PAGE_PANEL: &str = "swofty_mfd_page_panel";
pub const PAGE_ENABLED: &str = "#ui_menu_data.swofty.mfd_page_enabled";
pub const PAGE_LIST: &str = "#ui_menu_data.swofty.mfd_list";
const PAGE_HEIGHT: usize = 6;
const TITLE_GROUP: &str = "pit position";
const TITLE_LABEL: &str = "Pit_window_title";
/// The tones a row's value takes besides white, each a copy of the value label in that colour that shows while the
/// row's `tone_<name>` flag is set.
pub const TONES: &[(&str, [u8; 4])] = &[
    ("green", [0x3c, 0xd2, 0x5a, 0xff]),
    ("amber", [0xff, 0xb4, 0x1e, 0xff]),
    ("red", [0xff, 0x3c, 0x32, 0xff]),
];

pub fn row_name(slot: usize) -> String {
    format!("swofty_mfd_{slot}")
}

/// The ui data dictionary of a row: `text`, `visible`, `enabled` and a `tone_<name>` flag per tone.
pub fn data_path(slot: usize) -> String {
    format!("ui_menu_data.swofty.mfd_r{slot}")
}

pub fn command(slot: usize, right: bool) -> String {
    format!("swofty_mfd_{slot}_{}", if right { "right" } else { "left" })
}

/// The row's entry in `ui_menu_data.swofty`: what it shows until the core writes it.
pub fn state(r: &PageRow) -> (String, Node) {
    let name = format!("mfd_r{}", r.slot);
    let text = r.values.get(r.default).cloned().unwrap_or_default();
    let entries: Vec<(String, Node)> = vec![
        ("text".to_owned(), uidb_var("text", "uistring", s(&text))),
        ("visible".to_owned(), uidb_var("visible", "bool", boolv(true))),
        (
            "enabled".to_owned(),
            uidb_var("enabled", "bool", boolv(!r.read_only)),
        ),
        (
            "tone_white".to_owned(),
            uidb_var("tone_white", "bool", boolv(true)),
        ),
    ]
    .into_iter()
    .chain(TONES.iter().map(|(t, _)| {
        let key = format!("tone_{t}");
        (key.clone(), uidb_var(&key, "bool", boolv(false)))
    }))
    .collect();
    (name.clone(), uidb_dict(&name, entries))
}

fn panel(page: MfdRowPage) -> Option<&'static str> {
    match page {
        MfdRowPage::PitSettings => Some("pit_settings_panel"),
        MfdRowPage::CarSettings => Some("car_settings_panel"),
        MfdRowPage::Addon => None,
    }
}

fn list_path(panel: &str) -> String {
    format!("{TEMPLATE}.{PANELS}.{panel}.{LIST}")
}

fn bind(n: &mut Node, key: &str, db: &str) -> Result<()> {
    let p = n.props_mut()?.at_mut(key)?.o_mut()?;
    match p.get_mut("dbentry").and_then(Node::as_val_mut) {
        Some(v) => v.set_str(db.to_owned()),
        None => p.set("dbentry", s(db)),
    }
    Ok(())
}

fn tone_labels(n: &mut Node, data: &str) -> Result<()> {
    let value = n.child("value")?.clone();
    n.child_mut("value")?
        .props_mut()?
        .set("visible", prop(boolv(true), Some(&format!("{data}.tone_white"))));
    let kids = n.slot_mut(CHILDREN)?;
    let at = kids
        .iter()
        .position(|c| c.is_node() && c.name() == "value")
        .map_or(kids.len(), |i| i + 1);
    for (k, (tone, colour)) in TONES.iter().enumerate() {
        let mut v = value.clone();
        rename(&mut v, &format!("value_{tone}"))?;
        let p = v.props_mut()?;
        p.set(
            "colourOverride",
            obj(vec![("value", Node::Val(Val::raw(*b"rgba", *colour)))]),
        );
        p.set(
            "visible",
            prop(boolv(false), Some(&format!("{data}.tone_{tone}"))),
        );
        kids.insert(at + k, v);
    }
    Ok(())
}

fn wire_input(n: &mut Node, path: &str, r: &PageRow) -> Result<()> {
    let input = format!("{path}.input");
    let events = n.child_mut("input")?.slot_mut(EVENTS)?;
    events.retain(|e| {
        let name = e.as_obj().and_then(|o| o.str_at("eventName").ok());
        !matches!(name, Some("navLeft" | "navRight"))
    });
    if !r.read_only {
        for (ev, right) in [("navLeft", false), ("navRight", true)] {
            events.push(event(
                ev,
                vec![raise_cmd(&input, ev, &command(r.slot, right), "")],
            ));
        }
    }
    Ok(())
}

fn row(stock: &Node, list: &str, r: &PageRow) -> Result<Node> {
    let name = r.name();
    let path = format!("{list}.{name}");
    let data = format!("#{}", data_path(r.slot));
    let mut n = stock.clone();
    rename_refs(&mut n, &format!("{}.{STOCK_ROW}", list_path(STOCK_PANEL)), &path);
    rename_refs(&mut n, &list_path(STOCK_PANEL), list);
    rename(&mut n, &name)?;
    bind(&mut n, "dataContext", &data)?;
    bind(&mut n, "enabled", &format!("{data}.enabled"))?;
    bind(&mut n, "visible", &format!("{data}.visible"))?;
    n.slot_mut(CHILDREN)?
        .retain(|c| !c.is_node() || !DROPPED.contains(&c.name()));
    literal_label(n.child_mut("name")?, &r.label)?;
    let value = n.child_mut("value")?;
    bind(value, "text", &format!("{data}.text"))?;
    value.props_mut()?.at_mut("text")?.o_mut()?.drop_key("isloctag");
    set_prop_value(value, "localise", Val::bool(false))?;
    tone_labels(&mut n, &data)?;
    wire_input(&mut n, &path, r)?;
    for c in n.slot_mut(COMPONENT)? {
        set_str(c.o_mut()?, "name", &name)?;
    }
    let mut paths = Vec::new();
    node_paths(&n, list, &mut paths);
    drop_signals_to_missing(&mut n, &format!("{path}."), &paths)?;
    fix_ids(&mut n, Some(list));
    Ok(n)
}

fn add_to_list(list: &mut Node, path: &str, stock: &Node, rows: &[&PageRow]) -> Result<()> {
    let mut added = 0u32;
    for r in rows {
        let has = |list: &Node| {
            list.slot(CHILDREN)
                .is_ok_and(|kids| kids.iter().any(|c| c.is_node() && c.name() == r.name()))
        };
        if has(list) {
            continue;
        }
        let n = row(stock, path, r)?;
        list.slot_mut(CHILDREN)?.push(n);
        added += 1;
    }
    if added > 0 {
        set_height(list, path, |h| h + added)?;
    }
    Ok(())
}

/// The MFD panels the launcher adds to the MFD's metadata: the ADDONS settings page when an addon
/// shows rows there, and the addon page when an addon has rows for it.
pub fn metadata_panels(settings_page: bool, rows: &[PageRow]) -> Vec<(&'static str, &'static str)> {
    let mut out = Vec::new();
    if settings_page {
        out.push((super::mfd::PANEL, super::mfd::ENABLED));
    }
    if rows.iter().any(|r| r.page == MfdRowPage::Addon) {
        out.push((PAGE_PANEL, PAGE_ENABLED));
    }
    out
}

fn set_height(list: &mut Node, path: &str, f: impl FnOnce(u32) -> u32) -> Result<()> {
    let height = list
        .props_mut()?
        .at_mut("viewHeight")?
        .o_mut()?
        .at_mut("value")?
        .v_mut()?;
    let h = height
        .as_u32()
        .ok_or_else(|| err(format!("{path}.viewHeight is not a number")))?;
    height.set_u32(f(h));
    Ok(())
}

fn page_panel(panels: &Node, title: &str, rows: &[&PageRow], stock_row: &Node) -> Result<Node> {
    let parent = format!("{TEMPLATE}.{PANELS}");
    let path = format!("{parent}.{PAGE_PANEL}");
    let mut panel = clone_node(panels.child(STOCK_PANEL)?, &parent, PAGE_PANEL)?;
    panel.props_mut()?.drop_key("allowVMBinding");
    let group = panel.child_mut(TITLE_GROUP)?;
    let p = group.props_mut()?;
    p.drop_key("dataContext");
    p.set("visible", prop(boolv(true), None));
    group
        .slot_mut(CHILDREN)?
        .retain(|c| !c.is_node() || c.name() == TITLE_LABEL);
    literal_label(group.child_mut(TITLE_LABEL)?, title)?;
    let list_at = format!("{path}.{LIST}");
    let list = panel.child_mut(LIST)?;
    list.slot_mut(CHILDREN)?
        .retain(|c| !c.is_node() || c.type_code() != "UILE");
    bind(list, "dataContext", PAGE_LIST)?;
    bind(list, "data", PAGE_LIST)?;
    list.props_mut()?.drop_key("selection");
    for r in rows {
        let n = row(stock_row, &list_at, r)?;
        list.slot_mut(CHILDREN)?.push(n);
    }
    set_height(list, &list_at, |_| rows.len().min(PAGE_HEIGHT) as u32)?;
    for c in panel.slot_mut(5)? {
        set_str(c.o_mut()?, "name", PAGE_PANEL)?;
    }
    let mut paths = Vec::new();
    node_paths(&panel, &parent, &mut paths);
    drop_signals_to_missing(&mut panel, &format!("{path}."), &paths)?;
    fix_ids(&mut panel, Some(&parent));
    Ok(panel)
}

/// Builds the addon page from the game's pit page when an addon has rows for it, then appends each
/// other row to its page's settings list, after the game's own rows, and grows the list's height by
/// the rows it adds. Rows already there are kept, so a second run changes nothing.
pub fn templates(data: &[u8], rows: &[PageRow]) -> Result<Vec<u8>> {
    edit(data, |p| {
        let panels = template_mut(root_obj(p)?.at_mut("Templates")?.a_mut()?, TEMPLATE)?.find_mut(PANELS)?;
        let stock = panels
            .child(STOCK_PANEL)?
            .clone()
            .find_mut(&format!("{LIST}.{STOCK_ROW}"))?
            .clone();
        let on_page: Vec<&PageRow> = rows.iter().filter(|r| r.page == MfdRowPage::Addon).collect();
        if !on_page.is_empty() && panels.child(PAGE_PANEL).is_err() {
            let title = on_page[0].page_title.clone().unwrap_or_default();
            let panel = page_panel(panels, &title, &on_page, &stock)?;
            panels.slot_mut(CHILDREN)?.push(panel);
        }
        for page in [MfdRowPage::PitSettings, MfdRowPage::CarSettings] {
            let on_page: Vec<&PageRow> = rows.iter().filter(|r| r.page == page).collect();
            let Some(name) = panel(page).filter(|_| !on_page.is_empty()) else {
                continue;
            };
            let list = panels.child_mut(name)?.find_mut(LIST)?;
            add_to_list(list, &list_path(name), &stock, &on_page)?;
        }
        Ok(())
    })
}

#[cfg(test)]
mod tests {
    use crate::addons::settings::SessionSettings;
    use crate::ui::page_rows;

    fn settings(addons: Vec<serde_json::Value>) -> SessionSettings {
        serde_json::from_value(serde_json::json!({
            "schema": 1, "profile": "p", "restart_command": "", "addons": addons
        }))
        .unwrap()
    }

    fn addon(id: &str, enabled: bool, rows: &[(&str, &str)], page: bool) -> serde_json::Value {
        let rows: Vec<_> = rows
            .iter()
            .map(|(r, p)| serde_json::json!({ "id": r, "page": p, "label": r.to_uppercase(), "values": ["A", "B"] }))
            .collect();
        let mut a = serde_json::json!({
            "id": id, "name": id, "version": "1.0.0", "enabled": enabled, "locked": false,
            "enable_commands": ["", ""], "mfd_rows": rows
        });
        if page {
            a["mfd_page"] = serde_json::json!({ "title": "RADIO" });
        }
        a
    }

    fn named(s: &SessionSettings) -> Vec<(String, String, usize)> {
        page_rows(s)
            .into_iter()
            .map(|r| (r.addon, r.id, r.slot))
            .collect()
    }

    fn row(a: &str, id: &str, slot: usize) -> (String, String, usize) {
        (a.into(), id.into(), slot)
    }

    #[test]
    fn rows_of_enabled_addons_take_slots_in_load_order_up_to_each_pages_capacity() {
        let pit = |n: usize| {
            (0..n)
                .map(|k| (format!("p{k}"), "pit_settings"))
                .collect::<Vec<_>>()
        };
        let five = pit(5);
        let five: Vec<(&str, &str)> = five.iter().map(|(a, b)| (a.as_str(), *b)).collect();
        let s = settings(vec![
            addon("a.off", false, &[("off", "pit_settings")], false),
            addon(
                "b.one",
                true,
                &[("serve", "pit_settings"), ("map", "car_settings")],
                false,
            ),
            addon("c.five", true, &five, false),
        ]);
        assert_eq!(
            named(&s),
            [
                row("b.one", "serve", 0),
                row("b.one", "map", 1),
                row("c.five", "p0", 2),
                row("c.five", "p1", 3),
                row("c.five", "p2", 4),
            ]
        );
        assert!(
            named(&settings(vec![addon(
                "a.off",
                false,
                &[("off", "pit_settings")],
                false
            )]))
            .is_empty()
        );
    }

    #[test]
    fn the_addon_page_belongs_to_the_first_enabled_addon_with_one() {
        let s = settings(vec![
            addon("a.off", false, &[("x", "addon")], true),
            addon(
                "b.radio",
                true,
                &[("gaps", "addon"), ("front", "pit_settings")],
                true,
            ),
            addon(
                "c.radio",
                true,
                &[("pace", "addon"), ("rear", "pit_settings")],
                true,
            ),
        ]);
        assert_eq!(
            named(&s),
            [
                row("b.radio", "gaps", 0),
                row("b.radio", "front", 1),
                row("c.radio", "rear", 2)
            ]
        );
    }
}

#[cfg(test)]
mod real {
    use swofty_formats::pkg::{Node, Pkg, Val};

    use super::*;
    use crate::ui::{catalog, check, mfd, mfd_templates};

    const PANELS_PATH: &str = "hud_mfd_dynamic.mfd.attacher";

    fn page_row(slot: usize, page: MfdRowPage, id: &str, values: &[&str], read_only: bool) -> PageRow {
        PageRow {
            addon: "a.mfd".into(),
            id: id.into(),
            page,
            label: id.to_uppercase(),
            values: values.iter().map(|v| (*v).to_owned()).collect(),
            default: 0,
            read_only,
            slot,
            page_title: (page == MfdRowPage::Addon).then(|| "RADIO".to_owned()),
        }
    }

    fn rows() -> Vec<PageRow> {
        vec![
            page_row(0, MfdRowPage::PitSettings, "front", &["-1", "0", "+1"], false),
            page_row(
                1,
                MfdRowPage::PitSettings,
                "traffic",
                &["LOW", "MEDIUM", "HIGH"],
                true,
            ),
            page_row(2, MfdRowPage::CarSettings, "engine map", &["1", "2", "3"], false),
        ]
    }

    fn node<'a>(root: &'a Node, path: &str) -> &'a Node {
        node_at(root, &find_path(root, path).unwrap()).unwrap()
    }

    fn strings(n: &Node, out: &mut Vec<String>) {
        match n {
            Node::Val(v) => out.extend(v.as_str().map(str::to_owned)),
            Node::Obj(o) => o.items.iter().for_each(|(_, v)| strings(v, out)),
            Node::Arr(a) => a.items.iter().for_each(|v| strings(v, out)),
            Node::Iar(_) => {}
        }
    }

    fn prop_str<'a>(n: &'a Node, key: &str, field: &str) -> Option<&'a str> {
        n.props().ok()?.get(key)?.as_obj()?.get(field)?.as_val()?.as_str()
    }

    fn kids(list: &Node) -> Vec<&str> {
        list.slot(CHILDREN)
            .unwrap()
            .iter()
            .filter(|c| c.is_node())
            .map(|c| c.name())
            .collect()
    }

    fn height(n: &Node) -> Option<u32> {
        n.props()
            .ok()?
            .get("viewHeight")?
            .as_obj()?
            .get("value")?
            .as_val()?
            .as_u32()
    }

    fn input_commands(n: &Node) -> Vec<(String, String)> {
        let input = n.child("input").unwrap();
        let mut out = Vec::new();
        for e in input.slot(EVENTS).unwrap() {
            let o = e.as_obj().unwrap();
            let ev = o.str_at("eventName").unwrap();
            if !matches!(ev, "navLeft" | "navRight") {
                continue;
            }
            for sig in o.get("signals").unwrap().as_arr().unwrap().items.iter() {
                let mut all = Vec::new();
                strings(sig, &mut all);
                assert!(all.iter().any(|x| x == "raise_command"), "{ev}: {all:?}");
                let name = all.iter().find(|x| x.starts_with("swofty_mfd_")).unwrap().clone();
                out.push((ev.to_owned(), name));
            }
        }
        out
    }

    fn passes_the_ui_checks(stock: &[u8], out: &[u8]) {
        let input = check::UiInput {
            resource: mfd::TEMPLATES,
            frag: "syst",
            data: out,
            stock: Some(stock),
        };
        let report = check::ui_edit(
            &input,
            &catalog::Scenes::default(),
            catalog::stock(),
            catalog::engine(),
        )
        .unwrap();
        let hard: Vec<String> = report.hard.iter().map(|h| h.to_string()).collect();
        assert!(hard.is_empty(), "{hard:#?}");
    }

    #[test]
    fn the_rows_follow_each_pages_own_rows_on_the_real_templates() {
        let Ok(path) = std::env::var("SWOFTY_HUD_TEMPLATES") else {
            return;
        };
        let stock = std::fs::read(path).unwrap();
        let rows = rows();
        let out = templates(&stock, &rows).unwrap();
        assert!(templates(&out, &rows).unwrap() == out, "not idempotent");
        let t = Pkg::parse(&out).unwrap();
        let stock_t = Pkg::parse(&stock).unwrap();
        let pit = node(
            &t.root,
            &format!("{PANELS_PATH}.pit_settings_panel.settings_list"),
        );
        assert_eq!(
            kids(pit),
            ["downforce", "repair", "tyres", "swofty_mfd_0", "swofty_mfd_1"]
        );
        assert_eq!(height(pit), Some(5));
        let car = node(
            &t.root,
            &format!("{PANELS_PATH}.car_settings_panel.settings_list"),
        );
        assert_eq!(
            kids(car),
            ["fuel_mix", "brake_bias", "differential", "ers", "swofty_mfd_2"]
        );
        assert_eq!(height(car), Some(5));
        let repair_path = format!("{PANELS_PATH}.pit_settings_panel.settings_list.repair");
        assert_eq!(
            canonical(node(&t.root, &repair_path)),
            canonical(node(&stock_t.root, &repair_path))
        );
        for r in &rows {
            let panel = panel(r.page).unwrap();
            let path = format!("{PANELS_PATH}.{panel}.settings_list.{}", r.name());
            let n = node(&t.root, &path);
            let data = format!("#ui_menu_data.swofty.mfd_r{}", r.slot);
            assert_eq!(prop_str(n, "dataContext", "dbentry"), Some(data.as_str()));
            assert_eq!(
                prop_str(n, "enabled", "dbentry"),
                Some(format!("{data}.enabled").as_str())
            );
            assert_eq!(
                prop_str(n, "visible", "dbentry"),
                Some(format!("{data}.visible").as_str())
            );
            let value = n.child("value").unwrap();
            assert_eq!(
                prop_str(value, "text", "dbentry"),
                Some(format!("{data}.text").as_str())
            );
            let localise = value.props().unwrap().get("localise").unwrap().as_obj().unwrap();
            assert_eq!(
                localise.get("value").unwrap().as_val().unwrap().value,
                Val::bool(false).value
            );
            assert_eq!(
                prop_str(value, "visible", "dbentry"),
                Some(format!("{data}.tone_white").as_str())
            );
            for (tone, colour) in TONES {
                let label = n.child(&format!("value_{tone}")).unwrap();
                assert_eq!(
                    prop_str(label, "text", "dbentry"),
                    Some(format!("{data}.text").as_str())
                );
                assert_eq!(
                    prop_str(label, "visible", "dbentry"),
                    Some(format!("{data}.tone_{tone}").as_str())
                );
                let tint = label.props().unwrap().get("colourOverride").unwrap();
                let tint = tint.as_obj().unwrap().get("value").unwrap().as_val().unwrap();
                assert_eq!(tint.value, Val::raw(*b"rgba", *colour).value);
            }
            let mut all = Vec::new();
            strings(n, &mut all);
            assert!(
                !all.iter().any(|s| s.contains("settings_list.repair")
                    || s.contains("[repair]")
                    || s.contains("current_repair")),
                "{:?}",
                all.iter().filter(|s| s.contains("repair")).collect::<Vec<_>>()
            );
            assert!(all.iter().any(|s| s.starts_with(&format!("{path}.input"))));
            for gone in DROPPED {
                assert!(n.child(gone).is_err(), "{gone}");
            }
            let component = &n.slot(COMPONENT).unwrap()[0];
            assert_eq!(component.as_obj().unwrap().str_at("name").unwrap(), r.name());
            let name = n.child("name").unwrap();
            let text = name.props().unwrap().get("text").unwrap().as_obj().unwrap();
            assert_eq!(text.str_at("value").unwrap(), r.label);
            assert!(text.get("dbentry").is_none());
            let localise = name.props().unwrap().get("localise").unwrap().as_obj().unwrap();
            assert_eq!(
                localise.get("value").unwrap().as_val().unwrap().value,
                Val::bool(false).value
            );
            let mut all = Vec::new();
            strings(n, &mut all);
            let elsewhere: Vec<&String> = all
                .iter()
                .filter(|x| {
                    x.contains(".settings_list") && !x.starts_with(&format!("{PANELS_PATH}.{panel}."))
                })
                .collect();
            assert!(elsewhere.is_empty(), "{elsewhere:?}");
            let commands = input_commands(n);
            match r.read_only {
                true => assert!(commands.is_empty(), "{commands:?}"),
                false => assert_eq!(
                    commands,
                    [
                        ("navLeft".to_owned(), command(r.slot, false)),
                        ("navRight".to_owned(), command(r.slot, true))
                    ]
                ),
            }
        }
        passes_the_ui_checks(&stock, &out);

        let page = [mfd::Row {
            label: "PIT LANE".into(),
            value: None,
        }];
        let both = mfd_templates(&stock, &page, &rows, false).unwrap();
        assert!(
            mfd_templates(&both, &page, &rows, false).unwrap() == both,
            "not idempotent"
        );
        let t = Pkg::parse(&both).unwrap();
        assert!(find_path(&t.root, &format!("{PANELS_PATH}.{}", mfd::PANEL)).is_ok());
        assert!(
            find_path(
                &t.root,
                &format!("{PANELS_PATH}.car_settings_panel.settings_list.swofty_mfd_2")
            )
            .is_ok()
        );
        passes_the_ui_checks(&stock, &both);
        assert!(mfd_templates(&stock, &page, &[], false).unwrap() == mfd::templates(&stock, &page).unwrap());
        assert!(mfd_templates(&stock, &[], &rows, false).unwrap() == out);
    }

    #[test]
    fn the_addon_page_is_the_pit_page_with_the_title_and_only_its_rows() {
        let Ok(path) = std::env::var("SWOFTY_HUD_TEMPLATES") else {
            return;
        };
        let stock = std::fs::read(path).unwrap();
        let mut rows = rows();
        rows.push(page_row(3, MfdRowPage::Addon, "gaps", &["OFF", "ON"], false));
        rows.push(page_row(4, MfdRowPage::Addon, "ask", &["SEND"], false));
        let out = templates(&stock, &rows).unwrap();
        assert!(templates(&out, &rows).unwrap() == out, "not idempotent");
        let t = Pkg::parse(&out).unwrap();
        let panel = node(&t.root, &format!("{PANELS_PATH}.{PAGE_PANEL}"));
        assert!(panel.props().unwrap().get("allowVMBinding").is_none());
        let title = node(
            &t.root,
            &format!("{PANELS_PATH}.{PAGE_PANEL}.{TITLE_GROUP}.{TITLE_LABEL}"),
        );
        assert_eq!(prop_str(title, "text", "value"), Some("RADIO"));
        let group = node(&t.root, &format!("{PANELS_PATH}.{PAGE_PANEL}.{TITLE_GROUP}"));
        assert_eq!(kids(group), [TITLE_LABEL]);
        let list = node(&t.root, &format!("{PANELS_PATH}.{PAGE_PANEL}.{LIST}"));
        assert_eq!(kids(list), ["swofty_mfd_3", "swofty_mfd_4"]);
        assert_eq!(prop_str(list, "data", "dbentry"), Some(PAGE_LIST));
        assert_eq!(prop_str(list, "dataContext", "dbentry"), Some(PAGE_LIST));
        assert!(list.props().unwrap().get("selection").is_none());
        assert_eq!(height(list), Some(2));
        let gaps = node(
            &t.root,
            &format!("{PANELS_PATH}.{PAGE_PANEL}.{LIST}.swofty_mfd_3"),
        );
        assert_eq!(
            input_commands(gaps),
            [
                ("navLeft".to_owned(), command(3, false)),
                ("navRight".to_owned(), command(3, true))
            ]
        );
        let pit = node(&t.root, &format!("{PANELS_PATH}.pit_settings_panel.{LIST}"));
        assert_eq!(
            kids(pit),
            ["downforce", "repair", "tyres", "swofty_mfd_0", "swofty_mfd_1"]
        );
        let mut all = Vec::new();
        strings(panel, &mut all);
        let back: Vec<&String> = all.iter().filter(|x| x.contains("pit_settings_panel")).collect();
        assert!(back.is_empty(), "{back:?}");
        passes_the_ui_checks(&stock, &out);
        let metadata = metadata_panels(false, &rows);
        assert_eq!(metadata, [(PAGE_PANEL, PAGE_ENABLED)]);
        assert!(metadata_panels(false, &rows[..3]).is_empty());
    }

    #[test]
    fn each_rows_data_starts_on_its_default_value() {
        let mut r = page_row(3, MfdRowPage::PitSettings, "front", &["-1", "0", "+1"], true);
        r.default = 1;
        let (name, entry) = state(&r);
        assert_eq!(name, "mfd_r3");
        let o = entry.as_obj().unwrap();
        assert_eq!(o.str_at("DBType").unwrap(), "Dictionary");
        let contents = o.get("Contents").unwrap().as_obj().unwrap();
        let value = |k: &str| {
            contents
                .get(k)
                .unwrap()
                .as_obj()
                .unwrap()
                .get("Value")
                .unwrap()
                .as_val()
                .unwrap()
                .clone()
        };
        assert_eq!(value("text").as_str(), Some("0"));
        assert_eq!(value("visible").value, Val::bool(true).value);
        assert_eq!(value("enabled").value, Val::bool(false).value);
        assert_eq!(value("tone_white").value, Val::bool(true).value);
        for (tone, _) in TONES {
            assert_eq!(value(&format!("tone_{tone}")).value, Val::bool(false).value);
        }
    }
}
