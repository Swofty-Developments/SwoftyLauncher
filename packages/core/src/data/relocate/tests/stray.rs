//! A power cut while the link is made: on Windows it leaves an empty folder at the default place, which is not the
//! data folder and must never be taken for it.

use std::io::ErrorKind;

use super::*;

/// Makes the folder a junction starts as and gets no further.
fn cut_short(_: &Path, at: &Path) -> std::io::Result<()> {
    std::fs::create_dir(at)?;
    panic!("power cut");
}

fn no_link_to_the_new_place(to: &Path, at: &Path) -> std::io::Result<()> {
    if to.ends_with("New") {
        Err(std::io::Error::other("no permission"))
    } else {
        link::create(to, at)
    }
}

#[derive(Debug, Clone, Copy)]
struct Case {
    linked: bool,
    renames: bool,
}

const CASES: [Case; 4] = [
    Case {
        linked: false,
        renames: false,
    },
    Case {
        linked: true,
        renames: false,
    },
    Case {
        linked: false,
        renames: true,
    },
    Case {
        linked: true,
        renames: true,
    },
];

struct Cut {
    default: PathBuf,
    first: PathBuf,
    to: PathBuf,
    ops: Ops,
}

impl Case {
    fn ops(self) -> Ops {
        if self.renames { SAME_VOLUME } else { OTHER_DRIVE }
    }

    /// A move the power went out on while it made the link.
    fn cut(self) -> Cut {
        let dir = temp(&format!("cut-{}-{}", self.linked, self.renames));
        let (default, to) = (dir.join("Swofty"), dir.join("D/New"));
        let first = if self.linked {
            dir.join("D/First")
        } else {
            default.clone()
        };
        seed(&first);
        if self.linked {
            link::create(&first, &default).unwrap();
        }
        let ops = Ops {
            link: cut_short,
            ..self.ops()
        };
        let p = plan(&loc(&default), &to, &ops).unwrap();
        let ended = std::panic::catch_unwind(|| {
            move_data(&p, &ops, &Quiet, &no_cancel()).unwrap();
            recover(&default, &ops)
        });
        assert!(ended.is_err(), "{self:?}: the power stays on");
        assert!(spot_is_folder(&default) && journal_left(&default), "{self:?}");
        whole(&to);
        Cut {
            default,
            first,
            to,
            ops: self.ops(),
        }
    }
}

#[test]
fn an_empty_folder_left_at_the_default_place_never_empties_the_new_folder() {
    for case in CASES {
        let cut = case.cut();
        let done = recover(&cut.default, &cut.ops).unwrap();
        assert!(done.is_ok(), "{case:?}: {done:?}");
        assert_eq!(link::target(&cut.default), Some(cut.to.clone()), "{case:?}");
        whole(&cut.to);
        finish_delete(&cut.default);
        whole(&cut.default);
        assert!(!cut.default.with_file_name("Swofty.old").exists(), "{case:?}");
        assert!(!cut.first.exists() || !case.linked, "{case:?}");
    }
}

#[test]
fn an_empty_folder_left_at_the_default_place_is_no_reason_to_delete_the_new_folder() {
    for case in CASES {
        let cut = case.cut();
        let failing = Ops {
            link: no_link_to_the_new_place,
            ..case.ops()
        };
        recover_trying(&cut.default, &failing, 2).unwrap().unwrap_err();
        assert_eq!(
            link::target(&cut.default),
            case.linked.then(|| cut.first.clone()),
            "{case:?}"
        );
        whole(&cut.default);
        assert!(!cut.to.exists(), "{case:?}");
        assert!(!journal_left(&cut.default), "{case:?}");
    }
}

#[test]
fn what_a_program_wrote_at_the_default_place_after_the_cut_is_kept_beside_it() {
    for case in CASES {
        let cut = case.cut();
        write(&cut.default.join("config.json"), "{\"fresh\":true}");
        let done = recover(&cut.default, &cut.ops).unwrap();
        assert!(done.is_ok(), "{case:?}: {done:?}");
        assert_eq!(link::target(&cut.default), Some(cut.to.clone()), "{case:?}");
        finish_delete(&cut.default);
        whole(&cut.to);
        assert!(!cut.to.join("config.json").exists(), "{case:?}");
        let kept = ["Swofty.old", "Swofty.old-2"].map(|n| cut.default.with_file_name(n).join("config.json"));
        assert_eq!(kept.iter().filter(|p| p.exists()).count(), 1, "{case:?}");
    }
}

#[test]
fn what_a_program_wrote_after_the_cut_doesnt_stop_the_old_folder_from_coming_back() {
    for case in CASES {
        let cut = case.cut();
        write(&cut.default.join("config.json"), "{\"fresh\":true}");
        let failing = Ops {
            link: no_link_to_the_new_place,
            ..case.ops()
        };
        recover_trying(&cut.default, &failing, 2).unwrap().unwrap_err();
        whole(&cut.default);
        assert!(!cut.default.join("config.json").exists(), "{case:?}");
    }
}

