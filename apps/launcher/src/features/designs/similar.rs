//! Which other designs a design's page offers: the same player's, and those most like it.

use std::cmp::Reverse;
use std::collections::HashSet;

use swofty_core::games::f1_25::designs::Design;

const SAME_CAR: u32 = 60;
const SAME_SEASON: u32 = 10;
/// For what both change, by how much of what either changes it is.
const SAME_KINDS: u32 = 40;

/// How alike two designs are. The same car counts most, then changing the same things, then the season.
fn likeness(a: &Design, b: &Design) -> u32 {
    let (of, other) = (a.known_kinds(), b.known_kinds());
    let both = of.iter().filter(|k| other.contains(k)).count();
    let either = of.len() + other.len() - both;
    let kinds = (SAME_KINDS as usize * both).checked_div(either).unwrap_or(0) as u32;
    let car = if !a.car.id.is_empty() && a.car.id == b.car.id {
        SAME_CAR
    } else {
        0
    };
    let season = if a.car.season.is_some() && a.car.season == b.car.season {
        SAME_SEASON
    } else {
        0
    };
    car + season + kinds
}

/// What players think of a design, to order equally alike ones. A star says more than a download.
fn liked(d: &Design) -> u64 {
    d.downloads.saturating_add(d.stars.saturating_mul(10))
}

fn others<'a>(of: &Design, pool: &[&'a Design]) -> Vec<&'a Design> {
    let mut seen = HashSet::from([of.id.clone()]);
    pool.iter()
        .copied()
        .filter(|d| seen.insert(d.id.clone()))
        .collect()
}

/// The most liked other designs by the player who made `of`.
pub(super) fn by_same<'a>(of: &Design, pool: &[&'a Design], most: usize) -> Vec<&'a Design> {
    let mut found = others(of, pool);
    found.retain(|d| !of.uploader.id.is_empty() && d.uploader.id == of.uploader.id);
    found.sort_by_key(|d| Reverse(liked(d)));
    found.truncate(most);
    found
}

/// The designs of `pool` most like `of`, the most liked first among equally alike ones, without those in `shown`.
pub(super) fn similar<'a>(
    of: &Design,
    pool: &[&'a Design],
    shown: &[&Design],
    most: usize,
) -> Vec<&'a Design> {
    let mut found = others(of, pool);
    found.retain(|d| !shown.iter().any(|s| s.id == d.id));
    found.sort_by_key(|d| Reverse((likeness(of, d), liked(d))));
    found.truncate(most);
    found
}

#[cfg(test)]
mod tests {
    use swofty_core::games::f1_25::designs::{Design, Kind};

    use super::{by_same, similar};

    fn design(id: &str, car: &str, season: &str, kinds: &[Kind], by: &str, downloads: u64) -> Design {
        let mut d = Design {
            id: id.into(),
            kinds: kinds.to_vec(),
            downloads,
            ..Design::default()
        };
        d.car.id = car.into();
        d.car.season = Some(season.into());
        d.uploader.id = by.into();
        d
    }

    fn ids(found: Vec<&Design>) -> Vec<&str> {
        found.into_iter().map(|d| d.id.as_str()).collect()
    }

    #[test]
    fn the_same_car_comes_first_then_the_same_changes_then_the_most_liked() {
        let of = design("of", "haas26", "2026", &[Kind::Livery], "ana", 1);
        let wheel = design("wheel", "haas26", "2026", &[Kind::Wheel], "ben", 1);
        let livery = design("livery", "haas26", "2026", &[Kind::Livery], "ben", 1);
        let other = design("other", "ferrari26", "2026", &[Kind::Livery], "cal", 5);
        let liked = design("liked", "ferrari26", "2026", &[Kind::Livery], "cal", 900);
        let far = design("far", "ferrari25", "2025", &[Kind::Driver], "cal", 9000);
        let pool = [&far, &other, &of, &wheel, &liked, &livery, &liked];
        assert_eq!(
            ids(similar(&of, &pool, &[], 9)),
            ["livery", "wheel", "liked", "other", "far"]
        );
        assert_eq!(ids(similar(&of, &pool, &[&livery], 2)), ["wheel", "liked"]);
    }

    #[test]
    fn more_by_a_player_leaves_out_the_design_itself_and_nobodys() {
        let of = design("of", "haas26", "2026", &[], "ana", 1);
        let few = design("few", "haas26", "2026", &[], "ana", 2);
        let many = design("many", "haas26", "2026", &[], "ana", 3);
        let else_ = design("else", "haas26", "2026", &[], "ben", 4);
        let pool = [&of, &few, &else_, &many];
        assert_eq!(ids(by_same(&of, &pool, 9)), ["many", "few"]);
        let nobody = design("x", "haas26", "2026", &[], "", 1);
        assert!(by_same(&nobody, &[&nobody, &design("y", "", "", &[], "", 1)], 9).is_empty());
    }
}
