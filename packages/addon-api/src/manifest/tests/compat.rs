use semver::{Version, VersionReq};

use super::*;
use crate::asset::AssetOp;

#[test]
fn compat_platforms_list_the_tested_stores() {
    let with = |value: &str| {
        let compat = format!(r#""compat": {{ "game": "f1_25", "platforms": {value} }},"#);
        let (start, _) = GRID24.split_once(r#""compat":"#).unwrap();
        let (_, rest) = GRID24.split_once(r#""requires":"#).unwrap();
        AddonManifest::parse(&format!(r#"{start}{compat} "requires":{rest}"#))
    };
    let m = with(r#"["ea", "steam", "ea"]"#).unwrap();
    assert_eq!(m.compat.tested_platforms(), vec![Platform::Steam, Platform::Ea]);
    assert!(with("[]").unwrap().compat.tested_platforms().is_empty());
    let err = with(r#"["steam", "gog"]"#).unwrap_err().to_string();
    assert!(err.contains(r#"compat.platforms "gog" is not one of"#), "{err}");
    assert!(with(r#""steam""#).is_err());
    let none = AddonManifest::parse(GRID24).unwrap();
    assert!(none.compat.tested_platforms().is_empty());
    assert!(!serde_json::to_string(&none).unwrap().contains("platforms"));
}

#[test]
fn an_addon_list_takes_one_addon_or_several() {
    let one = AddonNeed::parse_list(&serde_json::json!("track.istanbul_park")).unwrap();
    assert_eq!(one.len(), 1);
    let two =
        AddonNeed::parse_list(&serde_json::json!(["track.a", { "id": "track.b", "version": "^2" }])).unwrap();
    assert_eq!(two[1].version, VersionReq::parse("^2").unwrap());
    assert_eq!(
        AddonNeed::parse_list(&serde_json::json!([])).unwrap_err(),
        "lists no addon"
    );
    assert_eq!(
        AddonNeed::parse_list(&serde_json::json!(["track.a", "nope"])).unwrap_err(),
        r#"[1]: "nope" is not an addon id"#
    );
}

#[test]
fn a_manifest_without_compat_is_for_f1_25_on_any_build_and_launcher() {
    let m = AddonManifest::parse(
            r#"{"schema_version":1,"id":"t.nocompat","name":"No compat","version":"1.0.1","author":"t","kind":["erp"]}"#,
        )
        .unwrap();
    assert_eq!(m.compat, Compat::default());
    assert_eq!(m.compat.game, crate::GAME_ID);
    assert!(m.compat.accepts_build(25251167));
    assert!(m.compat.accepts_launcher(&Version::new(1, 7, 3)));
}

#[test]
fn car_ops_need_a_launcher_that_reads_them() {
    let op = |json: &str| -> AssetOp { serde_json::from_str(json).unwrap() };
    let car = op(
        r#"{"op":"car.remove","car":"2025_asset_groups/f1_2025_vehicle_package/teams/mclaren/wep/mclaren.erp","slot":"halo"}"#,
    );
    let with = |launcher: &str| {
        let launcher = if launcher.is_empty() {
            String::new()
        } else {
            format!(r#","launcher":"{launcher}""#)
        };
        AddonManifest::parse(&format!(
            r#"{{"schema_version":1,"id":"t.cars","name":"Cars","version":"1.0.0","author":"t","kind":["erp"],"compat":{{"game":"f1_25"{launcher}}}}}"#
        ))
        .unwrap()
    };
    assert!(
        with(">=1.13.110")
            .check_car_launcher(std::slice::from_ref(&car))
            .is_ok()
    );
    assert!(with(">=1.13.110").check_car_launcher(&[]).is_ok());
    assert!(
        with(">=1.13.0")
            .check_car_launcher(std::slice::from_ref(&car))
            .is_err()
    );
    assert!(with("").check_car_launcher(std::slice::from_ref(&car)).is_err());
    assert!(
        with(">=1.14.0")
            .check_car_launcher(std::slice::from_ref(&car))
            .is_ok()
    );
    let paint = op(
        r#"{"op":"car.paint","car":"2025_asset_groups/f1_2025_vehicle_package/teams/mclaren/wep/mclaren.erp","layout":"l.bin","colour":"c.png"}"#,
    );
    let both = [paint, car];
    assert!(with(">=1.13.110").check_car_launcher(&both).is_err());
    assert!(with(">=1.13.111").check_car_launcher(&both).is_ok());
    let shape = op(
        r#"{"op":"car.shape","car":"2025_asset_groups/f1_2025_vehicle_package/teams/mclaren/wep/mclaren.erp","recipe":"r.json"}"#,
    );
    assert!(
        with(">=1.13.111")
            .check_car_launcher(std::slice::from_ref(&shape))
            .is_err()
    );
    assert!(
        with(">=1.13.112")
            .check_car_launcher(std::slice::from_ref(&shape))
            .is_ok()
    );
    let model = op(
        r#"{"op":"car.model","car":"2025_asset_groups/f1_2025_vehicle_package/teams/mclaren/wep/mclaren.erp","slot":"camera-wing","model":"m.bin"}"#,
    );
    assert!(
        with(">=1.13.111")
            .check_car_launcher(std::slice::from_ref(&model))
            .is_err()
    );
    assert!(
        with(">=1.13.112")
            .check_car_launcher(std::slice::from_ref(&model))
            .is_ok()
    );
    assert!(
        with("")
            .check_car_launcher(&[AssetOp::Warn { message: "hi".into() }])
            .is_ok()
    );
}

#[test]
fn car_display_needs_the_launcher_that_reads_it() {
    let display: AssetOp =
        serde_json::from_str(r#"{"op":"car.display","layout":"display/layout.json"}"#).unwrap();
    let with = |launcher: &str| {
        AddonManifest::parse(&format!(
            r#"{{"schema_version":1,"id":"t.display","name":"Display","version":"1.0.0","author":"t","kind":["erp"],"compat":{{"game":"f1_25","launcher":"{launcher}"}}}}"#
        ))
        .unwrap()
    };
    assert!(
        with(">=1.13.111")
            .check_car_launcher(std::slice::from_ref(&display))
            .is_ok()
    );
    assert!(
        with(">=1.13.110")
            .check_car_launcher(std::slice::from_ref(&display))
            .is_err()
    );
    assert!(
        with(">=1.13.0")
            .check_car_launcher(std::slice::from_ref(&display))
            .is_err()
    );
}

#[test]
fn car_display_with_pictures_needs_the_launcher_that_reads_pages() {
    let pages: AssetOp = serde_json::from_str(
        r#"{"op":"car.display","layout":"display/layout.json","pictures":{"display-0.png":{"root":"addon","path":"display/display-0.png"}}}"#,
    )
    .unwrap();
    let with = |launcher: &str| {
        AddonManifest::parse(&format!(
            r#"{{"schema_version":1,"id":"t.pages","name":"Pages","version":"1.0.0","author":"t","kind":["erp"],"compat":{{"game":"f1_25","launcher":"{launcher}"}}}}"#
        ))
        .unwrap()
    };
    assert!(
        with(">=1.13.111")
            .check_car_launcher(std::slice::from_ref(&pages))
            .is_err()
    );
    assert!(
        with(">=1.13.112")
            .check_car_launcher(std::slice::from_ref(&pages))
            .is_ok()
    );
}