#[test]
fn an_old_folder_found_empty_is_never_mirrored() {
    let case = CASES[1];
    let cut = case.cut();
    std::fs::remove_dir_all(&cut.first).unwrap();
    std::fs::create_dir(&cut.first).unwrap();
    recover_trying(&cut.default, &cut.ops, 2).unwrap().unwrap_err();
    whole(&cut.to);
}

#[test]
fn an_empty_data_folder_still_moves() {
    for ops in [OTHER_DRIVE, SAME_VOLUME] {
        let dir = temp("empty-data");
        let (default, to) = (dir.join("Swofty"), dir.join("D/New"));
        std::fs::create_dir(&default).unwrap();
        let p = plan(&loc(&default), &to, &ops).unwrap();
        move_data(&p, &ops, &Quiet, &no_cancel()).unwrap();
        recover(&default, &ops);
        assert_eq!(link::target(&default), Some(to.clone()));
        assert!(to.is_dir());
    }
}

#[test]
fn a_found_folder_is_still_used_after_a_cut() {
    for linked in [false, true] {
        let dir = temp("cut-adopt");
        let (default, found) = (dir.join("Swofty"), dir.join("D/New"));
        seed(&found);
        let own = if linked {
            dir.join("E/Own")
        } else {
            default.clone()
        };
        write(&own.join("config.json"), "{}");
        if linked {
            link::create(&own, &default).unwrap();
        }
        adopt(&loc(&default), &found, &[], &[]).unwrap();
        let ops = Ops {
            link: cut_short,
            ..SAME_VOLUME
        };
        std::panic::catch_unwind(|| recover(&default, &ops)).unwrap_err();
        recover_trying(&default, &SAME_VOLUME, 2).unwrap().unwrap();
        assert_eq!(link::target(&default), Some(found), "linked: {linked}");
        whole(&default);
    }
}

/// Makes the link and gets no further, which leaves the journal behind.
fn linked_then_cut(to: &Path, at: &Path) -> std::io::Result<()> {
    link::create(to, at)?;
    panic!("power cut");
}

fn blocked_rename() -> Ops {
    Ops {
        rename: |_, _| Err(std::io::Error::from(ErrorKind::PermissionDenied)),
        ..SAME_VOLUME
    }
}

fn saved(default: &Path) -> Journal {
    serde_json::from_str(&read(&Journal::path(default))).unwrap()
}

/// Whether `config.json`, written after a cut, is still beside the default place.
fn kept_beside(default: &Path) -> bool {
    ["Swofty.old", "Swofty.old-2"]
        .iter()
        .any(|n| default.with_file_name(n).join("config.json").exists())
}

fn renames(linked: bool) -> Case {
    Case {
        linked,
        renames: true,
    }
}

/// The new folder holds the move's data and nothing a program wrote after the cut.
fn moved_and_kept(cut: &Cut) {
    assert_eq!(link::target(&cut.default), Some(cut.to.clone()));
    finish_delete(&cut.default);
    whole(&cut.to);
    assert!(!cut.to.join("config.json").exists());
    assert!(kept_beside(&cut.default));
    assert!(!journal_left(&cut.default));
}

#[test]
fn a_default_place_that_is_gone_or_made_again_after_a_rename_is_not_the_old_folder() {
    for linked in [false, true] {
        let cut = renames(linked).cut();
        std::fs::remove_dir(&cut.default).unwrap();
        recover(&cut.default, &cut.ops).unwrap().unwrap();
        assert_eq!(link::target(&cut.default), Some(cut.to.clone()), "{linked}");
        whole(&cut.to);

        let cut = renames(linked).cut();
        std::fs::remove_dir(&cut.default).unwrap();
        write(&cut.default.join("config.json"), "{}");
        if linked {
            write(&cut.first.join("config.json"), "{}");
        }
        recover(&cut.default, &cut.ops).unwrap().unwrap();
        moved_and_kept(&cut);
        assert_eq!(cut.first.join("config.json").exists(), linked, "{linked}");
    }
}

#[test]
fn a_folder_made_at_the_first_place_is_kept_when_a_rename_is_undone() {
    let cut = renames(true).cut();
    write(&cut.first.join("config.json"), "{}");
    let failing = Ops {
        link: no_link_to_the_new_place,
        ..SAME_VOLUME
    };
    recover_trying(&cut.default, &failing, 2).unwrap().unwrap_err();
    assert_eq!(link::target(&cut.default), Some(cut.first.clone()));
    whole(&cut.first);
    assert!(!cut.first.join("config.json").exists());
    assert!(cut.first.with_file_name("First.old").join("config.json").exists());
}

