use std::io::Write;
use std::path::PathBuf;

use serde_json::{Value, json};

use super::api::Client;
use super::checks::{allowed, check, with_text};
use super::*;
use crate::online::server::test_server::{Seen, serve};

const ID: &str = "0123456789ab";

struct Tree(PathBuf);

impl Tree {
    fn new(tag: &str) -> Self {
        let dir = std::env::temp_dir().join(format!("swofty-f125-designs-{tag}-{}", std::process::id()));
        std::fs::remove_dir_all(&dir).ok();
        std::fs::create_dir_all(&dir).unwrap();
        Self(dir)
    }
}

impl Drop for Tree {
    fn drop(&mut self) {
        std::fs::remove_dir_all(&self.0).ok();
    }
}

fn png() -> Vec<u8> {
    let mut bytes = b"\x89PNG\r\n\x1a\n".to_vec();
    bytes.extend_from_slice(&[0u8; 64]);
    bytes
}

fn design_value(id: &str, version: u32) -> Value {
    json!({
        "schema": 1,
        "game": "f1_25",
        "id": id,
        "version": version,
        "name": "Cobalt Dawn",
        "description": "Blue to the rear wing.",
        "author": "swofty",
        "kinds": ["livery", "wing"],
        "addons": [{ "id": "swofty.car-designer", "version": "1.0.0" }],
    })
}

fn zip_of(files: &[(&str, &[u8])]) -> Vec<u8> {
    let mut zip = zip::ZipWriter::new(std::io::Cursor::new(Vec::new()));
    let options =
        zip::write::SimpleFileOptions::default().compression_method(zip::CompressionMethod::Deflated);
    for (name, data) in files {
        zip.start_file(*name, options).unwrap();
        zip.write_all(data).unwrap();
    }
    zip.finish().unwrap().into_inner()
}

fn design_zip(id: &str, version: u32) -> Vec<u8> {
    let design = serde_json::to_vec(&design_value(id, version)).unwrap();
    zip_of(&[
        ("design.json", &design),
        ("thumbnail.png", &png()),
        ("images/livery.png", &png()),
    ])
}

fn names(bytes: &[u8]) -> Vec<String> {
    let mut archive = zip::ZipArchive::new(std::io::Cursor::new(bytes)).unwrap();
    (0..archive.len())
        .map(|i| archive.by_index(i).unwrap().name().unwrap().into_owned())
        .collect()
}

fn listed(id: &str, version: u32, zip: &[u8]) -> Value {
    json!({
        "schema": 1,
        "game": "f1_25",
        "id": id,
        "version": version,
        "name": "Cobalt Dawn",
        "description": "Blue to the rear wing.",
        "car": { "id": "f1-25-car", "name": "F1 25 car", "season": 2025 },
        "kinds": ["livery", "wing", "hologram"],
        "addons": [{ "id": "swofty.car-designer", "version": "1.0.0", "name": "Car Designer", "available": true }],
        "uploader": { "id": "123", "name": "swofty", "avatar": null },
        "author": "swofty",
        "uploaded": "2027-01-01T01:00:00Z",
        "updated": "2027-01-01T02:00:00Z",
        "downloads": 7,
        "stars": 4,
        "size": zip.len(),
        "sha256": crate::game_folder::baseline::sha256_bytes(zip),
        "thumbnail": "/v1/designs/0123456789ab/thumbnail",
        "server_only": true,
    })
}

#[test]
fn a_list_keeps_designs_for_f125_and_reads_unknown_kinds_and_fields_as_nothing() {
    let zip = design_zip(ID, 2);
    let mut other = listed("abcdefabcdef", 1, &zip);
    other["game"] = "overcooked_2".into();
    let mut bad_id = listed("NOT-HEX", 1, &zip);
    bad_id["id"] = "nothex".into();
    let body = json!({ "designs": [listed(ID, 2, &zip), other, bad_id, "junk"], "total": 9 });
    let page = parse_list(body.to_string().as_bytes()).unwrap();
    assert_eq!(page.total, 9);
    assert_eq!(page.designs.len(), 1);
    let d = &page.designs[0];
    assert_eq!(d.id, ID);
    assert_eq!(d.known_kinds(), vec![Kind::Livery, Kind::Wing]);
    assert_eq!(d.car.season.as_deref(), Some("2025"));
    assert_eq!(d.by(), "swofty");
    assert!(d.addons[0].available);
    assert!(parse_list(b"{\"designs\": 3}").is_none());
}

