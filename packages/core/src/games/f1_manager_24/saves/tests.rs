use std::io::Write;
use std::path::{Path, PathBuf};

use md5::{Digest, Md5};

use super::gvas::build::{file, prop, prop_at};
use super::gvas::{Text, Value};
use super::*;

/// Real career saves to read back byte for byte: a folder of `.sav` files.
const REAL: &str = "SWOFTY_F1M_SAVES";

fn meta(db: &[u8], day: i64, first: &str) -> Value {
    Value::Struct(vec![
        prop("Checksum", Value::Str(Text::new(hex(&Md5::digest(db).into())))),
        prop("Day", Value::Int64(day)),
        prop("Team", Value::Str(Text::new("[TeamName_F1_McLaren]"))),
        prop("TeamID", Value::Int8(2)),
        prop("TrackID", Value::Int8(1)),
        prop("CurrentRace", Value::Int8(3)),
        prop("RacesInSeason", Value::Int8(24)),
        prop("FirstName", Value::Str(Text::new(first))),
        prop("LastName", Value::Str(Text::new("Driver"))),
        prop(
            "CareerID",
            Value::Str(Text::new("14AB3A7D80C56D21706021A9BEE6A2C5")),
        ),
    ])
}

/// A career save holding `dbs` (the career's database, then the two older copies), packed the way the game packs
/// them.
pub(crate) fn career_file(dbs: [&[u8]; 3]) -> Vec<u8> {
    let mut out = file(
        CAREER_CLASS,
        &[
            prop("MetaData", meta(dbs[0], 45737, "Test")),
            prop_at(
                "m_metadataBackup",
                0,
                "StructProperty",
                meta(dbs[1], 45705, "Test"),
            ),
            prop_at(
                "m_metadataBackup",
                1,
                "StructProperty",
                meta(dbs[2], 45590, "Test"),
            ),
        ],
    );
    let mut z = flate2::write::ZlibEncoder::new(Vec::new(), flate2::Compression::new(6));
    dbs.iter().for_each(|d| z.write_all(d).unwrap());
    let stream = z.finish().unwrap();
    out.extend_from_slice(&[0; 4]);
    for n in [stream.len(), dbs[0].len(), dbs[1].len(), dbs[2].len()] {
        out.extend_from_slice(&(n as u32).to_le_bytes());
    }
    out.extend_from_slice(&stream);
    out
}

pub(crate) fn temp(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("swofty-f1m-{name}-{}", std::process::id()));
    std::fs::remove_dir_all(&dir).ok();
    std::fs::create_dir_all(&dir).unwrap();
    dir
}

fn checksum(save: &Save, name: &str, index: i32) -> String {
    let p = save.gvas.get(name, index).unwrap();
    p.field("Checksum").and_then(Value::str).unwrap().to_owned()
}

#[test]
fn reads_a_career_save_and_writes_it_back_byte_for_byte() {
    let bytes = career_file([b"main database", b"older one", b"oldest"]);
    let save = Save::parse(&bytes).unwrap();
    assert_eq!(save.db, b"main database");
    assert_eq!(save.older, [b"older one".to_vec(), b"oldest".to_vec()]);
    let meta = save.meta().unwrap();
    assert_eq!(meta.day, 45737);
    assert_eq!(meta.team_id, 2);
    assert_eq!(meta.team, "[TeamName_F1_McLaren]");
    assert_eq!(meta.checksum, hex(&Md5::digest(b"main database").into()));
    assert_eq!(save.to_bytes(), bytes);
}

#[test]
fn a_changed_database_is_packed_again_with_its_checksum() {
    let bytes = career_file([b"main database", b"older one", b"oldest"]);
    let mut save = Save::parse(&bytes).unwrap();
    let older_sum = checksum(&save, "m_metadataBackup", 0);
    save.db = b"a longer main database after an edit".to_vec();
    let again = Save::parse(&save.to_bytes()).unwrap();
    assert_eq!(again.db, b"a longer main database after an edit");
    assert_eq!(again.older, save.older);
    assert_eq!(
        again.meta().unwrap().checksum,
        hex(&Md5::digest(b"a longer main database after an edit").into())
    );
    assert_eq!(checksum(&again, "m_metadataBackup", 0), older_sum);
    assert_eq!(again.to_bytes(), save.to_bytes());
}

