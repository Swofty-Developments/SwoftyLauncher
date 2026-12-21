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
            p.edits.set(&cat, fnv1a64(&balanced(field)), value).unwrap();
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
