//! Careers that race a track whose addon is off: before Play starts a side game with such a career in its saves, the
//! launcher asks the player to turn the addon on, put a stock track back on that round, or play anyway, and turning
//! such an addon off warns.

use gpui_kit::component::WindowExt;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::dialog::DialogFooter;
use gpui_kit::*;
use swofty_core::games::{CareerAtRisk, CareerMigration, Launch};
use swofty_i18n::{tr, trf};

use super::Shell;
use super::games::Opening;
use super::notices::{Notification, Notify};
use crate::ui::scale::px;

/// A slot key in words: `paul_ricard` is "Paul Ricard".
fn slot_words(key: &str) -> String {
    key.split('_')
        .map(|w| {
            let mut c = w.chars();
            c.next()
                .map(|f| f.to_uppercase().chain(c).collect())
                .unwrap_or_default()
        })
        .collect::<Vec<String>>()
        .join(" ")
}

/// What the player reads about `risks`, a paragraph each.
pub(crate) fn careers_text(risks: &[CareerAtRisk]) -> String {
    risks
        .iter()
        .map(|r| {
            let career = r.career.as_str();
            match (&r.track, r.round) {
                (Some(track), Some(round)) => trf!(
                    "{career} races {track} in round {round}, which is off. Loading that career would crash at that weekend.",
                    career = career,
                    track = track,
                    round = round
                ),
                (Some(track), None) => trf!(
                    "{career} races {track} next season, which is off. That career would crash when it reaches that weekend.",
                    career = career,
                    track = track
                ),
                (None, Some(round)) => trf!(
                    "{career} races a custom track in the {slot} slot in round {round}, and no addon you have fills that slot. Loading that career would crash at that weekend.",
                    career = career,
                    slot = slot_words(&r.slot),
                    round = round
                ),
                (None, None) => trf!(
                    "{career} races a custom track in the {slot} slot next season, and no addon you have fills that slot. That career would crash when it reaches that weekend.",
                    career = career,
                    slot = slot_words(&r.slot)
                ),
            }
        })
        .collect::<Vec<String>>()
        .join("\n\n")
}

/// The addons that are off and fill a slot one of `risks` races in, by id and name, each once.
fn addons_of(risks: &[CareerAtRisk]) -> Vec<(String, String)> {
    let mut out: Vec<(String, String)> = Vec::new();
    for a in risks.iter().filter_map(|r| r.addon.clone()) {
        if !out.contains(&a) {
            out.push(a);
        }
    }
    out
}

/// The careers one stock track can go back into, on one round: what one [Put <track> back in round N] button changes.
#[derive(Debug, Clone, PartialEq, Eq)]
struct Back {
    track: String,
    round: i64,
    risks: Vec<CareerAtRisk>,
}

/// The rounds of `risks` a stock track can go back on, the careers with the same track and round together.
fn backs_of(risks: &[CareerAtRisk]) -> Vec<Back> {
    let mut out: Vec<Back> = Vec::new();
    for r in risks {
        let (Some(track), Some(round)) = (r.back.clone(), r.round) else {
            continue;
        };
        match out.iter_mut().find(|b| b.track == track && b.round == round) {
            Some(b) => b.risks.push(r.clone()),
            None => out.push(Back {
                track,
                round,
                risks: vec![r.clone()],
            }),
        }
    }
    out
}

impl Shell {
    /// Asks the player before Play starts the side game for `opening` while `risks` race a track whose addon is off:
    /// turn that addon on and play, put a stock track back on that round and play, or play anyway.
    pub(super) fn ask_careers(
        &mut self,
        opening: Opening,
        risks: Vec<CareerAtRisk>,
        window: &mut Window,
        cx: &mut Context<Self>,
    ) {
        crate::app::app_log::note(&format!(
            "play: {} career(s) race a track whose addon is off; asking",
            risks.len()
        ));
        let addons = addons_of(&risks);
        let launch = self.games.side().and_then(|s| s.def.launch);
        let backs = match launch {
            Some(_) => backs_of(&risks),
            None => Vec::new(),
        };
        let mut text = vec![careers_text(&risks)];
        if !backs.is_empty() {
            text.push(
                tr("Putting a stock track back changes only that round of the save, which is backed up first.")
                    .to_owned(),
            );
        }
        text.push(tr("Your other careers are fine.").to_owned());
        let text = text.join("\n\n");
        let shell = cx.entity().downgrade();
        window.open_alert_dialog(cx, move |alert, _, _| {
            let mut footer = DialogFooter::new().justify_end().flex_wrap().gap(px(8.));
            for (n, back) in backs.iter().enumerate() {
                let Some(launch) = launch else {
                    break;
                };
                let (shell, opening, back) = (shell.clone(), opening.clone(), back.clone());
                let button = Button::new(SharedString::from(format!("careers-back-{n}")))
                    .label(trf!(
                        "Put {track} back in round {round}",
                        track = back.track,
                        round = back.round
                    ))
                    .on_click(move |_, window, cx| {
                        window.close_dialog(cx);
                        let (opening, back) = (opening.clone(), back.clone());
                        shell
                            .update(cx, |s, cx| s.put_back_careers(launch, opening, back, window, cx))
                            .ok();
                    });
                footer = footer.child(match addons.is_empty() {
                    true => button.primary(),
                    false => button.outline(),
                });
            }
            for (n, (id, name)) in addons.iter().enumerate() {
                let (shell, opening, id) = (shell.clone(), opening.clone(), id.clone());
                footer = footer.child(
                    Button::new(SharedString::from(format!("careers-on-{n}")))
                        .primary()
                        .label(trf!("Turn {addon} on", addon = name))
                        .on_click(move |_, window, cx| {
                            window.close_dialog(cx);
                            let opening = opening.clone();
                            shell
                                .update(cx, |s, cx| {
                                    s.set_side_addon(&id, true, window, cx);
                                    s.start_side_with(opening, false, false, window, cx);
                                })
                                .ok();
                        }),
                );
            }
            let (anyway, opening) = (shell.clone(), opening.clone());
            footer = footer
                .child(
                    Button::new("careers-play-anyway")
                        .outline()
                        .label(tr("Play anyway"))
                        .on_click(move |_, window, cx| {
                            window.close_dialog(cx);
                            let opening = opening.clone();
                            anyway
                                .update(cx, |s, cx| s.start_side_with(opening, false, true, window, cx))
                                .ok();
                        }),
                )
                .child(
                    Button::new("careers-cancel")
                        .ghost()
                        .label(tr("Cancel"))
                        .on_click(|_, window, cx| window.close_dialog(cx)),
                );
            alert
                .width(px(560.))
                .title(tr("A career races a track that is off"))
                .description(text.clone())
                .footer(footer)
        });
    }