#[test]
fn the_load_screen_description_can_change() {
    let mut save = Save::parse(&career_file([b"a", b"b", b"c"])).unwrap();
    assert!(save.set_meta("FirstName", Value::Str(Text::new("Oscar"))));
    assert!(save.set_meta("TeamID", Value::Int8(5)));
    assert!(!save.set_meta("TeamID", Value::Int64(5)));
    let again = Save::parse(&save.to_bytes()).unwrap();
    let meta = again.meta().unwrap();
    assert_eq!((meta.first_name.as_str(), meta.team_id), ("Oscar", 5));
    assert_eq!(again.db, b"a");
}

#[test]
fn refuses_saves_it_cannot_write_back() {
    let bytes = career_file([b"a", b"b", b"c"]);
    let mut cut = bytes.clone();
    cut.pop();
    assert!(Save::parse(&cut).is_err());
    let mut longer = bytes.clone();
    longer.push(0);
    assert!(Save::parse(&longer).is_err());
    let other = file("/Script/RaceGame.CustomisationGallerySaveGame", &[]);
    let err = Save::parse(&other).unwrap_err().to_string();
    assert!(err.contains("not a career save"), "{err}");
}

#[test]
fn lists_career_saves_newest_first_and_writes_with_a_backup() {
    let t = temp("saves");
    let dir = t.join("SaveGames");
    std::fs::create_dir_all(&dir).unwrap();
    let one = career_file([b"one", b"b", b"c"]);
    std::fs::write(dir.join("save0.sav"), &one).unwrap();
    std::thread::sleep(std::time::Duration::from_millis(20));
    std::fs::write(dir.join("autosave.sav"), career_file([b"two", b"b", b"c"])).unwrap();
    std::fs::write(
        dir.join("customisation.sav"),
        file("/Script/RaceGame.CustomisationGallerySaveGame", &[]),
    )
    .unwrap();
    std::fs::write(dir.join("steam_autocloud.vdf"), "x").unwrap();
    let listed = list(&dir);
    let names: Vec<&str> = listed.iter().map(|l| l.name.as_str()).collect();
    assert!(
        names == ["autosave", "save0"] || names == ["save0", "autosave"],
        "{names:?}"
    );
    assert!(
        listed
            .iter()
            .all(|l| l.meta.as_ref().is_some_and(|m| m.day == 45737))
    );

    let root = t.join("data");
    let path = dir.join("save0.sav");
    let mut save = read(&path).unwrap();
    save.db = b"edited".to_vec();
    let backup = write(&root, &path, &save).unwrap().unwrap();
    assert!(backup.starts_with(root.join(BACKUPS)));
    assert_eq!(std::fs::read(&backup).unwrap(), one);
    assert_eq!(read(&path).unwrap().db, b"edited");
    let second = write(&root, &path, &read(&path).unwrap()).unwrap().unwrap();
    assert_ne!(second, backup);
    assert_eq!(backups(&root).len(), 2);
    assert!(!dir.join("save0.sav.swofty-tmp").exists());

    let fresh = dir.join("save9.sav");
    assert_eq!(write(&root, &fresh, &save).unwrap(), None);
    assert_eq!(read(&fresh).unwrap().db, b"edited");
    std::fs::remove_dir_all(&t).ok();
}

#[test]
fn the_saves_folder_sits_in_local_app_data() {
    assert_eq!(
        in_prefix(Path::new("/c/2591280/pfx")),
        Path::new("/c/2591280/pfx/drive_c/users/steamuser/AppData/Local/F1Manager24/Saved/SaveGames")
    );
}

#[test]
fn real_saves_read_back_byte_for_byte() {
    let Ok(dir) = std::env::var(REAL) else {
        eprintln!("skipped: set {REAL} to a folder of F1 Manager 2024 saves");
        return;
    };
    let mut read_any = false;
    for e in std::fs::read_dir(&dir).unwrap().flatten() {
        let path = e.path();
        if path.extension().is_none_or(|x| x != "sav") || peek(&path).unwrap().header.class != CAREER_CLASS {
            continue;
        }
        let bytes = std::fs::read(&path).unwrap();
        let save = Save::parse(&bytes).unwrap();
        assert!(save.db.starts_with(b"SQLite format 3\0"), "{}", path.display());
        assert_eq!(
            save.meta().unwrap().checksum,
            hex(&digest(&save.db)),
            "{}",
            path.display()
        );
        assert_eq!(
            checksum(&save, "m_metadataBackup", 0),
            hex(&digest(&save.older[0]))
        );
        assert_eq!(
            checksum(&save, "m_metadataBackup", 1),
            hex(&digest(&save.older[1]))
        );
        assert!(
            save.to_bytes() == bytes,
            "{} does not write back the same",
            path.display()
        );
        read_any = true;
    }
    assert!(read_any, "no career saves in {dir}");
}