#[test]
fn a_season_may_be_text_or_number_and_a_blank_is_none() {
    let mut v = listed(ID, 1, b"x");
    v["car"]["season"] = "".into();
    let d: Design = serde_json::from_value(v.clone()).unwrap();
    assert_eq!(d.car.season, None);
    v["car"]["season"] = "2024-b".into();
    let d: Design = serde_json::from_value(v).unwrap();
    assert_eq!(d.car.season.as_deref(), Some("2024-b"));
}

#[test]
fn the_list_path_carries_the_filters_and_encodes_them_and_caps_the_page() {
    let query = Query {
        search: " red rear wing ".into(),
        sort: Sort::Trending,
        kind: Some(Kind::Wing),
        car: Some("car 1".into()),
        season: Some("2025".into()),
        by: None,
        offset: 200,
        limit: 500,
    };
    assert_eq!(
        Client::list_path(&query),
        "/v1/designs?game=f1_25&q=red%20rear%20wing&sort=trending&kind=wing&car=car%201&season=2025&offset=200&limit=100"
    );
    let plain = Client::list_path(&Query::default());
    assert_eq!(plain, "/v1/designs?game=f1_25&sort=new&offset=0&limit=100");
}

#[test]
fn only_the_design_files_and_pngs_in_images_are_allowed() {
    for ok in [
        "design.json",
        "thumbnail.png",
        "images/livery.png",
        "images/a-b_1.png",
    ] {
        assert!(allowed(ok), "{ok}");
    }
    for bad in [
        "design.json.bak",
        "../design.json",
        "images/../x.png",
        "images/sub/x.png",
        "images/.png",
        "images/.hidden.png",
        "images/x.jpg",
        "thumb.png",
        "images\\x.png",
        "/abs.png",
        "readme.txt",
    ] {
        assert!(!allowed(bad), "{bad}");
    }
}

#[test]
fn a_design_zip_checks_out_and_says_its_identity() {
    let zip = design_zip(ID, 3);
    let checked = check(&zip, Some((ID, 3))).unwrap();
    assert_eq!(checked.id, ID);
    assert_eq!(checked.version, 3);
    assert_eq!(checked.name, "Cobalt Dawn");
    assert!(
        check(&zip, Some((ID, 4)))
            .unwrap_err()
            .to_string()
            .contains("version")
    );
    assert!(check(&zip, Some(("aaaaaaaaaaaa", 3))).is_err());
}

#[test]
fn a_zip_with_anything_else_in_it_is_refused_by_name() {
    let design = serde_json::to_vec(&design_value(ID, 1)).unwrap();
    let extra = zip_of(&[
        ("design.json", &design),
        ("thumbnail.png", &png()),
        ("notes.txt", b"hi"),
    ]);
    assert!(check(&extra, None).unwrap_err().to_string().contains("notes.txt"));
    let folder = zip_of(&[
        ("design.json", &design),
        ("thumbnail.png", &png()),
        ("extra/x.png", &png()),
    ]);
    assert!(check(&folder, None).is_err());
}

#[test]
fn a_design_needs_its_json_and_a_thumbnail_and_png_pictures() {
    let design = serde_json::to_vec(&design_value(ID, 1)).unwrap();
    assert!(check(&zip_of(&[("thumbnail.png", &png())]), None).is_err());
    assert!(check(&zip_of(&[("design.json", &design)]), None).is_err());
    let not_png = zip_of(&[("design.json", &design), ("thumbnail.png", b"GIF89a")]);
    assert!(check(&not_png, None).unwrap_err().to_string().contains("PNG"));
    assert!(check(b"not a zip", None).is_err());
}

