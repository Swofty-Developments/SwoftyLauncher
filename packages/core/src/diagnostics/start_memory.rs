//! Whether Windows has the memory left that a game needs, for the line beside Play.
//!
//! What counts is the commit limit: physical memory plus the page file. Physical memory alone says little, as
//! games run for hours with nearly all of it in use. A page file that Windows manages grows while a game runs,
//! up to the room its drive has, so that room counts as well.

use crate::game::GameId;

const GB: u64 = 1 << 30;

/// Memory that has to become available again, on top of what the game needs, before the line goes away.
const MARGIN: u64 = GB;

/// Physical memory that has to be free before the page file is named as what falls short, rather than memory.
const RAM_FREE: u64 = 3 * GB;

/// What a game reserves at the least: 9 in 10 sessions of F1 25 over ten minutes went above 13 GB, and
/// every measured session of F1 Manager 2024 above 3 GB.
fn need(game: GameId) -> Option<u64> {
    match game {
        GameId::F1_25 => Some(13 * GB),
        GameId::F1Manager24 => Some(3 * GB),
        _ => None,
    }
}

/// Too little memory is left for the game.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Shortage {
    pub game: GameId,
    /// The letter of the drive whose lack of room keeps the page file from growing.
    pub full_drive: Option<char>,
    /// Physical memory is still free and only the page file is too small, which more room for it would mend.
    pub page_file: bool,
}

/// How far the page files can grow.
#[cfg_attr(not(windows), allow(dead_code))]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
struct Growth {
    /// As they are set now.
    left: u64,
    /// The drive that sets the end to it.
    full_drive: Option<char>,
    /// If Windows managed them.
    managed: u64,
}

/// A page file as Windows is set to keep it.
#[cfg_attr(not(windows), allow(dead_code))]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
struct PageFile {
    drive: char,
    /// The size it may reach, None when Windows manages it.
    max: Option<u64>,
}

