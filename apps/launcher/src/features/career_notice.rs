//! The notice for saves whose season addon is off or not installed: one line for one season, a line that opens to
//! the list for several, one quiet line in the vanilla profile, and nothing once dismissed until another season is
//! affected.

use std::collections::BTreeSet;

use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::tooltip::Tooltip;
use gpui_kit::component::{h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::games::CareerWarning;
use swofty_i18n::{tr, trf, trn};

use crate::shell::Shell;
use crate::shell::notices::{Notification, Notify};
use crate::ui::Callout;
use crate::ui::scale::{Hit, px};
use crate::ui::theme::Palette;

const TEXT_MIN: f32 = 240.;
const LIST_MAX: f32 = 220.;
const SAVES_SHOWN: usize = 4;

#[derive(Debug, PartialEq, Eq)]
pub(crate) enum CareerNotice {
    One(CareerGroup),
    Several(Vec<CareerGroup>),
    Vanilla(usize),
}

pub(crate) fn career_notice(
    warnings: &[CareerWarning],
    vanilla: bool,
    dismissed: Option<&BTreeSet<String>>,
) -> Option<CareerNotice> {
    let mut groups = group_career_warnings(warnings);
    if groups.is_empty() || dismissed.is_some_and(|d| groups.iter().all(|g| d.contains(&g.addon))) {
        return None;
    }
    Some(match (vanilla, groups.len()) {
        (true, seasons) => CareerNotice::Vanilla(seasons),
        (false, 1) => CareerNotice::One(groups.remove(0)),
        (false, _) => CareerNotice::Several(groups),
    })
}

fn summary_text(groups: &[CareerGroup]) -> String {
    match groups.iter().all(|g| g.installed) {
        true => trn(
            groups.len(),
            "{count} season has careers but is turned off",
            "{count} seasons have careers but are turned off",
        ),
        false => trn(
            groups.len(),
            "{count} season has careers but is off or not installed",
            "{count} seasons have careers but are off or not installed",
        ),
    }
}

fn vanilla_text(seasons: usize) -> String {
    trn(
        seasons,
        "Your careers from {count} season need another profile.",
        "Your careers from {count} seasons need another profile.",
    )
}

impl Shell {
    fn current_career_notice(&self) -> Option<CareerNotice> {
        let side = self.games.side()?;
        career_notice(
            &side.careers.warnings,
            self.vanilla(),
            self.prefs
                .career_notices_dismissed
                .get(&self.lib().profile.name.to_string()),
        )
    }

    fn dismiss_career_notice(&mut self, window: &mut Window, cx: &mut Context<Self>) {
        let Some(side) = self.games.side() else {
            return;
        };
        let seasons = side.careers.warnings.iter().map(|w| w.addon.clone()).collect();
        let mut config = self.store.config();
        config
            .career_notices_dismissed
            .insert(self.lib().profile.name.to_string(), seasons);
        match self.store.save_config(&config) {
            Ok(()) => self.prefs.career_notices_dismissed = config.career_notices_dismissed,
            Err(e) => {
                crate::app::app_log::action("save settings").failed(&e);
                window.notify(Notification::error(e.to_string()), cx);
            }
        }
        cx.notify();
    }

    fn career_dismiss_button(&self, cx: &mut Context<Self>) -> Button {
        Button::new("career-notice-dismiss")
            .ghost()
            .tap_sm()
            .label(tr("Dismiss"))
            .on_click(cx.listener(|this, _, window, cx| this.dismiss_career_notice(window, cx)))
    }

    fn career_turn_on(&self, i: usize, group: &CareerGroup, cx: &mut Context<Self>) -> Option<Button> {
        let id = group.addon.clone();
        group.installed.then(|| {
            Button::new(SharedString::from(format!("career-addon-on-{i}")))
                .outline()
                .tap_sm()
                .label(tr("Turn it on"))
                .on_click(cx.listener(move |this, _, window, cx| this.set_side_addon(&id, true, window, cx)))
        })
    }

    fn career_text(&self, i: usize, group: &CareerGroup, text: AnyElement) -> impl IntoElement {
        let full = group.saves.join(", ");
        div()
            .id(SharedString::from(format!("career-warning-{i}")))
            .flex_1()
            .min_w(px(TEXT_MIN))
            .child(text)
            .when(group.saves.len() > 1, |d| {
                d.tooltip(move |window, cx| Tooltip::new(full.clone()).build(window, cx))
            })
    }

    pub(crate) fn side_career_notice(&self, cx: &mut Context<Self>) -> Option<AnyElement> {
        let row = || h_flex().flex_wrap().gap(px(12.)).items_center();
        let warning = |text: String| Callout::warning(text).icon(IconName::TriangleAlert);
        match self.current_career_notice()? {
            CareerNotice::Vanilla(_) => None,
            CareerNotice::One(group) => {
                let text = warning(career_group_text(&group)).into_any_element();
                Some(
                    row()
                        .child(self.career_text(0, &group, text))
                        .children(self.career_turn_on(0, &group, cx))
                        .child(self.career_dismiss_button(cx))
                        .into_any_element(),
                )
            }
            CareerNotice::Several(groups) => {
                let open = self.games.side().is_some_and(|s| s.careers_open);
                let toggle = Button::new("career-notice-list")
                    .outline()
                    .tap_sm()
                    .icon(if open {
                        IconName::ChevronUp
                    } else {
                        IconName::ChevronDown
                    })
                    .label(if open { tr("Hide list") } else { tr("Show list") })
                    .on_click(cx.listener(|this, _, _, cx| {
                        if let Some(side) = this.games.side_mut() {
                            side.careers_open = !side.careers_open;
                        }
                        cx.notify();
                    }));
                let head = row()
                    .child(
                        div()
                            .flex_1()
                            .min_w(px(TEXT_MIN))
                            .child(warning(summary_text(&groups))),
                    )
                    .child(toggle)
                    .child(self.career_dismiss_button(cx));
                let list = open.then(|| {
                    let rows = groups.iter().enumerate().map(|(i, group)| {
                        let text = div()
                            .text_size(px(13.))
                            .line_height(px(20.))
                            .child(career_group_text(group))
                            .into_any_element();
                        row()
                            .child(self.career_text(i, group, text))
                            .children(self.career_turn_on(i, group, cx))
                    });
                    v_flex()
                        .id("career-warning-list")
                        .max_h(px(LIST_MAX))
                        .overflow_y_scroll()
                        .gap(px(8.))
                        .px(px(12.))
                        .children(rows)
                });
                Some(v_flex().gap(px(8.)).child(head).children(list).into_any_element())
            }
        }
    }

    pub(crate) fn vanilla_career_line(&self, p: Palette, cx: &mut Context<Self>) -> Option<Div> {
        let CareerNotice::Vanilla(seasons) = self.current_career_notice()? else {
            return None;
        };
        Some(
            h_flex()
                .flex_wrap()
                .gap(px(8.))
                .items_center()
                .child(
                    div()
                        .flex_1()
                        .min_w(px(TEXT_MIN))
                        .text_size(px(13.))
                        .text_color(p.text_muted)
                        .child(vanilla_text(seasons)),
                )
                .child(self.career_dismiss_button(cx)),
        )
    }
}

#[derive(Debug, PartialEq, Eq)]
pub(crate) struct CareerGroup {
    addon: String,
    addon_name: String,
    installed: bool,
    careers: Vec<String>,
    saves: Vec<String>,
}

fn group_career_warnings(warnings: &[CareerWarning]) -> Vec<CareerGroup> {
    let mut groups: Vec<CareerGroup> = Vec::new();
    for w in warnings {
        let at = match groups
            .iter()
            .position(|g| g.addon == w.addon && g.installed == w.installed)
        {
            Some(at) => at,
            None => {
                groups.push(CareerGroup {
                    addon: w.addon.clone(),
                    addon_name: w.addon_name.clone(),
                    installed: w.installed,
                    careers: Vec::new(),
                    saves: Vec::new(),
                });
                groups.len() - 1
            }
        };
        let g = &mut groups[at];
        if !g.careers.contains(&w.career) {
            g.careers.push(w.career.clone());
        }
        if !g.saves.contains(&w.save) {
            g.saves.push(w.save.clone());
        }
    }
    for g in &mut groups {
        g.saves.sort_by_key(|s| save_key(s));
    }
    groups
}

fn save_key(save: &str) -> (String, Option<u64>) {
    let digits = save.chars().rev().take_while(char::is_ascii_digit).count();
    let (prefix, number) = save.split_at(save.len() - digits);
    match number.parse() {
        Ok(n) if digits > 0 => (prefix.to_owned(), Some(n)),
        _ => (save.to_owned(), None),
    }
}

fn save_runs(saves: &[String]) -> Vec<(String, usize)> {
    let mut runs: Vec<(usize, usize, String, Option<u64>)> = Vec::new();
    for (i, save) in saves.iter().enumerate() {
        let (prefix, number) = save_key(save);
        match (runs.last_mut(), number) {
            (Some(run), Some(n)) if run.2 == prefix && run.3.is_some_and(|last| last + 1 == n) => {
                run.1 += 1;
                run.3 = Some(n);
            }
            _ => runs.push((i, 1, prefix, number)),
        }
    }
    runs.into_iter()
        .map(|(start, len, ..)| {
            let (head, last) = (&saves[start], &saves[start + len - 1]);
            match len {
                1 => (head.clone(), 1),
                2 => (format!("{head}, {last}"), 2),
                _ => (format!("{head}-{last}"), len),
            }
        })
        .collect()
}

fn compact_saves(saves: &[String]) -> String {
    let runs = save_runs(saves);
    let mut shown = Vec::new();
    let mut hidden = 0;
    for (text, len) in runs {
        match shown.len() < SAVES_SHOWN {
            true => shown.push(text),
            false => hidden += len,
        }
    }
    match hidden {
        0 => shown.join(", "),
        n => trf!("{saves} and {n} more", saves = shown.join(", "), n = n),
    }
}

fn career_group_text(g: &CareerGroup) -> String {
    let careers = g.careers.join(", ");
    if let [save] = g.saves.as_slice() {
        return match g.installed {
            true => trf!(
                "Your {career} career in {save} needs {addon}.",
                career = careers,
                save = save,
                addon = g.addon_name
            ),
            false => trf!(
                "Your {career} career in {save} needs {addon}, which isn't installed.",
                career = careers,
                save = save,
                addon = g.addon_name
            ),
        };
    }
    let saves = compact_saves(&g.saves);
    let count = g.saves.len();
    match g.installed {
        true => trf!(
            "Your {career} careers ({saves}; {count} saves) need {addon}.",
            career = careers,
            saves = saves,
            count = count,
            addon = g.addon_name
        ),
        false => trf!(
            "Your {career} careers ({saves}; {count} saves) need {addon}, which isn't installed.",
            career = careers,
            saves = saves,
            count = count,
            addon = g.addon_name
        ),
    }
}

#[cfg(test)]
mod tests {
    use super::{CareerNotice, career_group_text, career_notice, compact_saves};
    use super::{group_career_warnings, summary_text, vanilla_text};
    use std::collections::BTreeSet;
    use swofty_core::games::CareerWarning;

    fn warning(save: &str, career: &str, addon: &str, installed: bool) -> CareerWarning {
        CareerWarning {
            save: save.into(),
            career: career.into(),
            addon: addon.into(),
            addon_name: addon.to_uppercase(),
            installed,
        }
    }

    fn names(list: &[&str]) -> Vec<String> {
        list.iter().map(|s| s.to_string()).collect()
    }

    fn seasons(list: &[&str]) -> BTreeSet<String> {
        list.iter().map(|s| s.to_string()).collect()
    }

    fn two() -> Vec<CareerWarning> {
        vec![
            warning("save1", "2009 Season", "y09", true),
            warning("save2", "2009 Season", "y09", true),
            warning("save3", "2021 Season", "y21", true),
        ]
    }

    #[test]
    fn no_warnings_no_notice() {
        assert_eq!(career_notice(&[], false, None), None);
        assert_eq!(career_notice(&[], true, None), None);
    }

    #[test]
    fn one_season_is_a_single_line_however_many_saves_it_has() {
        let notice = career_notice(&two()[..2], false, None);
        assert!(matches!(notice, Some(CareerNotice::One(g)) if g.saves.len() == 2));
    }

    #[test]
    fn several_seasons_share_a_summary() {
        let Some(CareerNotice::Several(groups)) = career_notice(&two(), false, None) else {
            panic!("expected a summary");
        };
        assert_eq!(groups.len(), 2);
        assert_eq!(summary_text(&groups), "2 seasons have careers but are turned off");
    }

    #[test]
    fn a_summary_says_when_a_season_is_not_installed() {
        let mut all = two();
        all.push(warning("save4", "2022 Season", "y22", false));
        let groups = group_career_warnings(&all);
        assert_eq!(
            summary_text(&groups),
            "3 seasons have careers but are off or not installed"
        );
    }

    #[test]
    fn vanilla_counts_seasons_without_listing_them() {
        assert_eq!(career_notice(&two(), true, None), Some(CareerNotice::Vanilla(2)));
        assert_eq!(
            career_notice(&two()[..2], true, None),
            Some(CareerNotice::Vanilla(1))
        );
        assert_eq!(
            vanilla_text(1),
            "Your careers from 1 season need another profile."
        );
    }

    #[test]
    fn a_dismissed_notice_stays_away_while_no_other_season_is_affected() {
        let dismissed = seasons(&["y09", "y21"]);
        assert_eq!(career_notice(&two(), false, Some(&dismissed)), None);
        assert_eq!(career_notice(&two(), true, Some(&dismissed)), None);
        assert_eq!(career_notice(&two()[..2], false, Some(&dismissed)), None);
        let mut more_saves = two();
        more_saves.push(warning("save9", "2021 Season", "y21", true));
        assert_eq!(career_notice(&more_saves, false, Some(&dismissed)), None);
    }

    #[test]
    fn a_new_season_brings_a_dismissed_notice_back_with_every_season() {
        let dismissed = seasons(&["y09", "y21"]);
        let mut all = two();
        all.push(warning("save4", "2022 Season", "y22", true));
        assert!(matches!(
            career_notice(&all, false, Some(&dismissed)),
            Some(CareerNotice::Several(g)) if g.len() == 3
        ));
        assert_eq!(
            career_notice(&all, true, Some(&dismissed)),
            Some(CareerNotice::Vanilla(3))
        );
    }

    #[test]
    fn saves_of_one_addon_share_a_warning() {
        let mut all = vec![warning("autosave", "2021 Season", "y21", true)];
        for n in (36..=41).rev() {
            all.push(warning(&format!("save{n}"), "2021 Season", "y21", true));
        }
        all.push(warning("save34", "2020 Season", "y20", true));
        all.push(warning("save2", "2020 Season", "y20", true));
        let groups = group_career_warnings(&all);
        assert_eq!(groups.len(), 2);
        assert_eq!(groups[0].addon, "y21");
        assert_eq!(groups[0].saves.len(), 7);
        assert_eq!(
            career_group_text(&groups[0]),
            "Your 2021 Season careers (autosave, save36-save41; 7 saves) need Y21."
        );
        assert_eq!(
            career_group_text(&groups[1]),
            "Your 2020 Season careers (save2, save34; 2 saves) need Y20."
        );
    }

    #[test]
    fn one_save_keeps_the_single_career_sentence() {
        let groups = group_career_warnings(&[warning("save3", "2021 Season", "y21", false)]);
        assert_eq!(
            career_group_text(&groups[0]),
            "Your 2021 Season career in save3 needs Y21, which isn't installed."
        );
    }

    #[test]
    fn a_long_list_collapses_to_and_more() {
        let saves = names(&["autosave", "save1", "save3", "save5", "save7", "save9", "save11"]);
        assert_eq!(compact_saves(&saves), "autosave, save1, save3, save5 and 3 more");
    }

    #[test]
    fn installed_and_missing_stay_apart() {
        let groups = group_career_warnings(&[
            warning("save1", "2021 Season", "y21", true),
            warning("save2", "2021 Season", "y21", false),
        ]);
        assert_eq!(groups.len(), 2);
    }
}