    /// Puts `back`'s stock track on its round in each of its careers' saves, off the UI thread, then starts the side
    /// game for `opening` again, which asks about any career still at risk.
    fn put_back_careers(
        &mut self,
        launch: &'static dyn Launch,
        opening: Opening,
        back: Back,
        window: &mut Window,
        cx: &mut Context<Self>,
    ) {
        let root = self.store.root.clone();
        cx.spawn_in(window, async move |this, cx| {
            let risks = back.risks.clone();
            let failed: Option<String> = cx
                .background_executor()
                .spawn(async move {
                    risks.iter().find_map(|r| {
                        launch
                            .put_back(&root, r)
                            .err()
                            .map(|e| format!("{}: {e}", r.career))
                    })
                })
                .await;
            this.update_in(cx, |this, window, cx| match failed {
                Some(e) => {
                    crate::app::app_log::action("put a stock track back in a career").failed(&e);
                    window.notify(
                        Notification::error(e).title(trf!("Couldn't put {track} back", track = back.track)),
                        cx,
                    );
                }
                None => {
                    crate::app::app_log::note(&format!(
                        "play: put {} back in round {} of {} career save(s)",
                        back.track,
                        back.round,
                        back.risks.len()
                    ));
                    window.notify(
                        Notification::success(trf!(
                            "{track} is back in round {round}. The saves it replaced are kept in the backups.",
                            track = back.track,
                            round = back.round
                        )),
                        cx,
                    );
                    this.start_side_with(opening, false, false, window, cx);
                }
            })
            .ok();
        })
        .detach();
    }

    /// Asks which track a career's rounds in a free stock slot were, when more than one addon had the slot, before Play
    /// starts the side game for `opening`: one career at a time, then Play starts again and asks about the next. The
    /// answer moves the career's rounds and records to that track's id after a backup.
    pub(super) fn ask_migration(
        &mut self,
        opening: Opening,
        found: Vec<CareerMigration>,
        window: &mut Window,
        cx: &mut Context<Self>,
    ) {
        let Some(launch) = self.games.side().and_then(|s| s.def.launch) else {
            return;
        };
        let Some(career) = found.into_iter().next() else {
            return;
        };
        crate::app::app_log::note(&format!(
            "play: asking which track {}'s {} rounds were",
            career.career, career.slot_name
        ));
        let text = trf!(
            "{career} has rounds at {slot} from a track addon of the old kind. Which track were they? The save is backed up first.",
            career = career.career,
            slot = career.slot_name
        );
        let shell = cx.entity().downgrade();
        window.open_alert_dialog(cx, move |alert, _, _| {
            let mut footer = DialogFooter::new().justify_end().flex_wrap().gap(px(8.));
            for (n, choice) in career.choices.iter().enumerate().filter(|(_, c)| c.on) {
                let (shell, opening, key, slot, to) = (
                    shell.clone(),
                    opening.clone(),
                    career.key.clone(),
                    career.slot,
                    choice.to,
                );
                footer = footer.child(
                    Button::new(SharedString::from(format!("migrate-{n}")))
                        .primary()
                        .label(choice.name.clone())
                        .on_click(move |_, window, cx| {
                            window.close_dialog(cx);
                            let (opening, key) = (opening.clone(), key.clone());
                            shell
                                .update(cx, |s, cx| {
                                    s.migrate_careers(launch, opening, vec![(key, slot, to)], window, cx)
                                })
                                .ok();
                        }),
                );
            }
            let (anyway, opening) = (shell.clone(), opening.clone());
            footer = footer
                .child(
                    Button::new("migrate-play-anyway")
                        .outline()
                        .label(tr("Play anyway"))
                        .on_click(move |_, window, cx| {
                            window.close_dialog(cx);
                            let opening = opening.clone();
                            anyway
                                .update(cx, |s, cx| s.start_side_with(opening, false, true, window, cx))
                                .ok();
                        }),
                )
                .child(
                    Button::new("migrate-cancel")
                        .ghost()
                        .label(tr("Cancel"))
                        .on_click(|_, window, cx| window.close_dialog(cx)),
                );
            alert
                .width(px(560.))
                .title(tr("Which track were these rounds?"))
                .description(text.clone())
                .footer(footer)
        });
    }

