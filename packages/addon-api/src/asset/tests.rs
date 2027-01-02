use super::*;
use crate::ops::{CarFinish, CarOp, CarSlot, PkgEdit, writable};

const DESIGN: &str = r#"{
      "schema_version": 1,
      "ops": [
        { "op": "erp.put-resource", "erp": "2025_asset_groups/f1_2026_vehicle_package/teams/toro_rosso/wep/toro_rosso.erp",
          "resource": "eaid://f1_2026_vehicle_package/teams/toro_rosso/wep/toro_rosso.wep", "source": "erp/car.erp" },
        { "op": "db.set", "select": "entrants.teams.team[_metadata_=toro_rosso_26]", "field": "display_name_code", "value": "AT" },
        { "op": "lang.set", "language": "*", "key": "lng_team_tor_hashtag", "value": "AlphaTauri" },
        { "op": "file.put", "source": "files/sponsor.dds", "target": "livery_package_shared/sponsor.dds" },
        { "op": "group.register", "group": "toro_rosso", "erps": ["a.erp"] },
        { "op": "lang.table", "language": "eng", "source": { "root": "data", "path": "lang/eng.lng" } },
        { "op": "db.put-record", "key": "0x0123456789abcdef", "type": 4, "value": "4154" },
        { "op": "db.remove-record", "key": "entrants.teams.team_0.stat_id" },
        { "op": "warn", "message": "hi" }
      ]
    }"#;

#[test]
fn parses_and_writes_the_design_example() {
    let doc: Value = serde_json::from_str(DESIGN).unwrap();
    let file = OpFile::from_value(doc.clone(), FileKind::Assets).unwrap();
    assert_eq!(file.ops.len(), 9);
    assert!(matches!(
        &file.ops[0],
        AssetOp::Erp(ErpOp::PutResource { source, rename: None, .. }) if *source == Source::addon("erp/car.erp")
    ));
    assert!(matches!(
        &file.ops[5],
        AssetOp::Lang(LangOp::Table {
            source: Source { root: Root::Data, .. },
            ..
        })
    ));
    let again = OpFile::from_value(serde_json::to_value(&file).unwrap(), FileKind::Assets).unwrap();
    assert_eq!(again, file);
    assert_eq!(serde_json::to_value(&file.ops[3]).unwrap(), doc["ops"][3]);
    let kinds: Vec<Option<Kind>> = file.ops.iter().map(AssetOp::kind).collect();
    assert_eq!(
        kinds[..4],
        [
            Some(Kind::Erp),
            Some(Kind::Db),
            Some(Kind::Lang),
            Some(Kind::File)
        ]
    );
    assert_eq!(kinds[8], None);
    let sources: Vec<&str> = file
        .ops
        .iter()
        .flat_map(AssetOp::sources)
        .map(|s| s.path.as_str())
        .collect();
    assert_eq!(sources, ["erp/car.erp", "files/sponsor.dds", "lang/eng.lng"]);
}

#[test]
fn item_show_round_trips() {
    let doc: Value = serde_json::from_str(
            r#"{ "op": "item.show", "id": "ts.sauber", "name": "Sauber 2026", "author": "Team Simplified", "version": "1.2.0" }"#,
        )
        .unwrap();
    let op = AssetOp::deserialize(doc.clone()).unwrap();
    assert!(matches!(
        &op,
        AssetOp::Item(ItemOp::Show { id, name, author, version, description })
            if id == "ts.sauber" && name == "Sauber 2026" && author == "Team Simplified"
                && version == "1.2.0" && description.is_empty()
    ));
    assert_eq!(op.kind(), None);
    assert!(op.sources().is_empty());
    assert_eq!(serde_json::to_value(&op).unwrap(), doc);
}

#[test]
fn merge_slices_and_lang_default_round_trip() {
    let doc: Value = serde_json::from_str(
        r#"[{ "op": "erp.merge-slices", "erp": "2025_asset_groups/vfx_package/common.erp",
                  "resource": "eaid://ui_package/a.texarray.image", "source": "logos/ui_textures.erp" },
                { "op": "lang.default", "language": "eng", "key": "lng_a", "value": "A" }]"#,
    )
    .unwrap();
    let ops: Vec<AssetOp> = serde_json::from_value(doc.clone()).unwrap();
    assert!(matches!(
        &ops[0],
        AssetOp::Erp(ErpOp::MergeSlices { erp, source, .. })
            if erp == "2025_asset_groups/vfx_package/common.erp" && *source == Source::addon("logos/ui_textures.erp")
    ));
    assert_eq!(ops[0].sources(), [&Source::addon("logos/ui_textures.erp")]);
    assert_eq!(
        ops[1],
        AssetOp::Lang(LangOp::Default {
            language: "eng".into(),
            key: "lng_a".into(),
            value: "A".into()
        })
    );
    assert_eq!(ops[1].kind(), Some(Kind::Lang));
    assert_eq!(serde_json::to_value(&ops).unwrap(), doc);
    let erp: Value = serde_json::from_str(
            r#"{"schema_version":1,"ops":[{"op":"merge-slices","erp":"a.erp","resource":"r","source":"s.erp","fragment":1}]}"#,
        )
        .unwrap();
    assert!(OpFile::from_value(erp, FileKind::Erp).is_err());
}