#[test]
fn the_design_json_must_be_this_game_this_schema_and_readable() {
    let mut v = design_value(ID, 1);
    v["game"] = "overcooked_2".into();
    let zip = zip_of(&[
        ("design.json", &serde_json::to_vec(&v).unwrap()),
        ("thumbnail.png", &png()),
    ]);
    assert!(check(&zip, None).unwrap_err().to_string().contains("F1 25"));

    let mut v = design_value(ID, 1);
    v["schema"] = 2.into();
    let zip = zip_of(&[
        ("design.json", &serde_json::to_vec(&v).unwrap()),
        ("thumbnail.png", &png()),
    ]);
    assert!(
        check(&zip, None)
            .unwrap_err()
            .to_string()
            .contains("update the launcher")
    );

    let mut v = design_value("GGGGGGGGGGGG", 1);
    let zip = zip_of(&[
        ("design.json", &serde_json::to_vec(&v).unwrap()),
        ("thumbnail.png", &png()),
    ]);
    assert!(check(&zip, None).is_err());
    v = design_value(ID, 1);
    v["name"] = "".into();
    let zip = zip_of(&[
        ("design.json", &serde_json::to_vec(&v).unwrap()),
        ("thumbnail.png", &png()),
    ]);
    assert!(check(&zip, None).unwrap_err().to_string().contains("name"));
    v = design_value(ID, 1);
    v["name"] = "x".repeat(NAME_MAX + 1).into();
    let zip = zip_of(&[
        ("design.json", &serde_json::to_vec(&v).unwrap()),
        ("thumbnail.png", &png()),
    ]);
    assert!(check(&zip, None).is_err());
    let big = vec![b' '; (DESIGN_LIMIT + 1) as usize];
    let zip = zip_of(&[("design.json", &big), ("thumbnail.png", &png())]);
    assert!(check(&zip, None).is_err());
}

#[test]
fn a_rewrite_changes_only_the_name_and_description_and_keeps_the_pictures() {
    let zip = design_zip(ID, 5);
    let again = with_text(&zip, "  Night Run  ", "Dark and fast.").unwrap();
    let checked = check(&again, Some((ID, 5))).unwrap();
    assert_eq!(checked.name, "Night Run");
    assert_eq!(checked.description, "Dark and fast.");
    assert_eq!(checked.design["kinds"], json!(["livery", "wing"]));
    let mut got = names(&again);
    got.sort();
    assert_eq!(got, vec!["design.json", "images/livery.png", "thumbnail.png"]);
}

fn design_of(id: &str, version: u32, zip: &[u8]) -> Design {
    serde_json::from_value(listed(id, version, zip)).unwrap()
}

#[test]
fn a_download_lands_checked_or_not_at_all() {
    let tree = Tree::new("download");
    let zip = design_zip(ID, 2);
    let served = zip.clone();
    let (base, seen) = serve(Box::new(move |_: &Seen| (200, served.clone())));
    let client = Client::new(base, None);
    let design = design_of(ID, 2, &zip);
    let dest = tree.0.join(format!("{ID}.{EXTENSION}"));
    assert_eq!(client.download(&design, &dest).unwrap(), dest);
    assert!(dest.exists() && !dest.with_extension("part").exists());
    assert_eq!(seen.lock().unwrap()[0].path, format!("/v1/designs/{ID}/download"));

    let other = tree.0.join("other.cardesign");
    let mut wrong_sha = design_of(ID, 2, &zip);
    wrong_sha.sha256 = "0".repeat(64);
    assert!(client.download(&wrong_sha, &other).is_err());
    assert!(!other.exists() && !other.with_extension("part").exists());

    let mut wrong_version = design_of(ID, 9, &zip);
    wrong_version.sha256.clear();
    assert!(
        client
            .download(&wrong_version, &other)
            .unwrap_err()
            .message
            .contains("version")
    );
    assert!(!other.exists());

    let mut too_small = design_of(ID, 2, &zip);
    too_small.size = 10;
    assert!(client.download(&too_small, &other).is_err());
    assert!(!other.with_extension("part").exists());
}