    /// Moves the careers `answers` name, off the UI thread, then starts the side game for `opening` again.
    fn migrate_careers(
        &mut self,
        launch: &'static dyn Launch,
        opening: Opening,
        answers: Vec<(String, i64, i64)>,
        window: &mut Window,
        cx: &mut Context<Self>,
    ) {
        let root = self.store.root.clone();
        cx.spawn_in(window, async move |this, cx| {
            let done = cx
                .background_executor()
                .spawn(async move { launch.migrate_careers(&root, &answers) })
                .await;
            this.update_in(cx, |this, window, cx| match done {
                Ok(lines) => {
                    lines
                        .iter()
                        .for_each(|l| crate::app::app_log::note(&format!("play: {l}")));
                    this.start_side_with(opening, false, false, window, cx);
                }
                Err(e) => {
                    crate::app::app_log::action("move a career to its track's own id").failed(&e);
                    window.notify(
                        Notification::error(e.to_string()).title(tr("Couldn't move the career")),
                        cx,
                    );
                }
            })
            .ok();
        })
        .detach();
    }

    /// After the side game's addon `id` is turned off: warns when a career races a track only it has. The game may be
    /// running with that career, so a warning is all there is to do.
    pub(super) fn warn_careers(
        &mut self,
        launch: &'static dyn Launch,
        id: &str,
        window: &mut Window,
        cx: &mut Context<Self>,
    ) {
        let root = self.store.root.clone();
        let id = id.to_owned();
        cx.spawn_in(window, async move |_, cx| {
            let risks: Vec<CareerAtRisk> = cx
                .background_executor()
                .spawn(async move { launch.careers_at_risk(&root) })
                .await
                .into_iter()
                .filter(|r| r.addon.as_ref().is_some_and(|a| a.0 == id))
                .collect();
            if risks.is_empty() {
                return;
            }
            cx.update(|window, cx| {
                window.notify(
                    Notification::warning(careers_text(&risks)).title(tr("A career races this track")),
                    cx,
                );
            })
            .ok();
        })
        .detach();
    }
}

#[cfg(test)]
mod tests {
    use std::path::PathBuf;

    use super::{Back, addons_of, backs_of, careers_text};
    use swofty_core::games::CareerAtRisk;

    fn risk(career: &str, round: Option<i64>, addon: bool) -> CareerAtRisk {
        CareerAtRisk {
            career: career.into(),
            save: PathBuf::from(format!("/saves/{career}.sav")),
            slot: "paul_ricard".into(),
            track: addon.then(|| "Bahrain Reverse".to_owned()),
            addon: addon.then(|| {
                (
                    "swofty.f1m-bahrain-reverse".to_owned(),
                    "Bahrain Reverse".to_owned(),
                )
            }),
            round,
            races: vec![160],
            back: round.map(|_| "Bahrain".to_owned()),
        }
    }

    #[test]
    fn careers_a_stock_track_goes_back_into_on_one_round_share_a_button() {
        let risks = [
            risk("A (save1)", Some(1), true),
            risk("A (autosave)", Some(1), true),
            risk("B", Some(3), false),
            risk("C", None, false),
        ];
        assert_eq!(
            backs_of(&risks),
            vec![
                Back {
                    track: "Bahrain".into(),
                    round: 1,
                    risks: vec![risks[0].clone(), risks[1].clone()],
                },
                Back {
                    track: "Bahrain".into(),
                    round: 3,
                    risks: vec![risks[2].clone()],
                },
            ]
        );
    }

    #[test]
    fn each_career_at_risk_says_its_round_and_what_would_crash() {
        assert_eq!(
            careers_text(&[risk("A (save1)", Some(1), true), risk("B (save2)", None, false)]),
            "A (save1) races Bahrain Reverse in round 1, which is off. Loading that career would crash at that \
             weekend.\n\nB (save2) races a custom track in the Paul Ricard slot next season, and no addon you have \
             fills that slot. That career would crash when it reaches that weekend."
        );
    }

    #[test]
    fn an_addon_two_careers_need_is_offered_once() {
        let risks = [
            risk("A", Some(1), true),
            risk("B", Some(3), true),
            risk("C", None, false),
        ];
        assert_eq!(
            addons_of(&risks),
            vec![(
                "swofty.f1m-bahrain-reverse".to_owned(),
                "Bahrain Reverse".to_owned()
            )]
        );
    }
}