#[test]
fn prefixes_legacy_files() {
    let erp: Value = serde_json::from_str(
        r#"{"schema_version":1,"foreach":"x","ops":[
            {"op":"patch-pkg","erp":"a.erp","resource":"r","edits":[{"op":"set-value","path":"a","value":1}]},
            {"op":"warn","message":"m"}]}"#,
    )
    .unwrap();
    let file = OpFile::from_value(erp, FileKind::Erp).unwrap();
    let AssetOp::Erp(ErpOp::PatchPkg { edits, .. }) = &file.ops[0] else {
        panic!("{:?}", file.ops[0]);
    };
    assert!(matches!(edits[0], PkgEdit::SetValue { .. }));
    assert_eq!(file.ops[1], AssetOp::Warn { message: "m".into() });
    let db: Value = serde_json::from_str(
        r#"{"schema_version":1,"fields":{"t.r":["a"]},"ops":[{"op":"remove-row","select":"t.r_0"}]}"#,
    )
    .unwrap();
    let file = OpFile::from_value(db.clone(), FileKind::Database).unwrap();
    assert_eq!(file.fields["t.r"], ["a"]);
    assert!(matches!(file.ops[0], AssetOp::Db(DbOp::RemoveRow { .. })));
    assert!(OpFile::from_value(db, FileKind::Assets).is_err());
}

#[test]
fn rejects_unknown_ops_and_fields() {
    for bad in [
        r#"{"op":"erp.warn","message":"m"}"#,
        r#"{"op":"set","select":"a","field":"b","value":"c"}"#,
        r#"{"op":"tex.put"}"#,
        r#"{"op":"file.put","source":"a","target":"b","extra":1}"#,
        r#"{"op":"lang.table","language":"eng","source":{"root":"game","path":"a"}}"#,
        r#"{"message":"m"}"#,
    ] {
        assert!(serde_json::from_str::<AssetOp>(bad).is_err(), "{bad}");
    }
}

#[test]
fn resolves_sources_inside_their_root() {
    let dir = Path::new("/addon");
    assert_eq!(
        Source::addon("erp/a.erp").resolve(dir).unwrap(),
        Path::new("/addon/erp/a.erp")
    );
    assert!(Source::addon("../a.erp").resolve(dir).is_err());
    assert!(Source::addon("/a.erp").resolve(dir).is_err());
}

const CAR: &str = "2025_asset_groups/f1_2025_vehicle_package/teams/mclaren/wep/mclaren.erp";

fn car_op(json: &str) -> std::result::Result<AssetOp, serde_json::Error> {
    serde_json::from_str(json)
}