#[test]
fn a_refused_download_says_why_in_words() {
    let tree = Tree::new("refused");
    let zip = design_zip(ID, 2);
    let (base, _) = serve(Box::new(|_: &Seen| (404, br#"{"error":"not_found"}"#.to_vec())));
    let client = Client::new(base, None);
    let dest = tree.0.join("gone.cardesign");
    let e = client.download(&design_of(ID, 2, &zip), &dest).unwrap_err();
    assert_eq!(e.status, 404);
    assert!(e.message.contains("doesn't have that design"), "{}", e.message);
    assert!(!dest.exists() && !dest.with_extension("part").exists());
}

#[test]
fn listing_and_getting_are_public_and_a_get_takes_a_design_id_only() {
    let zip = design_zip(ID, 2);
    let body = json!({ "designs": [listed(ID, 2, &zip)], "total": 1 }).to_string();
    let one = listed(ID, 2, &zip).to_string();
    let (base, seen) = serve(Box::new(move |req: &Seen| {
        let reply = if req.path.starts_with("/v1/designs?") {
            &body
        } else {
            &one
        };
        (200, reply.clone().into_bytes())
    }));
    let client = Client::new(base, Some("token".into()));
    let page = client.list(&Query::default()).unwrap();
    assert_eq!(page.designs.len(), 1);
    let got = client.get(ID).unwrap();
    assert_eq!(got.id, ID);
    assert!(client.get("../../etc").is_err());
    let seen = seen.lock().unwrap();
    assert!(seen[0].header("authorization").is_none());
}

#[test]
fn an_upload_is_checked_here_and_needs_the_sign_in() {
    let zip = design_zip(ID, 1);
    let (base, seen) = serve(Box::new(|_: &Seen| {
        (201, format!(r#"{{"id":"{ID}","version":1}}"#).into_bytes())
    }));
    let signed_out = Client::new(base.clone(), None);
    assert_eq!(signed_out.upload(&zip).unwrap_err().status, 401);
    assert!(seen.lock().unwrap().is_empty());

    let signed = Client::new(base, Some("t".into()));
    assert!(signed.upload(b"nope").is_err());
    assert!(seen.lock().unwrap().is_empty());
    assert_eq!(signed.upload(&zip).unwrap(), (ID.to_owned(), 1));
    let seen = seen.lock().unwrap();
    assert_eq!(seen[0].method, "POST");
    assert_eq!(seen[0].path, "/v1/designs");
    assert!(seen[0].header("authorization").is_some());
}

#[test]
fn reports_and_deletes_carry_their_words_and_the_sign_in() {
    let (base, seen) = serve(Box::new(|_: &Seen| (200, b"{}".to_vec())));
    let client = Client::new(base.clone(), None);
    assert!(client.report(ID, "   ").is_err());
    client.report(ID, " copies someone's livery ").unwrap();
    assert!(client.delete(ID).is_err());
    let signed = Client::new(base, Some("t".into()));
    signed.delete(ID).unwrap();
    let seen = seen.lock().unwrap();
    assert_eq!(seen.len(), 2);
    assert_eq!(seen[0].path, format!("/v1/designs/{ID}/report"));
    let body: Value = serde_json::from_slice(&seen[0].body).unwrap();
    assert_eq!(body["reason"], "copies someone's livery");
    assert_eq!(seen[1].method, "DELETE");
}

#[test]
fn thumbnails_link_as_the_server_gives_them() {
    let zip = design_zip(ID, 1);
    let client = Client::new("https://designs.example/", None);
    let mut d = design_of(ID, 1, &zip);
    assert_eq!(
        client.thumbnail_url(&d).as_deref(),
        Some("https://designs.example/v1/designs/0123456789ab/thumbnail")
    );
    d.thumbnail = Some("/t/x.png".into());
    assert_eq!(
        client.thumbnail_url(&d).as_deref(),
        Some("https://designs.example/t/x.png")
    );
    d.thumbnail = None;
    assert_eq!(client.thumbnail_url(&d), None);
}

#[test]
fn the_kinds_and_sorts_read_their_words() {
    assert_eq!(Kind::parse("wheel"), Some(Kind::Wheel));
    assert_eq!(Kind::parse("hologram"), None);
    assert_eq!(Sort::parse("downloads"), Some(Sort::Downloads));
    assert_eq!(Sort::parse("plays"), None);
}
