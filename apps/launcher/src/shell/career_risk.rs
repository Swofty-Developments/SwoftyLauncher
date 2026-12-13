//! Careers that race a track whose addon is off: before Play starts a side game with such a career in its saves, the
//! launcher asks the player to turn the addon on or play anyway, and turning such an addon off warns.

use gpui_kit::component::WindowExt;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::dialog::DialogFooter;
use gpui_kit::*;
use swofty_core::games::{CareerAtRisk, Launch};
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

impl Shell {
    /// Asks the player before Play starts the side game for `opening` while `risks` race a track whose addon is off:
    /// turn that addon on and play, or play anyway.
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
        let text = [
            careers_text(&risks),
            tr("Your other careers are fine.").to_owned(),
        ]
        .join("\n\n");
        let addons = addons_of(&risks);
        let shell = cx.entity().downgrade();
        window.open_alert_dialog(cx, move |alert, _, _| {
            let mut footer = DialogFooter::new().justify_end().gap(px(8.));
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

    use super::{addons_of, careers_text};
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
        }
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
