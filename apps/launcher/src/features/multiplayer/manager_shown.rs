//! What F1 Manager 2024's Multiplayer page shows beside the rooms: the teams' colours and logos, and the career saves
//! on this computer that a room can play.

use std::collections::HashMap;
use std::sync::Arc;

use gpui_kit::*;
use swofty_core::game::GameId;
use swofty_core::games::f1_manager_24::career::art::{Art, Wanted};
use swofty_core::games::f1_manager_24::saves;

use crate::app::app_log::note;
use crate::shell::Shell;

/// The ten Formula 1 teams' colours in a new career, by TeamID.
const TEAM_COLOURS: [(i64, u32); 10] = [
    (1, 0xe8002d),
    (2, 0xff8000),
    (3, 0x3671c6),
    (4, 0x27f4d2),
    (5, 0x2293d1),
    (6, 0x64c4ff),
    (7, 0xb6babd),
    (8, 0x6692ff),
    (9, 0x52e252),
    (10, 0x229971),
];

/// A Formula 1 team's colour, by TeamID; none for a team the career made.
pub(crate) fn team_colour(team: i64) -> Option<Hsla> {
    TEAM_COLOURS
        .iter()
        .find(|(id, _)| *id == team)
        .map(|(_, c)| rgb(*c).into())
}

#[derive(Default)]
pub(crate) struct Shown {
    /// The Formula 1 teams' logos from this computer's copy of the game, by TeamID; empty without a copy.
    pub(crate) logos: HashMap<i64, Arc<Image>>,
    logos_asked: bool,
    /// The career saves in the game's saves folder, newest first; none until they are read.
    pub(crate) saves: Option<Vec<saves::Listed>>,
    saves_reading: bool,
}

impl Shell {
    /// Reads the teams' logos once and this computer's career saves again, off the UI thread.
    pub(crate) fn manager_read_shown(&mut self, cx: &mut Context<Self>) {
        self.manager_read_logos(cx);
        self.manager_read_saves(cx);
    }

    /// Reads the teams' logos from the game's copy, once there is one.
    pub(crate) fn manager_read_logos(&mut self, cx: &mut Context<Self>) {
        if self.manager.shown.logos_asked {
            return;
        }
        let Some(dir) = self
            .games
            .side_of(GameId::F1Manager24)
            .and_then(|s| s.copy())
            .map(|c| c.dir.clone())
        else {
            return;
        };
        self.manager.shown.logos_asked = true;
        cx.spawn(async move |this, cx| {
            let read = cx
                .background_executor()
                .spawn(async move {
                    let wanted = Wanted {
                        teams: TEAM_COLOURS.iter().map(|(id, _)| *id).collect(),
                        ..Wanted::default()
                    };
                    Art::open(&dir).map(|art| art.pictures(&wanted).logos)
                })
                .await;
            this.update(cx, |this, cx| {
                match read {
                    Ok(logos) => {
                        this.manager.shown.logos = logos
                            .into_iter()
                            .map(|(id, png)| (id, Arc::new(Image::from_bytes(ImageFormat::Png, png))))
                            .collect();
                    }
                    Err(e) => note(&format!(
                        "multiplayer: F1 Manager 2024: no team logos from the game: {e}"
                    )),
                }
                cx.notify();
            })
            .ok();
        })
        .detach();
    }

    fn manager_read_saves(&mut self, cx: &mut Context<Self>) {
        if self.manager.shown.saves_reading || super::manager_preview::active() {
            return;
        }
        self.manager.shown.saves_reading = true;
        cx.spawn(async move |this, cx| {
            let listed = cx
                .background_executor()
                .spawn(async move {
                    let mut listed: Vec<saves::Listed> = saves::folder()
                        .map(|f| saves::list(&f))
                        .unwrap_or_default()
                        .into_iter()
                        .filter(|l| l.meta.is_some())
                        .collect();
                    listed.sort_by_key(|l| std::cmp::Reverse(l.modified));
                    listed
                })
                .await;
            this.update(cx, |this, cx| {
                this.manager.shown.saves_reading = false;
                this.manager.shown.saves = Some(listed);
                cx.notify();
            })
            .ok();
        })
        .detach();
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use core::prelude::v1::test;

    #[test]
    fn every_formula_1_team_has_a_colour_and_a_made_team_has_none() {
        assert!((1..=10).all(|team| team_colour(team).is_some()));
        assert!(team_colour(32).is_none());
    }
}
