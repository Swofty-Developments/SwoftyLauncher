//! `swofty car-export`: the editor's car folder made from the player's own F1 25, as plain files the editor reads
//! from `/cars/...`. Nothing in the game folder is written.

pub mod archive;
pub mod driver;
pub mod fonts;
pub mod index;
pub mod kits;
pub mod modding;
pub mod model;
pub mod myteam;
pub mod run;
pub mod sheets;
pub mod stamp;
pub mod teams;
pub mod tyres;
pub mod wheel;
pub mod wing;

pub use run::{Event, stock};

#[cfg(test)]
mod tests;
