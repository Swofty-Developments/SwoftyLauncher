//! Cars that name an engine no row has. The game reads the engine row of every available car at start-up without
//! checking that it found one (`Sess_Load_VehicleAiConfig`, `0x1425043e0`); the core's car engine guard gives such a
//! car a stock engine instead, and the player is told which car and which engine.

use std::collections::{BTreeMap, BTreeSet, HashSet};
use std::path::{Path, PathBuf};

use serde::Deserialize;
use swofty_formats::gvdb::Gvdb;

const ENGINES: (&str, &str) = ("entrants.engines", "engine");
const CARS: (&str, &str) = ("entrants.vehicles", "vehicle");
const ENTRANTS: (&str, &str) = ("entrants.entrants", "entrant");
const TEAMS: (&str, &str) = ("entrants.teams", "team");
const MAX_ROWS: usize = 4096;

/// The tables as `row-ids.json` names them.
pub const ENGINE_ROWS: &str = "entrants.engines.engine";
pub const CAR_ROWS: &str = "entrants.vehicles.vehicle";

/// An available car whose engine has no row.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Missing {
    pub car: String,
    /// The path of the field that names the engine.
    pub path: String,
    pub engine: String,
}

fn rows(db: &Gvdb, (table, row): (&str, &str)) -> impl Iterator<Item = String> {
    (0..db.instance_count(table, row).unwrap_or(0).min(MAX_ROWS)).map(move |i| format!("{table}.{row}_{i}"))
}

fn all(db: &Gvdb) -> Vec<Missing> {
    let engines: HashSet<String> = rows(db, ENGINES)
        .filter_map(|row| db.get_text(&format!("{row}._metadata_")))
        .collect();
    if engines.is_empty() {
        return Vec::new();
    }
    rows(db, CARS)
        .filter(|row| {
            db.get_text(&format!("{row}.available"))
                .is_none_or(|v| !v.eq_ignore_ascii_case("false"))
        })
        .filter_map(|row| {
            let path = format!("{row}.engine");
            let engine = db.get_text(&path).unwrap_or_default();
            if engines.contains(&engine) {
                return None;
            }
            let car = db.get_text(&format!("{row}._metadata_")).unwrap_or(row);
            Some(Missing { car, path, engine })
        })
        .collect()
}

/// The cars of the finished database `db` that name a missing engine, without the ones the game's own database
/// `stock` already has.
pub fn missing(db: &Gvdb, stock: &Gvdb) -> Vec<Missing> {
    let mut found = all(db);
    if !found.is_empty() {
        let had: BTreeSet<(String, String)> = all(stock).into_iter().map(|m| (m.car, m.engine)).collect();
        found.retain(|m| !had.contains(&(m.car.clone(), m.engine.clone())));
    }
    found
}

/// The installed addons that add `engine`: the ones `row-ids.json` has on record, else the ones whose list of
/// engines holds it.
pub fn providers(
    engine: &str,
    owners: &BTreeMap<String, BTreeSet<String>>,
    installed: &BTreeMap<String, PathBuf>,
) -> Vec<String> {
    let kept: Vec<String> = owners
        .get(engine)
        .into_iter()
        .flatten()
        .filter(|id| installed.contains_key(*id))
        .cloned()
        .collect();
    if !kept.is_empty() {
        return kept;
    }
    installed
        .iter()
        .filter(|(_, dir)| listed_name(dir, engine).is_some())
        .map(|(id, _)| id.clone())
        .collect()
}

#[derive(Deserialize)]
struct Presets {
    #[serde(default)]
    presets: Vec<Preset>,
}

#[derive(Deserialize)]
struct Preset {
    id: String,
    #[serde(default)]
    names: Vec<String>,
}

/// The name the addon in `dir` shows the switch for `engine` under: an engine supplier addon lists its engines in
/// `presets.json`, and a row's label ends in the preset's id, with `_2026` for that season's row.
pub fn listed_name(dir: &Path, engine: &str) -> Option<String> {
    let file: Presets = crate::read_json(&dir.join("presets.json")).ok()?;
    let label = engine.strip_suffix("_2026").unwrap_or(engine);
    let preset = file
        .presets
        .into_iter()
        .filter(|p| {
            label
                .strip_suffix(p.id.as_str())
                .is_some_and(|rest| rest.ends_with('_'))
        })
        .max_by_key(|p| p.id.len())?;
    preset.names.into_iter().min_by_key(String::len)
}

/// The name of the team that enters `car` in the finished database, when `english` has it.
pub fn team_name(db: &Gvdb, car: &str, english: &dyn Fn(&str) -> Option<String>) -> Option<String> {
    let team = rows(db, ENTRANTS)
        .filter(|row| db.get_text(&format!("{row}.vehicle")).is_some_and(|v| v == car))
        .find_map(|row| db.get_text(&format!("{row}.team")).filter(|t| !t.is_empty()))?;
    let row = rows(db, TEAMS).find(|row| {
        db.get_text(&format!("{row}._metadata_"))
            .is_some_and(|label| label == team)
    })?;
    english(&db.get_text(&format!("{row}.display_name"))?).filter(|name| !name.trim().is_empty())
}