#[test]
fn a_cut_during_the_recovery_of_a_rename_keeps_both_folders() {
    for linked in [false, true] {
        for link in [
            cut_short as fn(&Path, &Path) -> std::io::Result<()>,
            linked_then_cut,
        ] {
            let cut = renames(linked).cut();
            write(&cut.default.join("config.json"), "{}");
            let ops = Ops { link, ..SAME_VOLUME };
            std::panic::catch_unwind(|| recover(&cut.default, &ops)).unwrap_err();
            recover(&cut.default, &cut.ops).unwrap().unwrap();
            moved_and_kept(&cut);
        }
    }
}

#[test]
fn a_cut_while_a_rename_is_undone_loses_nothing() {
    let before: fn(&Path, &Path) -> std::io::Result<()> = |_, _| panic!("power cut");
    let after: fn(&Path, &Path) -> std::io::Result<()> = |from, to| {
        std::fs::rename(from, to)?;
        panic!("power cut");
    };
    for linked in [false, true] {
        for rename in [before, after] {
            let cut = renames(linked).cut();
            write(&cut.default.join("config.json"), "{}");
            let ops = Ops {
                rename,
                link: no_link_to_the_new_place,
                ..SAME_VOLUME
            };
            std::panic::catch_unwind(|| recover_trying(&cut.default, &ops, 1)).unwrap_err();
            recover(&cut.default, &cut.ops).unwrap().unwrap();
            moved_and_kept(&cut);
        }
    }
}

#[test]
fn a_rename_that_cannot_be_undone_is_finished_at_the_next_start() {
    for linked in [false, true] {
        let cut = renames(linked).cut();
        write(&cut.default.join("config.json"), "{}");
        let ops = Ops {
            link: no_link_to_the_new_place,
            ..blocked_rename()
        };
        recover_trying(&cut.default, &ops, 1).unwrap().unwrap_err();
        assert!(journal_left(&cut.default), "{linked}");
        whole(&cut.to);
        recover(&cut.default, &cut.ops).unwrap().unwrap();
        moved_and_kept(&cut);
    }
}

#[test]
fn a_cut_before_the_rename_leaves_a_move_that_copies() {
    for link_works in [true, false] {
        for to_existed in [false, true] {
            let dir = temp("cut-journal");
            let (default, to) = (dir.join("Swofty"), dir.join("D/New"));
            seed(&default);
            if to_existed {
                std::fs::create_dir_all(&to).unwrap();
            }
            let ops = Ops {
                rename: |_, _| panic!("power cut"),
                ..SAME_VOLUME
            };
            let p = plan(&loc(&default), &to, &ops).unwrap();
            std::panic::catch_unwind(|| move_data(&p, &ops, &Quiet, &no_cancel())).unwrap_err();
            assert!(saved(&default).rename);
            if link_works {
                recover(&default, &SAME_VOLUME).unwrap().unwrap();
                assert_eq!(link::target(&default), Some(to.clone()));
                finish_delete(&default);
                whole(&to);
                assert!(!dir.join("Swofty.old").exists());
            } else {
                let failing = Ops {
                    link: no_link_to_the_new_place,
                    ..SAME_VOLUME
                };
                recover_trying(&default, &failing, 2).unwrap().unwrap_err();
                assert!(spot_is_folder(&default));
                whole(&default);
                assert!(!journal_left(&default));
            }
        }
    }
}

struct CutCopy;

impl Progress for CutCopy {
    fn report(&self, done: f32, _: &str) {
        assert!(done <= 0.0, "power cut");
    }
}

#[test]
fn a_cut_during_the_copy_after_a_blocked_rename_is_finished_as_a_copy() {
    let dir = temp("cut-copy");
    let (default, to) = (dir.join("Swofty"), dir.join("D/New"));
    seed(&default);
    let ops = blocked_rename();
    let p = plan(&loc(&default), &to, &ops).unwrap();
    std::panic::catch_unwind(|| move_data(&p, &ops, &CutCopy, &no_cancel())).unwrap_err();
    assert!(!saved(&default).rename);
    recover(&default, &ops).unwrap().unwrap();
    assert_eq!(link::target(&default), Some(to.clone()));
    finish_delete(&default);
    whole(&to);
    assert!(!dir.join("Swofty.old").exists());
}

#[test]
fn a_journal_from_before_renames_were_recorded_is_still_read() {
    let dir = temp("old-journal");
    let (default, to) = (dir.join("Swofty"), dir.join("D/New"));
    seed(&default);
    let journal = serde_json::json!({
        "from": default,
        "to": to,
        "default": default,
        "linked": false,
        "aside": dir.join("Swofty.old"),
        "to_existed": false,
    });
    write(&Journal::path(&default), &journal.to_string());
    assert!(!saved(&default).rename);
    recover(&default, &SAME_VOLUME).unwrap().unwrap();
    assert_eq!(link::target(&default), Some(to.clone()));
    whole(&to);
}