#[test]
fn car_ops_parse_with_their_defaults_and_round_trip() {
    let part = car_op(&format!(
        r#"{{"op":"car.part","car":"{CAR}","slot":"rear-wing","from":{{"archive":"{CAR}"}}}}"#
    ))
    .unwrap();
    let AssetOp::Car(CarOp::Part {
        slot,
        offset,
        scale,
        rotate,
        finish,
        from,
        ..
    }) = &part
    else {
        panic!("not a car part: {part:?}");
    };
    assert_eq!(*slot, CarSlot::RearWing);
    assert_eq!((*offset, *scale, *rotate), ([0.0; 3], [1.0; 3], [0.0; 3]));
    assert_eq!(*finish, CarFinish::Livery);
    assert_eq!(from.archive.as_deref(), Some(CAR));

    let texture = car_op(&format!(
        r#"{{"op":"car.texture","car":"{CAR}","area":"livery","resource":"liv.gfxsurface","source":"tex/liv.erp"}}"#
    ))
    .unwrap();
    let remove = car_op(&format!(r#"{{"op":"car.remove","car":"{CAR}","slot":"halo"}}"#)).unwrap();
    let part_from_source = car_op(&format!(
        r#"{{"op":"car.part","car":"{CAR}","slot":"nose","from":{{"source":"cars/mc.erp"}},"finish":"carbon","offset":[0.1,0,0]}}"#
    ))
    .unwrap();

    let paint = car_op(&format!(
        r#"{{"op":"car.paint","car":"{CAR}","layout":{{"root":"data","path":"p/layout.bin"}},"colour":"p/colour.png"}}"#
    ))
    .unwrap();

    let shape = car_op(&format!(
        r#"{{"op":"car.shape","car":"{CAR}","recipe":{{"root":"data","path":"shape/recipe.json"}}}}"#
    ))
    .unwrap();
    assert!(shape.refusal().is_none());
    let model = car_op(&format!(
        r#"{{"op":"car.model","car":"{CAR}","slot":"camera-wing","model":{{"root":"data","path":"model/model-camera-wing.bin"}}}}"#
    ))
    .unwrap();
    assert!(model.refusal().is_none());
    let wheel = car_op(&format!(
        r#"{{"op":"car.model","car":"{CAR}","slot":"steering-wheel","model":"m.bin"}}"#
    ))
    .unwrap();
    assert!(wheel.refusal().unwrap().contains("car.wheel"));
    for op in [part, texture, remove, part_from_source, paint, shape, model] {
        let json = serde_json::to_value(&op).unwrap();
        assert!(json["op"].as_str().unwrap().starts_with("car."), "{json}");
        let back: AssetOp = serde_json::from_value(json).unwrap();
        assert_eq!(back, op);
    }
}

#[test]
fn car_ops_reject_unknown_slots_and_fields() {
    assert!(
        car_op(&format!(
            r#"{{"op":"car.remove","car":"{CAR}","slot":"spoiler"}}"#
        ))
        .is_err()
    );
    assert!(
        car_op(&format!(
            r#"{{"op":"car.remove","car":"{CAR}","slot":"halo","extra":1}}"#
        ))
        .is_err()
    );
    assert!(
        car_op(&format!(
            r#"{{"op":"car.part","car":"{CAR}","slot":"nose","from":{{"archive":"a","x":1}}}}"#
        ))
        .is_err()
    );
}

#[test]
fn car_ops_refuse_a_car_path_that_is_not_a_car_archive() {
    let not_car = car_op(r#"{"op":"car.remove","car":"2025_asset_groups/f1_2025_vehicle_package/layers/hud.erp","slot":"halo"}"#)
        .unwrap();
    assert!(not_car.refusal().unwrap().contains("is not a car archive"));
    let ok = car_op(&format!(r#"{{"op":"car.remove","car":"{CAR}","slot":"halo"}}"#)).unwrap();
    assert_eq!(ok.refusal(), None);
}

#[test]
fn car_part_needs_exactly_one_source() {
    let both = car_op(&format!(
        r#"{{"op":"car.part","car":"{CAR}","slot":"nose","from":{{"archive":"{CAR}","source":"a.erp"}}}}"#
    ))
    .unwrap();
    assert!(both.refusal().unwrap().contains("exactly one"));
    let neither = car_op(&format!(
        r#"{{"op":"car.part","car":"{CAR}","slot":"nose","from":{{}}}}"#
    ))
    .unwrap();
    assert!(neither.refusal().unwrap().contains("exactly one"));
    let other_car = car_op(&format!(
        r#"{{"op":"car.part","car":"{CAR}","slot":"nose","from":{{"archive":"2025_asset_groups/x/y.erp"}}}}"#
    ))
    .unwrap();
    assert!(other_car.refusal().unwrap().contains("is not a car archive"));
}

#[test]
fn car_ops_name_their_sources_and_game_archives() {
    let AssetOp::Car(op) = car_op(&format!(
        r#"{{"op":"car.part","car":"{CAR}","slot":"nose","from":{{"source":"cars/mc.erp"}}}}"#
    ))
    .unwrap() else {
        panic!("not a car op");
    };
    assert_eq!(op.sources(), vec![&Source::addon("cars/mc.erp")]);
    assert!(op.archives().is_empty());
    let AssetOp::Car(op) = car_op(&format!(
        r#"{{"op":"car.part","car":"{CAR}","slot":"nose","from":{{"archive":"{CAR}"}}}}"#
    ))
    .unwrap() else {
        panic!("not a car op");
    };
    assert!(op.sources().is_empty());
    assert_eq!(op.archives(), vec![CAR]);
}

#[test]
fn the_writable_kinds_leave_out_the_handling_files() {
    assert!(writable("GfxMeshRes") && writable("GfxSRVResource") && writable("GfxMatBindRes"));
    assert!(!writable("VTF"));
    assert!(!writable("GfxSomethingElse"));
}

#[test]
fn only_a_wep_archive_of_a_team_is_a_car_archive() {
    use crate::ops::is_car_archive;
    let base = "2025_asset_groups/f1_2025_vehicle_package/teams";
    assert!(is_car_archive(&format!("{base}/mclaren/wep/mclaren.erp")));
    assert!(is_car_archive(&format!("{base}/MCLAREN/WEP/McLaren.ERP")));
    assert!(is_car_archive(&format!("{base}/common_fom.erp")));
    assert!(is_car_archive(&format!("{base}/COMMON_FOM.erp")));
    assert!(!is_car_archive(&format!("{base}/common.erp")));
    assert!(!is_car_archive(&format!("{base}/../common_fom.erp")));
    assert!(!is_car_archive(
        "2025_asset_groups/f1_2025_vehicle_package/common_fom.erp"
    ));
    assert!(!is_car_archive(&format!("{base}/mclaren/common_fom.erp")));
    assert!(crate::ops::is_fom_copy_archive(&format!("{base}/common.erp")));
    assert!(crate::ops::is_fom_copy_archive(&format!("{base}/COMMON.erp")));
    assert!(!crate::ops::is_fom_copy_archive(&format!(
        "{base}/common_fom.erp"
    )));
    assert!(!crate::ops::is_fom_copy_archive(&format!(
        "{base}/mclaren/wep/common.erp"
    )));
    assert!(!is_car_archive(&format!("{base}/tyrecompounds/tyre.erp")));
    assert!(!is_car_archive(&format!("{base}/mclaren/wep/../../common.erp")));
    assert!(!is_car_archive(&format!("{base}/mclaren/../wep/mclaren.erp")));
    assert!(!is_car_archive(&format!("{base}/mclaren/wep/mclaren.erp/..")));
    assert!(!is_car_archive(&format!("{base}/mclaren/other/mclaren.erp")));
}

#[test]
fn parses_car_display_without_a_car_and_writes_it_back() {
    let doc: Value = serde_json::from_str(
        r#"{"schema_version":1,"ops":[{"op":"car.display","layout":"display/layout.json","picture":{"root":"addon","path":"display/picture.png"}},{"op":"car.display","layout":"display/bare.json"}]}"#,
    )
    .unwrap();
    let file = OpFile::from_value(doc, FileKind::Assets).unwrap();
    let AssetOp::Display(crate::ops::DisplayOp::Display { layout, picture, .. }) = &file.ops[0] else {
        panic!("not a display op: {:?}", file.ops[0]);
    };
    assert_eq!(*layout, Source::addon("display/layout.json"));
    assert_eq!(picture.as_ref(), Some(&Source::addon("display/picture.png")));
    assert_eq!(
        file.ops[0].sources(),
        [
            &Source::addon("display/layout.json"),
            &Source::addon("display/picture.png")
        ]
    );
    assert_eq!(file.ops[1].sources(), [&Source::addon("display/bare.json")]);
    let written = serde_json::to_value(&file.ops[0]).unwrap();
    assert_eq!(written["op"], "car.display");
    assert_eq!(serde_json::from_value::<AssetOp>(written).unwrap(), file.ops[0]);
    assert!(file.ops[0].refusal().is_none());
    assert!(file.ops[0].kind().is_none());
}

#[test]
fn parses_car_display_with_pictures_for_a_version_two_layout() {
    let doc: Value = serde_json::from_str(
        r#"{"schema_version":1,"ops":[{"op":"car.display","layout":"display/layout.json","pictures":{"display-0.png":{"root":"addon","path":"display/display-0.png"},"display-1.png":{"root":"addon","path":"display/display-1.png"}}}]}"#,
    )
    .unwrap();
    let file = OpFile::from_value(doc, FileKind::Assets).unwrap();
    let AssetOp::Display(op) = &file.ops[0] else {
        panic!("not a display op: {:?}", file.ops[0]);
    };
    assert!(op.takes_pictures());
    assert_eq!(
        file.ops[0].sources(),
        [
            &Source::addon("display/layout.json"),
            &Source::addon("display/display-0.png"),
            &Source::addon("display/display-1.png")
        ]
    );
    let written = serde_json::to_value(&file.ops[0]).unwrap();
    assert_eq!(serde_json::from_value::<AssetOp>(written).unwrap(), file.ops[0]);
}

#[test]
fn car_display_refuses_unknown_keys() {
    let bad = serde_json::from_str::<AssetOp>(
        r#"{"op":"car.display","layout":"display/layout.json","car":"x.erp"}"#,
    );
    assert!(bad.is_err());
}