/// The build warning for one car.
pub fn line(car: &str, addon: Option<&str>, engine: &str, provider: Option<&str>) -> String {
    let by = addon.map(|a| format!(" ({a})")).unwrap_or_default();
    let on = provider
        .map(|x| format!(" Check {x} to get it back."))
        .unwrap_or_default();
    format!(
        "{car}{by} needs the {engine} engine, which is missing.{on} Until then the car runs with a standard engine, \
         and engine upgrades in a career may be affected."
    )
}

#[cfg(test)]
mod tests {
    use super::*;
    use swofty_formats::gvdb::Record;

    fn db(engines: &[&str], cars: &[(&str, &str, &str)]) -> Gvdb {
        let mut r = Vec::new();
        let mut put = |path: String, value: &str| r.push(Record::new(&path, 4, value));
        put(
            "entrants.engines._engine_instancecount_".into(),
            &engines.len().to_string(),
        );
        for (i, label) in engines.iter().enumerate() {
            put(format!("entrants.engines.engine_{i}._metadata_"), label);
        }
        put(
            "entrants.vehicles._vehicle_instancecount_".into(),
            &cars.len().to_string(),
        );
        for (i, (label, engine, available)) in cars.iter().enumerate() {
            let row = format!("entrants.vehicles.vehicle_{i}");
            put(format!("{row}._metadata_"), label);
            put(format!("{row}.engine"), engine);
            put(format!("{row}.available"), available);
        }
        Gvdb::new(r)
    }

    #[test]
    fn an_available_car_without_its_engine_is_found() {
        let stock = db(
            &["Ferrari"],
            &[("ferrari", "Ferrari", "True"), ("old", "gone", "True")],
        );
        let built = db(
            &["Ferrari"],
            &[
                ("ferrari", "Ferrari", "True"),
                ("old", "gone", "True"),
                ("myteam_mes_toyota", "mes_toyota", "True"),
                ("spare", "mes_bmw", "False"),
            ],
        );
        let found = missing(&built, &stock);
        assert_eq!(found.len(), 1);
        assert_eq!(
            (
                found[0].car.as_str(),
                found[0].engine.as_str(),
                found[0].path.as_str()
            ),
            (
                "myteam_mes_toyota",
                "mes_toyota",
                "entrants.vehicles.vehicle_2.engine"
            )
        );
        assert!(missing(&stock, &stock).is_empty());
    }

    #[test]
    fn an_engine_is_named_as_the_addon_lists_it() {
        let dir = std::env::temp_dir().join(format!("swofty-missing-engines-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(
            dir.join("presets.json"),
            r#"{"presets":[{"id":"toyota","names":["Toyota Racing","Toyota"]},{"id":"martin","names":["Martin"]},
                {"id":"aston_martin","names":["Aston Martin"]}]}"#,
        )
        .unwrap();
        assert_eq!(listed_name(&dir, "mes_toyota_2026").as_deref(), Some("Toyota"));
        assert_eq!(
            listed_name(&dir, "mes_aston_martin").as_deref(),
            Some("Aston Martin")
        );
        assert_eq!(listed_name(&dir, "mes_bmw"), None);
        assert_eq!(listed_name(&dir, "toyota"), None);
        let installed = BTreeMap::from([("mes".to_owned(), dir.clone())]);
        assert_eq!(providers("mes_toyota", &BTreeMap::new(), &installed), ["mes"]);
        assert!(providers("mes_bmw", &BTreeMap::new(), &installed).is_empty());
        let owners = BTreeMap::from([("mes_bmw".to_owned(), BTreeSet::from(["mes".to_owned()]))]);
        assert_eq!(providers("mes_bmw", &owners, &installed), ["mes"]);
        assert!(providers("mes_bmw", &owners, &BTreeMap::new()).is_empty());
        std::fs::remove_dir_all(&dir).ok();
    }

    #[test]
    fn a_car_is_named_after_its_team() {
        let mut r = Vec::new();
        let mut put = |path: &str, value: &str| r.push(Record::new(path, 4, value));
        put("entrants.entrants._entrant_instancecount_", "1");
        put("entrants.entrants.entrant_0.vehicle", "williams_26");
        put("entrants.entrants.entrant_0.team", "williams");
        put("entrants.teams._team_instancecount_", "1");
        put("entrants.teams.team_0._metadata_", "williams");
        put("entrants.teams.team_0.display_name", "lng_williams");
        let db = Gvdb::new(r);
        let english = |key: &str| (key == "lng_williams").then(|| "Williams".to_owned());
        assert_eq!(
            team_name(&db, "williams_26", &english).as_deref(),
            Some("Williams")
        );
        assert_eq!(team_name(&db, "myteam_mes_toyota", &english), None);
        assert_eq!(team_name(&db, "williams_26", &|_| None), None);
    }

    #[test]
    fn the_line_leaves_out_what_is_not_known() {
        assert_eq!(
            line("car", Some("Suppliers"), "mes_toyota", Some("Suppliers")),
            "car (Suppliers) needs the mes_toyota engine, which is missing. Check Suppliers to get it back. Until then \\
             the car runs with a standard engine, and engine upgrades in a career may be affected."
        );
        assert!(!line("car", None, "x", None).contains("Check"));
    }
}
