#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub(super) enum Step {
    Full,
    TightTabs,
    SmallAccount,
    AccountIconOnly,
    LogoOnly,
    Collapsed,
}

impl Step {
    pub(super) fn tight(self) -> bool {
        self != Self::Full
    }

    pub(super) fn account(self) -> Account {
        match self {
            Self::Full | Self::TightTabs => Account::Full,
            Self::SmallAccount => Account::Small,
            _ => Account::IconOnly,
        }
    }

    pub(super) fn wordmark(self) -> bool {
        !matches!(self, Self::LogoOnly | Self::Collapsed)
    }

    pub(super) fn collapsed(self) -> bool {
        self == Self::Collapsed
    }
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub(super) enum Account {
    Full,
    Small,
    IconOnly,
}

pub(super) const GAP: f32 = 16.;
pub(super) const INSET: f32 = 14.;
const LOGO: f32 = INSET + 42.;
const WORDMARK: f32 = 10. + 84.;
const ACTIONS: f32 = 44. + 4. + 44. + 6. + 10.;
const TAB_ICON_PAD: f32 = 44.;
const TAB_ICON_PAD_TIGHT: f32 = 20.;
const CHAR: f32 = 7.4;
/// The rule between the two groups of tabs, with its margins.
pub(super) const RULE: f32 = 1. + 2. * 8. + 2. * 2.;
/// The lock after each label of the right-hand group while signed out, with its gap.
const LOCK: f32 = 12. + 4.;
const NAME_CHAR: f32 = 8.2;
const STATUS_CHAR: f32 = 6.6;

/// What the tab strip holds: its labels, where the right-hand group starts, and whether that group is locked.
pub(super) struct Strip<'a> {
    pub labels: &'a [&'a str],
    pub split: Option<usize>,
    pub locked: bool,
}

/// What the account area shows: nothing signed in, or the lengths of the name and of the status line.
pub(super) type Who = Option<(usize, usize)>;

pub(super) fn bar_width(window: f32, window_buttons: usize) -> f32 {
    window - window_buttons as f32 * f32::from(gpui_kit::component::TITLE_BAR_HEIGHT)
}

pub(super) fn tabs_width(strip: &Strip, tight: bool) -> f32 {
    let pad = if tight { TAB_ICON_PAD_TIGHT } else { TAB_ICON_PAD };
    let labels = strip.labels;
    let locks = match (strip.split, strip.locked && !tight) {
        (Some(at), true) => labels.len().saturating_sub(at) as f32 * LOCK,
        _ => 0.,
    };
    labels
        .iter()
        .map(|l| (l.chars().count() as f32 * CHAR).max(26.) + pad)
        .sum::<f32>()
        + 2. * labels.len().saturating_sub(1) as f32
        + strip.split.map_or(0., |_| RULE)
        + locks
}

fn account_width(account: Account, who: Who) -> f32 {
    match (account, who) {
        (Account::Full | Account::Small, None) => 40. + 18. + 10. + 6. * NAME_CHAR,
        (Account::IconOnly, None) => 40. + 18.,
        (Account::Full, Some((name, status))) => {
            84. + (name as f32 * NAME_CHAR)
                .max(status as f32 * STATUS_CHAR)
                .min(170.)
        }
        (Account::Small, Some((name, _))) => 84. + (name as f32 * NAME_CHAR).min(110.),
        (Account::IconOnly, Some(_)) => 46.,
    }
}