/// The `PagingFiles` registry value, one file an entry: `C:\pagefile.sys 4096 8192` with its sizes in MB, both 0
/// or left out for a file Windows manages, and `?:` for a drive Windows picks, which `existing` names. None for
/// an entry that reads as neither.
#[cfg_attr(not(windows), allow(dead_code))]
fn page_files(set: &[String], existing: &[String]) -> Option<Vec<PageFile>> {
    let drive = |path: &str| {
        let mut chars = path.trim_start_matches(r"\??\").chars();
        let letter = chars.next()?;
        (chars.next() == Some(':')).then(|| letter.to_ascii_uppercase())
    };
    set.iter()
        .filter(|entry| !entry.trim().is_empty())
        .map(|entry| {
            let mut words = entry.split_whitespace();
            let letter = match drive(words.next()?)? {
                '?' => existing.iter().find_map(|e| drive(e)).unwrap_or('C'),
                letter => letter,
            };
            let max = match words.nth(1) {
                None => 0,
                Some(max) => max.parse::<u64>().ok()?,
            };
            letter.is_ascii_alphabetic().then_some(PageFile {
                drive: letter,
                max: (max > 0).then_some(max << 20),
            })
        })
        .collect()
}

/// How far the page files, `now` bytes together, can still grow. None when a drive's room can't be read.
#[cfg_attr(not(windows), allow(dead_code))]
fn growth(files: &[PageFile], now: u64, room: impl Fn(char) -> Option<u64>) -> Option<Growth> {
    let mut drives: Vec<char> = files.iter().map(|f| f.drive).collect();
    drives.sort_unstable();
    drives.dedup();
    if drives.is_empty() {
        return Some(Growth {
            left: 0,
            full_drive: None,
            managed: room('C').unwrap_or(0),
        });
    }
    let mut free = 0;
    for drive in drives {
        free += room(drive)?;
    }
    if let Some(managed) = files.iter().find(|f| f.max.is_none()) {
        return Some(Growth {
            left: free,
            full_drive: Some(managed.drive),
            managed: free,
        });
    }
    let left = files
        .iter()
        .filter_map(|f| f.max)
        .sum::<u64>()
        .saturating_sub(now);
    Some(Growth {
        left: left.min(free),
        full_drive: files.first().filter(|_| free < left).map(|f| f.drive),
        managed: free,
    })
}

/// The shortage for `game` with `free` bytes left to reserve and `ram` bytes of physical memory free; `more` is
/// only asked when `free` alone is too little.
#[cfg_attr(not(windows), allow(dead_code))]
fn shortage(
    game: GameId,
    free: u64,
    ram: u64,
    before: Option<&Shortage>,
    more: impl FnOnce() -> Option<Growth>,
) -> Option<Shortage> {
    let before = before.filter(|b| b.game == game);
    let need = need(game)? + before.map_or(0, |_| MARGIN);
    if free >= need {
        return None;
    }
    let growth = more()?;
    if free.saturating_add(growth.left) >= need {
        return None;
    }
    let ram_free = RAM_FREE - before.filter(|b| b.page_file).map_or(0, |_| MARGIN);
    let mends = growth.full_drive.is_some() || free.saturating_add(growth.managed) >= need;
    Some(Shortage {
        game,
        full_drive: growth.full_drive,
        page_file: ram >= ram_free && mends,
    })
}

/// The shortage for `game` at the moment, None when there is enough or it can't be told; `before` is the last
/// answer.
#[cfg(windows)]
pub fn now(game: GameId, before: Option<&Shortage>) -> Option<Shortage> {
    use crate::platform::{disk, registry};

    const KEY: &str = r"HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\Memory Management";
    let status = super::live_memory::status()?;
    shortage(game, status.avail_page_file, status.avail_phys, before, || {
        let key = registry::read(KEY, registry::Ask::default())?;
        let list = |name| match key.value(name) {
            Some(registry::Data::MultiSz(items)) => Some(items.clone()),
            _ => None,
        };
        let files = page_files(
            &list("PagingFiles")?,
            &list("ExistingPageFiles").unwrap_or_default(),
        )?;
        let used = status.total_page_file.saturating_sub(status.total_phys);
        growth(&files, used, |drive| {
            disk::free_space(std::path::Path::new(&format!(r"{drive}:\")))
        })
    })
}

#[cfg(not(windows))]
pub fn now(_: GameId, _: Option<&Shortage>) -> Option<Shortage> {
    None
}

#[cfg(test)]
mod tests {
    use super::*;

    fn files(set: &[&str], existing: &[&str]) -> Option<Vec<PageFile>> {
        let own = |l: &[&str]| l.iter().map(|s| (*s).to_owned()).collect::<Vec<_>>();
        page_files(&own(set), &own(existing))
    }

    fn file(drive: char, max: Option<u64>) -> PageFile {
        PageFile { drive, max }
    }

    #[test]
    fn a_page_file_windows_manages_is_on_the_drive_it_exists_on() {
        assert_eq!(
            files(&[r"?:\pagefile.sys"], &[r"\??\D:\pagefile.sys"]),
            Some(vec![file('D', None)])
        );
        assert_eq!(files(&[r"?:\pagefile.sys"], &[]), Some(vec![file('C', None)]));
        assert_eq!(files(&[r"c:\pagefile.sys 0 0"], &[]), Some(vec![file('C', None)]));
    }

    #[test]
    fn a_page_file_with_set_sizes_ends_at_its_maximum() {
        assert_eq!(
            files(&[r"C:\pagefile.sys 4096 8192", r"E:\pagefile.sys 0 0"], &[]),
            Some(vec![file('C', Some(8 * GB)), file('E', None)])
        );
        assert_eq!(files(&[""], &[]), Some(vec![]));
        assert_eq!(files(&["pagefile"], &[]), None);
        assert_eq!(files(&[r"C:\pagefile.sys 1 x"], &[]), None);
    }

    fn grows(left: u64, full_drive: Option<char>, managed: u64) -> Option<Growth> {
        Some(Growth {
            left,
            full_drive,
            managed,
        })
    }

    #[test]
    fn a_page_file_grows_into_the_room_on_its_drive() {
        let room = |_| Some(5 * GB);
        assert_eq!(
            growth(&[file('C', None)], 8 * GB, room),
            grows(5 * GB, Some('C'), 5 * GB)
        );
        assert_eq!(growth(&[file('C', None)], 8 * GB, |_| None), None);
    }

    #[test]
    fn a_page_file_with_set_sizes_grows_to_its_maximum_only() {
        let set = [file('C', Some(8 * GB))];
        let roomy = |_| Some(90 * GB);
        assert_eq!(growth(&set, 8 * GB, roomy), grows(0, None, 90 * GB));
        assert_eq!(growth(&set, 2 * GB, roomy), grows(6 * GB, None, 90 * GB));
        assert_eq!(growth(&set, 2 * GB, |_| Some(GB)), grows(GB, Some('C'), GB));
    }

    #[test]
    fn no_page_file_cannot_grow_until_windows_manages_one() {
        assert_eq!(growth(&[], 0, |_| Some(90 * GB)), grows(0, None, 90 * GB));
        assert_eq!(growth(&[], 0, |_| None), grows(0, None, 0));
    }

    #[test]
    fn enough_memory_never_looks_at_the_page_file() {
        let asked = std::cell::Cell::new(false);
        let more = || {
            asked.set(true);
            grows(0, None, 0)
        };
        assert_eq!(shortage(GameId::F1_25, 13 * GB, GB, None, more), None);
        assert!(!asked.get());
    }

    #[test]
    fn a_page_file_with_room_to_grow_is_no_shortage() {
        let more = || grows(60 * GB, Some('C'), 60 * GB);
        assert_eq!(shortage(GameId::F1_25, 2 * GB, GB, None, more), None);
    }

    fn short(full_drive: Option<char>, page_file: bool) -> Shortage {
        Shortage {
            game: GameId::F1_25,
            full_drive,
            page_file,
        }
    }

    #[test]
    fn a_full_drive_and_a_fixed_page_file_are_told_apart() {
        let with = |ram, more: Option<Growth>| shortage(GameId::F1_25, 8 * GB, ram, None, || more);
        let full = grows(4 * GB, Some('C'), 4 * GB);
        assert_eq!(with(GB, full), Some(short(Some('C'), false)));
        assert_eq!(with(8 * GB, full), Some(short(Some('C'), true)));
        assert_eq!(with(GB, grows(0, None, 90 * GB)), Some(short(None, false)));
    }

    #[test]
    fn a_small_fixed_page_file_is_named_while_memory_is_free() {
        let with = |ram, managed| shortage(GameId::F1_25, 12 * GB, ram, None, || grows(0, None, managed));
        assert_eq!(with(12 * GB, 90 * GB), Some(short(None, true)));
        assert_eq!(with(3 * GB, 90 * GB), Some(short(None, true)));
        assert_eq!(with(2 * GB, 90 * GB), Some(short(None, false)));
        assert_eq!(
            with(12 * GB, GB / 2),
            Some(short(None, false)),
            "Windows managing it on a full drive wouldn't help"
        );
    }

    #[test]
    fn what_is_named_does_not_flip_around_the_limit() {
        let after = |before: &Shortage, ram| {
            shortage(GameId::F1_25, 8 * GB, ram, Some(before), || {
                grows(0, None, 90 * GB)
            })
            .map(|s| s.page_file)
        };
        assert_eq!(after(&short(None, true), 2 * GB), Some(true));
        assert_eq!(after(&short(None, true), 2 * GB - 1), Some(false));
        assert_eq!(after(&short(None, false), 3 * GB - 1), Some(false));
    }

    #[test]
    fn what_cannot_be_read_is_no_shortage() {
        assert_eq!(shortage(GameId::F1_25, GB, GB, None, || None), None);
    }

    #[test]
    fn each_game_has_its_own_need() {
        let left = |game, free| shortage(game, free, GB, None, || grows(0, None, 0)).is_some();
        assert!(left(GameId::F1_25, 8 * GB));
        assert!(!left(GameId::F1Manager24, 8 * GB));
        assert!(left(GameId::F1Manager24, 2 * GB));
        assert!(!left(GameId::Overcooked2, 0));
    }

    #[test]
    fn the_shortage_stays_until_a_gigabyte_more_is_free() {
        let before = short(None, false);
        let after = |game, free| shortage(game, free, GB, Some(&before), || grows(0, None, 0)).is_some();
        assert!(after(GameId::F1_25, 13 * GB));
        assert!(!after(GameId::F1_25, 14 * GB));
        assert!(!after(GameId::F1Manager24, 3 * GB));
    }
}
