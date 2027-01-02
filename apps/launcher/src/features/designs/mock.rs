//! The designs list under `SWOFTY_SOCIAL_MOCK` in a debug build: made-up designs so the section draws without a
//! server. They have no pictures; their cards show the placeholder.

use swofty_core::games::f1_25::designs::{Car, Design, Kind, Page};
use swofty_core::online::server::listing::Uploader;

type Made = (
    &'static str,
    &'static str,
    &'static str,
    &'static str,
    &'static [Kind],
    u64,
    u64,
);

const MADE: &[Made] = &[
    (
        "7c1e0a9b4d21",
        "Cobalt Dawn",
        "F1 25 car",
        "2025",
        &[Kind::Livery, Kind::Wing],
        412,
        37,
    ),
    (
        "3fa2c81e0b77",
        "Night Run",
        "F1 25 car",
        "2025",
        &[Kind::Livery],
        268,
        21,
    ),
    (
        "9d0b4e6a12c3",
        "Gold Trim Wheel",
        "F1 25 car",
        "2024",
        &[Kind::Wheel, Kind::Display],
        190,
        12,
    ),
    (
        "a5e7d2f09b64",
        "Wet Weather Parts",
        "F1 25 car",
        "2024",
        &[Kind::Parts],
        77,
        5,
    ),
];

pub(super) fn designs() -> Vec<Design> {
    MADE.iter()
        .map(|(id, name, car, season, kinds, downloads, stars)| Design {
            schema: 1,
            game: "f1_25".into(),
            id: (*id).into(),
            version: 1,
            name: (*name).into(),
            description: "Two colours, one stripe.".into(),
            car: Car {
                id: "f1-25".into(),
                name: (*car).into(),
                season: Some((*season).into()),
            },
            kinds: kinds.to_vec(),
            uploader: Uploader {
                id: "mock".into(),
                name: "jordi".into(),
                avatar: None,
            },
            uploaded: "2026-12-10T19:02:00Z".into(),
            updated: "2026-12-10T19:02:00Z".into(),
            downloads: *downloads,
            stars: *stars,
            size: 0,
            sha256: String::new(),
            thumbnail: None,
            ..Design::default()
        })
        .collect()
}

pub(super) fn page() -> Page {
    let list = designs();
    let total = list.len() as u64;
    Page { designs: list, total }
}