pub(super) fn choose(width: f32, strip: &Strip, who: Who) -> Step {
    for step in [
        Step::Full,
        Step::TightTabs,
        Step::SmallAccount,
        Step::AccountIconOnly,
        Step::LogoOnly,
    ] {
        let left = LOGO + if step.wordmark() { WORDMARK } else { 0. };
        let right = ACTIONS + account_width(step.account(), who);
        let tabs = tabs_width(strip, step.tight());
        if width >= tabs + 2. * left.max(right) + 2. * GAP {
            return step;
        }
    }
    Step::Collapsed
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::shell::tabs::{Tab, group_split};

    const MIN_WINDOW: u32 = crate::ui::scale::MIN_WINDOW_WIDTH as u32;
    const WINDOWS_BUTTONS: usize = 3;
    const WHO: [Who; 5] = [None, Some((5, 6)), Some((14, 21)), Some((32, 30)), Some((7, 64))];

    fn labels() -> Vec<&'static str> {
        Tab::ALL.iter().map(|t| t.label()).collect()
    }

    fn strip<'a>(labels: &'a [&'a str], who: Who) -> Strip<'a> {
        Strip {
            labels,
            split: group_split(&Tab::ALL),
            locked: who.is_none(),
        }
    }

    fn clearances(bar: f32, who: Who) -> (Step, f32, f32) {
        let labels = labels();
        let strip = strip(&labels, who);
        let step = choose(bar, &strip, who);
        let left = LOGO + if step.wordmark() { WORDMARK } else { 0. };
        let right = ACTIONS + account_width(step.account(), who);
        let tabs = tabs_width(&strip, step.tight());
        let half = bar / 2.;
        (step, half - tabs / 2. - left, bar - right - (half + tabs / 2.))
    }

    #[test]
    fn a_wide_window_keeps_everything() {
        let labels: Vec<&str> = Tab::ALL.iter().map(|t| t.label()).collect();
        let split = group_split(&Tab::ALL);
        let out = Strip {
            labels: &labels,
            split,
            locked: true,
        };
        let signed_in = Strip {
            labels: &labels,
            split,
            locked: false,
        };
        assert_eq!(choose(1440., &out, None), Step::Full);
        assert_eq!(choose(1440., &signed_in, Some((7, 21))), Step::Full);
    }

    #[test]
    fn the_rule_and_the_locks_take_room() {
        let labels = labels();
        let plain = Strip {
            labels: &labels,
            split: None,
            locked: false,
        };
        let ruled = Strip {
            labels: &labels,
            split: Some(4),
            locked: false,
        };
        let locked = Strip {
            labels: &labels,
            split: Some(4),
            locked: true,
        };
        let near = |a: f32, b: f32| (a - b).abs() < 0.01;
        assert!(near(tabs_width(&ruled, false) - tabs_width(&plain, false), RULE));
        assert!(near(
            tabs_width(&locked, false) - tabs_width(&ruled, false),
            3. * LOCK
        ));
        assert!(
            near(tabs_width(&locked, true), tabs_width(&ruled, true)),
            "tight tabs drop the locks"
        );
    }

    #[test]
    fn it_degrades_one_step_at_a_time_as_the_window_narrows() {
        let labels = labels();
        let order = [
            Step::Full,
            Step::TightTabs,
            Step::SmallAccount,
            Step::AccountIconOnly,
            Step::LogoOnly,
            Step::Collapsed,
        ];
        for who in WHO {
            let strip = strip(&labels, who);
            let mut last = 0;
            for width in (300..1800).rev().step_by(10) {
                let at = order
                    .iter()
                    .position(|s| *s == choose(width as f32, &strip, who))
                    .unwrap();
                assert!(at >= last, "{width} {who:?}");
                last = at;
            }
            assert_eq!(last, order.len() - 1);
        }
    }

    #[test]
    fn the_tabs_never_overlap_what_is_beside_them_unless_collapsed() {
        for who in WHO {
            for width in (320..1800).step_by(5) {
                let (step, left, right) = clearances(width as f32, who);
                if step.collapsed() {
                    continue;
                }
                assert!(left >= GAP - 0.01, "{width} {who:?}");
                assert!(right >= GAP - 0.01, "{width} {who:?}");
            }
        }
    }

    #[test]
    fn the_window_buttons_come_off_the_width_the_bar_has() {
        assert_eq!(bar_width(1024., 0), 1024.);
        assert_eq!(bar_width(1024., WINDOWS_BUTTONS), 1024. - 3. * 34.);
    }

    #[test]
    fn every_tab_stays_in_the_bar_beside_the_window_buttons_at_every_window_width() {
        for buttons in [0, 1, WINDOWS_BUTTONS] {
            for who in WHO {
                for width in MIN_WINDOW..=2560 {
                    let bar = bar_width(width as f32, buttons);
                    let (step, left, right) = clearances(bar, who);
                    assert!(!step.collapsed(), "{width} {buttons} {who:?}");
                    assert!(left >= GAP - 0.01, "{width} {buttons} {who:?}");
                    assert!(right >= GAP - 0.01, "{width} {buttons} {who:?}");
                }
            }
        }
    }

    #[test]
    fn a_narrow_window_drops_the_status_line_then_the_name() {
        assert_eq!(Step::Full.account(), Account::Full);
        assert_eq!(Step::SmallAccount.account(), Account::Small);
        assert_eq!(Step::AccountIconOnly.account(), Account::IconOnly);
        let who = Some((6, 40));
        assert!(account_width(Account::Small, who) < account_width(Account::Full, who));
        assert!(account_width(Account::IconOnly, who) < account_width(Account::Small, who));
    }

    #[test]
    fn a_window_at_its_minimum_width_no_longer_keeps_the_wide_tabs() {
        let (step, _, right) = clearances(bar_width(MIN_WINDOW as f32, WINDOWS_BUTTONS), Some((5, 6)));
        assert_ne!(step, Step::Full);
        assert!(right >= GAP);
    }

    #[test]
    fn only_a_very_narrow_window_takes_the_dropdown() {
        let labels = labels();
        let strip = strip(&labels, None);
        assert_ne!(choose(1000., &strip, None), Step::Collapsed);
        assert!(choose(560., &strip, None) == Step::Collapsed);
    }
}
