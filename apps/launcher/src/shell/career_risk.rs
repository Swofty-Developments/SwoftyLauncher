//! Careers that race a track whose addon is off: before Play starts a side game with such a career in its saves, the
//! launcher asks the player to turn the addon on, put a stock track back on that round, or play anyway, and turning
//! such an addon off warns.

use std::sync::Arc;

use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::dialog::DialogFooter;
use gpui_kit::component::{Icon, WindowExt, h_flex, v_flex};
use gpui_kit::*;
use swofty_core::games::{CareerAtRisk, CareerMigration, Launch};
use swofty_i18n::{tr, trf, trn};

use super::Shell;
use super::games::Opening;
use super::notices::{Notification, Notify};
use crate::ui::scale::px;
use crate::ui::theme::{Palette, palette};
use crate::ui::{before_after, career_card, pill, thumb, track_tile};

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

/// The most careers the Play question lists before it counts the rest.
const RISKS_SHOWN: usize = 4;

/// An addon as a chip with its track picture and whether it is on.
fn addon_tile(name: &str, photo: Option<Arc<Image>>, on: bool, p: Palette) -> Div {
    h_flex()
        .gap(px(10.))
        .items_center()
        .p(px(8.))
        .flex_1()
        .min_w_0()
        .rounded(px(8.))
        .border_1()
        .border_color(if on { p.success } else { p.border_variant })
        .bg(p.background)
        .child(thumb(photo, 72., 44., p))
        .child(
            v_flex()
                .min_w_0()
                .gap(px(2.))
                .child(
                    div()
                        .text_size(px(13.))
                        .font_weight(FontWeight::MEDIUM)
                        .truncate()
                        .child(name.to_owned()),
                )
                .child(match on {
                    true => pill(tr("On").to_owned(), p.success, p),
                    false => pill(tr("Off").to_owned(), p.warning, p),
                }),
        )
}

/// One thing the player can do: what changes as `before` to `after`, a line about it, and its button.
fn option_row(before: Div, after: Div, note: &'static str, button: AnyElement, p: Palette) -> AnyElement {
    v_flex()
        .gap(px(8.))
        .p(px(10.))
        .rounded(px(10.))
        .border_1()
        .border_color(p.border_variant)
        .bg(p.surface)
        .child(before_after(before, after, p))
        .child(
            h_flex()
                .gap(px(10.))
                .items_center()
                .child(
                    div()
                        .flex_1()
                        .min_w_0()
                        .text_size(px(12.))
                        .text_color(p.text_muted)
                        .child(note),
                )
                .child(button),
        )
        .into_any_element()
}

/// A career at risk: the save it is in, and the round it races on the track that is off.
fn risk_card(r: &CareerAtRisk, photo: Option<Arc<Image>>, p: Palette) -> AnyElement {
    let track = r.track.clone().unwrap_or_else(|| slot_words(&r.slot));
    let (name, save) = match r.career.rsplit_once(" (") {
        Some((name, save)) => (name.to_owned(), Some(save.trim_end_matches(')').to_owned())),
        None => (r.career.clone(), None),
    };
    h_flex()
        .gap(px(10.))
        .items_center()
        .child(career_card(name, save, 220., p))
        .child(track_tile(
            &track,
            photo,
            r.round,
            tr("Next season"),
            Some((tr("Off"), p.warning)),
            p,
        ))
        .into_any_element()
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
        let art = crate::features::save_editor::addon_art(&self.store.root);
        let p = palette(cx);
        let shell = cx.entity().downgrade();
        window.open_alert_dialog(cx, move |alert, _, _| {
            let mut footer = DialogFooter::new().justify_end().flex_wrap().gap(px(8.));
            let mut options: Vec<AnyElement> = Vec::new();
            for (n, back) in backs.iter().enumerate() {
                let Some(launch) = launch else {
                    break;
                };
                let (shell, opening, picked) = (shell.clone(), opening.clone(), back.clone());
                let off = back
                    .risks
                    .first()
                    .and_then(|r| r.track.clone())
                    .unwrap_or_default();
                let photo = back
                    .risks
                    .first()
                    .and_then(|r| r.addon.as_ref())
                    .and_then(|(id, _)| art.get(id))
                    .and_then(|(_, photo)| photo.clone());
                let button = Button::new(SharedString::from(format!("careers-back-{n}")))
                    .label(trf!(
                        "Put {track} back in round {round}",
                        track = back.track,
                        round = back.round
                    ))
                    .on_click(move |_, window, cx| {
                        window.close_dialog(cx);
                        let (opening, back) = (opening.clone(), picked.clone());
                        shell
                            .update(cx, |s, cx| s.put_back_careers(launch, opening, back, window, cx))
                            .ok();
                    });
                let button = match addons.is_empty() {
                    true => button.primary(),
                    false => button.outline(),
                };
                let before = track_tile(&off, photo, Some(back.round), "", Some((tr("Off"), p.warning)), p);
                let after = track_tile(&back.track, None, Some(back.round), "", None, p);
                options.push(option_row(
                    before,
                    after,
                    tr("Saves are backed up first"),
                    button.into_any_element(),
                    p,
                ));
            }
            for (n, (id, name)) in addons.iter().enumerate() {
                let (shell, opening, id) = (shell.clone(), opening.clone(), id.clone());
                let photo = art.get(&id).and_then(|(_, photo)| photo.clone());
                let button = Button::new(SharedString::from(format!("careers-on-{n}")))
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
                    });
                let before = addon_tile(name, photo.clone(), false, p);
                let after = addon_tile(name, photo, true, p);
                options.push(option_row(
                    before,
                    after,
                    tr("Nothing in the save changes"),
                    button.into_any_element(),
                    p,
                ));
            }
            let (anyway, opening) = (shell.clone(), opening.clone());
            footer = footer
                .child(
                    Button::new("careers-cancel")
                        .ghost()
                        .label(tr("Cancel"))
                        .on_click(|_, window, cx| window.close_dialog(cx)),
                )
                .child(
                    Button::new("careers-play-anyway")
                        .warning()
                        .label(tr("Play anyway"))
                        .on_click(move |_, window, cx| {
                            window.close_dialog(cx);
                            let opening = opening.clone();
                            anyway
                                .update(cx, |s, cx| s.start_side_with(opening, false, true, window, cx))
                                .ok();
                        }),
                );
            let shown = risks.iter().take(RISKS_SHOWN);
            let more = risks.len().saturating_sub(RISKS_SHOWN);
            let cards: Vec<AnyElement> = shown
                .map(|r| {
                    let photo = r
                        .addon
                        .as_ref()
                        .and_then(|(id, _)| art.get(id))
                        .and_then(|(_, photo)| photo.clone());
                    risk_card(r, photo, p)
                })
                .collect();
            alert
                .width(px(640.))
                .title(tr("A career races a track that is off"))
                .child(
                    v_flex()
                        .gap(px(14.))
                        .child(v_flex().gap(px(8.)).children(cards).children((more > 0).then(|| {
                            div().text_size(px(12.)).text_color(p.text_muted).child(trn(
                                more,
                                "and {count} more career",
                                "and {count} more careers",
                            ))
                        })))
                        .child(v_flex().gap(px(8.)).children(options))
                        .child(
                            h_flex()
                                .gap(px(8.))
                                .items_center()
                                .child(
                                    Icon::new(IconName::TriangleAlert)
                                        .size(px(14.))
                                        .text_color(p.warning),
                                )
                                .child(
                                    div()
                                        .text_size(px(12.))
                                        .text_color(p.text_muted)
                                        .child(tr("Playing anyway crashes the game at that weekend.")),
                                ),
                        ),
                )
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
