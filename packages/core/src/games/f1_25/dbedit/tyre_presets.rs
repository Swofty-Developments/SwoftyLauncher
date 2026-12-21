use swofty_formats::gvdb::Gvdb;
use swofty_formats::hash::fnv1a64;

const CONTAINER: &str = "tyres.allocation_tyre_presets";
const ROW: &str = "TyresPerSessionPreset";
const SESSIONS: [&str; 5] = ["Qualifying1", "Qualifying2", "Race", "Race2", "Race3"];
const SHOWN_SETS: u32 = 3;

/// A preset that handed out fewer sets than the softer one for a session.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ShortPreset {
    pub key: u64,
    /// `balanced`, `harder_monaco`.
    pub preset: String,
    pub session: &'static str,
    /// The softer preset's tyres, written in its place.
    pub softer: String,
}

impl ShortPreset {
    /// The warning naming `by`, the addon that wrote the preset.
    pub fn line(&self, by: &str) -> String {
        format!(
            "{by}: tyre allocation {}: {} hands out fewer sets than softer, which crashes the game; it uses softer's {}",
            self.preset, self.session, self.softer
        )
    }
}

fn sets(value: &str) -> u32 {
    value
        .split(',')
        .filter_map(|n| n.trim().parse::<u32>().ok())
        .fold(0, u32::saturating_add)
}

/// Gives each balanced and harder preset softer's tyres for a qualifying or race
/// session it hands out fewer sets for. The tyre allocation screen lays a session
/// out from the softer preset, up to three sets, and the game exits when the
/// preset it shows has no set for one of those places.
pub fn keep_tyre_presets(db: &mut Gvdb) -> Vec<ShortPreset> {
    let rows: Vec<(String, String)> = (0..db.instance_count(CONTAINER, ROW).unwrap_or(0))
        .filter_map(|i| {
            let row = format!("{CONTAINER}.{ROW}_{i}");
            let label = db.get_text(&format!("{row}._metadata_"))?;
            Some((label, row))
        })
        .collect();
    let mut out = Vec::new();
    for (label, softer) in &rows {
        let Some(family) = label.strip_prefix("softer") else {
            continue;
        };
        for other in ["balanced", "harder"] {
            let preset = format!("{other}{family}");
            let Some((_, row)) = rows.iter().find(|(l, _)| *l == preset) else {
                continue;
            };
            for session in SESSIONS {
                let path = format!("{row}.{session}");
                let (Some(want), Some(have)) =
                    (db.get_text(&format!("{softer}.{session}")), db.get_text(&path))
                else {
                    continue;
                };
                if sets(&have) >= sets(&want).min(SHOWN_SETS) {
                    continue;
                }
                if db.set(&path, want.as_str(), None).is_ok() {
                    out.push(ShortPreset {
                        key: fnv1a64(&path),
                        preset: preset.clone(),
                        session,
                        softer: want,
                    });
                }
            }
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use swofty_formats::gvdb::{Gvdb, Record};

    use crate::dbedit::Catalog;
    use crate::dbedit::package::{self, Package};
    use crate::dbedit::rows::tests::game;
    use crate::store::Store;
    use swofty_formats::hash::fnv1a64;

    const TABLE: &str = "tyres.allocation_tyre_presets";
    const FIELDS: [&str; 4] = ["Practice1", "Qualifying1", "Qualifying2", "Race"];

    fn presets() -> Gvdb {
        let rows = [
            ("softer", ["0,1,1,0,0", "2,0,0,0,0", "2,0,0,0,0", "0,1,1,0,0"]),
            ("balanced", ["1,0,1,0,0", "2,0,0,0,0", "1,1,0,0,0", "0,1,1,0,0"]),
        ];
        let mut r = vec![Record::new(
            &format!("{TABLE}._TyresPerSessionPreset_instancecount_"),
            0,
            rows.len().to_string(),
        )];
        for (i, (label, values)) in rows.into_iter().enumerate() {
            let row = format!("{TABLE}.TyresPerSessionPreset_{i}");
            r.push(Record::new(&format!("{row}._metadata_"), 4, label));
            for (field, value) in FIELDS.iter().zip(values) {
                r.push(Record::new(&format!("{row}.{field}"), 7, value));
            }
        }
        Gvdb::new(r)
    }

    #[test]
    fn a_preset_with_fewer_sets_than_softer_keeps_softers_tyres_for_that_session() {
        let root = std::env::temp_dir().join(format!("swofty-tyre-presets-{}", std::process::id()));
        std::fs::remove_dir_all(&root).ok();
        let s = Store::new(root.clone());
        let stock = presets();
        let cat = Catalog::load(&stock.to_bytes()).unwrap();
        let balanced = |field: &str| format!("{TABLE}.TyresPerSessionPreset_1.{field}");
        let mut p = Package::create(&s, "test").unwrap();
        for (field, value) in FIELDS
            .iter()
            .zip(["0,0,0,0,0", "1,0,0,0,0", "0,0,0,0,0", "0,0,6,0,0"])
        {
            p.edits.set(&cat, fnv1a64(balanced(field)), value).unwrap();
        }
        p.save(&s, &cat).unwrap();
        let game = game(&s, &stock);
        let out = root.join("game.zip");
        let done = package::export_game_files(&s, &game, &[p.id.clone()], &out).unwrap();
        let mut z = zip::ZipArchive::new(std::fs::File::open(&out).unwrap()).unwrap();
        let mut bytes = Vec::new();
        std::io::Read::read_to_end(&mut z.by_name(crate::build::GVDB).unwrap(), &mut bytes).unwrap();
        let db = Gvdb::parse(&bytes).unwrap();
        let got: Vec<_> = FIELDS
            .iter()
            .map(|f| db.get_text(&balanced(f)).unwrap())
            .collect();
        assert_eq!(got, ["0,0,0,0,0", "2,0,0,0,0", "2,0,0,0,0", "0,0,6,0,0"]);
        assert_eq!(
            done.warnings,
            [
                "test: tyre allocation balanced: Qualifying1 hands out fewer sets than softer, which crashes the game; it uses softer's 2,0,0,0,0",
                "test: tyre allocation balanced: Qualifying2 hands out fewer sets than softer, which crashes the game; it uses softer's 2,0,0,0,0",
            ]
        );
        std::fs::remove_dir_all(&root).ok();
    }
}
