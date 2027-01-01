//! Cars that name an engine no row has. The game reads the engine row of every available car at start-up without
//! checking that it found one (`Sess_Load_VehicleAiConfig`, `0x1425043e0`); the core's car engine guard gives such a
//! car a stock engine instead, and the player is told which car and which engine.

use std::collections::{BTreeMap, BTreeSet, HashSet};

use swofty_formats::gvdb::Gvdb;

const ENGINES: (&str, &str) = ("entrants.engines", "engine");
const CARS: (&str, &str) = ("entrants.vehicles", "vehicle");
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

/// What gets `engine` back: the name of an addon that adds it and is off, else the engine itself, which an addon that
/// is on leaves out by its settings. `None` when no installed addon is on record for it.
pub fn turn_on(
    engine: &str,
    owners: &BTreeMap<String, BTreeSet<String>>,
    on: &[String],
    installed: &dyn Fn(&str) -> bool,
    name: &dyn Fn(&str) -> String,
) -> Option<String> {
    let adds: Vec<&String> = owners.get(engine)?.iter().filter(|id| installed(id)).collect();
    match adds.iter().find(|id| !on.contains(id)) {
        Some(off) => Some(name(off)),
        None => (!adds.is_empty()).then(|| engine.to_owned()),
    }
}

/// The build warning for one car.
pub fn line(car: &str, addon: Option<&str>, engine: &str, turn_on: Option<&str>) -> String {
    let by = addon.map(|a| format!(" ({a})")).unwrap_or_default();
    let on = turn_on
        .map(|x| format!(" Turn on {x} to get it back."))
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
    fn the_player_turns_on_the_addon_that_is_off_else_the_engine() {
        let owners = BTreeMap::from([("mes_toyota".to_owned(), BTreeSet::from(["mes".to_owned()]))]);
        let name = |id: &str| id.to_uppercase();
        let installed = |id: &str| id == "mes";
        let on = vec!["mes".to_owned()];
        assert_eq!(
            turn_on("mes_toyota", &owners, &[], &installed, &name).as_deref(),
            Some("MES")
        );
        assert_eq!(
            turn_on("mes_toyota", &owners, &on, &installed, &name).as_deref(),
            Some("mes_toyota")
        );
        assert_eq!(turn_on("mes_toyota", &owners, &on, &|_| false, &name), None);
        assert_eq!(turn_on("other", &owners, &on, &installed, &name), None);
    }

    #[test]
    fn the_line_leaves_out_what_is_not_known() {
        assert_eq!(
            line("car", Some("Suppliers"), "mes_toyota", Some("Toyota")),
            "car (Suppliers) needs the mes_toyota engine, which is missing. Turn on Toyota to get it back. Until then \
             the car runs with a standard engine, and engine upgrades in a career may be affected."
        );
        assert!(!line("car", None, "x", None).contains("Turn on"));
    }
}
