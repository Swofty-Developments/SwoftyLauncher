//! Deleting a multiplayer career for every player, or leaving another player's, and the most careers a player can be in.

use std::rc::Rc;

use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonCustomVariant, ButtonVariants};
use gpui_kit::component::dialog::DialogFooter;
use gpui_kit::component::{Disableable, WindowExt};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::games::f1_manager_24::multiplayer::{Career, Dropped, Storage};
use swofty_i18n::{tr, trf};

use super::manager::Work;
use super::manager_careers::{day, title};
use crate::app::app_log::note;
use crate::shell::Shell;
use crate::shell::notices::{Notification, post};
use crate::ui::scale::px;
use crate::ui::theme::Palette;

/// How the player gets rid of a career.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum Exit {
    /// Theirs: it goes for every player.
    Delete,
    /// Another player's: only this player goes.
    Leave,
}

fn way_out(c: &Career) -> Option<Exit> {
    match (c.can.as_deref(), c.owned) {
        (Some("delete"), true) => Some(Exit::Delete),
        (Some("leave"), false) => Some(Exit::Leave),
        _ => None,
    }
}

/// What the player is asked first: the title, the text and the button.
fn question(c: &Career, how: Exit) -> (String, String, &'static str) {
    let career = [Some(title(c)), day(c)]
        .into_iter()
        .flatten()
        .collect::<Vec<_>>()
        .join(" \u{00b7} ");
    let (title, text, button) = match how {
        Exit::Delete => (
            trf!("Delete this career? {career}", career = career),
            tr("This deletes the career for all players. Nobody can open it again."),
            tr("Delete for everyone"),
        ),
        Exit::Leave => (
            trf!("Leave this career? {career}", career = career),
            tr(
                "The other players keep the career, and the AI takes over your team. To play it again, you need a new invite from the host.",
            ),
            tr("Leave career"),
        ),
    };
    let save = tr(
        "Your save of it on this PC goes to a \"deleted\" folder and stays there for 30 days. Your own careers aren't touched.",
    );
    (title, format!("{text}\n\n{save}"), button)
}

/// Asks the [`question`] and runs `go` only from its red button. The focus starts just before "Cancel", so the first Tab
/// goes there.
fn ask(
    (title, text, button): (String, String, &'static str),
    go: impl Fn(&mut App) + 'static,
    window: &mut Window,
    cx: &mut App,
) {
    let go = Rc::new(go);
    let start = cx.focus_handle();
    let first = start.clone();
    window.open_alert_dialog(cx, move |alert, _, _| {
        let go = go.clone();
        // No `on_ok`: Enter with no button focused, such as after a click on the title bar, would run it.
        let footer =
            DialogFooter::new()
                .child(div().absolute().track_focus(&first))
                .child(
                    Button::new("f1m-mp-drop-cancel")
                        .outline()
                        .label(tr("Cancel"))
                        .on_click(|_, window, cx| window.close_dialog(cx)),
                )
                .child(Button::new("f1m-mp-drop-go").danger().label(button).on_click(
                    move |_, window, cx| {
                        window.close_dialog(cx);
                        go(cx);
                    },
                ));
        alert
            .width(px(480.))
            .title(title.clone())
            .description(text.clone())
            .footer(footer)
    });
    start.focus(window, cx);
}

/// What is said once the career is gone.
fn gone(how: Exit, done: &Dropped) -> String {
    let mut text = match how {
        Exit::Delete => tr("The career is deleted for all players."),
        Exit::Leave => tr("You left the career."),
    }
    .to_owned();
    if !done.stayed.is_empty() {
        text.push(' ');
        text.push_str(&trf!(
            "These saves of it are still in the game: {saves}. Delete them there if you don't need them.",
            saves = done.stayed.join(", ")
        ));
    }
    text
}

/// A new career's save is 1.1 to 1.7 MB on the server.
const NEW_SAVE: u64 = 2 << 20;

/// Why a player who is in `count` careers can't start another one, once the server said what an account can have.
fn full(count: usize, limit: Option<u64>, storage: Option<Storage>) -> Option<String> {
    if limit.is_some_and(|l| count as u64 >= l) {
        return Some(trf!(
            "You are in {count} F1 Manager 2024 careers, the most an account can have. Leave or delete a career first.",
            count = count
        ));
    }
    storage
        .filter(|s| s.used.saturating_add(NEW_SAVE) > s.limit)
        .map(|_| {
            tr("Your F1 Manager 2024 careers have used up your space on the server. Leave or delete a career first.")
                .to_owned()
        })
}

impl Shell {
    /// Why no new career can be made: the player is in, or stores, as much as the server allows.
    pub(super) fn manager_careers_full(&self) -> Option<String> {
        let kept = &self.manager.kept;
        full(kept.list.len(), kept.limit, kept.storage)
    }

    /// The outlined button that deletes or leaves the career, with its icon on the big card (`hero`); none when the
    /// server or the module can't.
    pub(super) fn manager_drop_button(
        &self,
        c: &Career,
        hero: bool,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> Option<Button> {
        let how = way_out(c)?;
        let (icon, label) = match how {
            Exit::Delete => (IconName::Trash, tr("Delete")),
            Exit::Leave => (IconName::LogOut, tr("Leave")),
        };
        let look = ButtonCustomVariant::new(cx)
            .color(p.hover)
            .foreground(p.text)
            .hover(p.border)
            .active(p.elevated);
        let running = self.manager_running();
        let id = c.career_id.clone();
        Some(
            Button::new(SharedString::from(format!("f1m-mp-career-drop-{id}")))
                .custom(look)
                .border_1()
                .border_color(p.border)
                .h(px(34.))
                .px(px(12.))
                .when(hero, |b| b.w_full().icon(icon))
                .label(label)
                .when(running, |b| b.tooltip(tr("Close F1 Manager 2024 first")))
                .loading(self.manager.working == Some(Work::DropCareer) && self.manager.kept.dropping(&id))
                .disabled(running || self.manager.working.is_some())
                .on_click(cx.listener(move |this, _, window, cx| {
                    this.manager_ask_drop(&id, window, cx);
                })),
        )
    }

    fn manager_ask_drop(&mut self, id: &str, window: &mut Window, cx: &mut Context<Self>) {
        let Some((c, how)) = self
            .manager
            .kept
            .list
            .iter()
            .find(|c| c.career_id == id)
            .and_then(|c| Some((c, way_out(c)?)))
        else {
            return;
        };
        let asked = question(c, how);
        let (shell, id) = (cx.entity().downgrade(), id.to_owned());
        let go = move |cx: &mut App| {
            let id = id.clone();
            shell.update(cx, |s, cx| s.manager_drop_career(id, how, cx)).ok();
        };
        ask(asked, go, window, cx);
    }

    fn manager_drop_career(&mut self, id: String, how: Exit, cx: &mut Context<Self>) {
        if self.manager.working.is_some() {
            return;
        }
        self.manager.kept.drops(&id);
        self.manager_run(
            Work::DropCareer,
            {
                let id = id.clone();
                move |ask, client| {
                    ask.with(|here| client.drop_career(&ask.token, here, &id, how == Exit::Delete))
                }
            },
            move |this, got, cx| {
                this.manager.kept.look_again();
                match got {
                    Ok(done) => {
                        this.manager.kept.list.retain(|c| c.career_id != id);
                        let of = match how {
                            Exit::Delete => "deleted",
                            Exit::Leave => "left",
                        };
                        note(&format!(
                            "multiplayer: F1 Manager 2024: a career was {of}; its save: {}; still in the game: {}{}",
                            done.moved.as_deref().unwrap_or("none moved"),
                            done.stayed.len(),
                            done.trouble.as_ref().map(|t| format!("; {t}")).unwrap_or_default()
                        ));
                        post(Notification::success(gone(how, &done)), cx);
                    }
                    Err(e) => {
                        note(&format!(
                            "multiplayer: F1 Manager 2024: a career didn't go: {e}"
                        ));
                        this.manager.error = Some(e);
                    }
                }
            },
            cx,
        );
    }
}

#[cfg(test)]
mod tests {
    use std::cell::Cell;
    use std::rc::Rc;

    use gpui_kit::component::{Root, TitleBar, WindowExt};
    use gpui_kit::{
        AppContext, Context, IntoElement, Modifiers, ParentElement, Render, Styled, TestAppContext, Window,
        div, point, px, size,
    };
    use serde_json::json;

    use super::{Career, Dropped, Exit, Storage, ask, full, gone, question, way_out};

    fn career(owned: bool, can: Option<&str>) -> Career {
        serde_json::from_value(json!({
            "career_id": "123456789012", "owned": owned, "can": can,
            "meta": {"team_id": 3, "teams": {"3": "Red Bull Racing"}, "day": 45_354},
            "members": [{"user_id": "100", "name": "Alex", "owner": true}],
        }))
        .unwrap()
    }

    #[test]
    fn a_career_goes_only_the_way_the_server_offers() {
        assert_eq!(way_out(&career(true, Some("delete"))), Some(Exit::Delete));
        assert_eq!(way_out(&career(false, Some("leave"))), Some(Exit::Leave));
        for c in [
            career(true, None),
            career(false, None),
            career(false, Some("delete")),
        ] {
            assert_eq!(way_out(&c), None);
        }
    }

    #[test]
    fn the_question_names_the_career_and_says_who_loses_it() {
        let (title, text, button) = question(&career(true, None), Exit::Delete);
        assert!(
            title.contains("Red Bull Racing") && title.contains("3 Mar, 2024"),
            "{title}"
        );
        assert!(
            text.contains("for all players") && text.contains("30 days"),
            "{text}"
        );
        assert_eq!(button, "Delete for everyone");
        let (title, text, button) = question(&career(false, None), Exit::Leave);
        assert!(title.contains("Hosted by Alex"), "{title}");
        assert!(
            text.contains("the AI takes over your team") && text.contains("30 days"),
            "{text}"
        );
        assert_eq!(button, "Leave career");
    }

    /// The dialog runs its `on_ok` on Enter when no button has the focus, so the question may not have one.
    #[test]
    fn enter_without_a_focused_button_has_nothing_to_run() {
        let code = include_str!("manager_drop.rs");
        let code = code.split("#[cfg(test)]").next().unwrap();
        assert!(code.contains("open_alert_dialog("));
        for run in [".on_ok(", ".ok_text("] {
            assert!(!code.contains(run), "{run}");
        }
    }

    struct Page;

    impl Render for Page {
        fn render(&mut self, _: &mut Window, _: &mut Context<Self>) -> impl IntoElement {
            div().size_full().child(TitleBar::new())
        }
    }

    /// Opens the delete question, clicks the title strip when `strip`, and presses `keys`: whether the question is
    /// still open, and how often the career was deleted.
    fn pressed(cx: &mut TestAppContext, strip: bool, keys: &[&str]) -> (bool, usize) {
        cx.update(|cx| {
            gpui_kit::init(cx);
            crate::app::dialog_keys::init(cx);
            cx.set_reduce_motion(true);
        });
        let (_, cx) = cx.add_window_view(|window, cx| {
            let page = cx.new(|_| Page);
            Root::new(page, window, cx)
        });
        cx.simulate_resize(size(px(1000.), px(800.)));
        let deleted = Rc::new(Cell::new(0));
        let count = deleted.clone();
        cx.update(|window, cx| {
            let asked = question(&career(true, Some("delete")), Exit::Delete);
            ask(asked, move |_| count.set(count.get() + 1), window, cx);
        });
        for _ in 0..2 {
            cx.run_until_parked();
            cx.update(|window, cx| window.draw(cx).clear(cx));
        }
        assert!(cx.update(|window, cx| window.has_active_dialog(cx)));
        if strip {
            cx.simulate_click(point(px(500.), px(10.)), Modifiers::default());
            cx.run_until_parked();
            cx.update(|window, cx| window.draw(cx).clear(cx));
        }
        for key in keys {
            cx.simulate_keystrokes(key);
            cx.run_until_parked();
            cx.update(|window, cx| window.draw(cx).clear(cx));
        }
        let open = cx.update(|window, cx| window.has_active_dialog(cx));
        (open, deleted.get())
    }

    #[gpui_kit::test]
    fn the_first_tab_goes_to_cancel(cx: &mut TestAppContext) {
        assert_eq!(pressed(cx, false, &["tab", "enter"]), (false, 0));
    }

    #[gpui_kit::test]
    fn the_second_tab_goes_to_the_red_button(cx: &mut TestAppContext) {
        assert_eq!(pressed(cx, false, &["tab", "tab", "enter"]), (false, 1));
    }

    #[gpui_kit::test]
    fn enter_on_the_question_just_opened_deletes_nothing(cx: &mut TestAppContext) {
        assert_eq!(pressed(cx, false, &["enter"]).1, 0);
    }

    #[gpui_kit::test]
    fn after_a_click_on_the_title_strip_enter_deletes_nothing(cx: &mut TestAppContext) {
        assert_eq!(pressed(cx, true, &["enter"]).1, 0);
    }

    #[gpui_kit::test]
    fn after_a_click_on_the_title_strip_the_first_tab_goes_to_cancel(cx: &mut TestAppContext) {
        assert_eq!(pressed(cx, true, &["tab", "enter"]), (false, 0));
    }

    #[gpui_kit::test]
    fn escape_closes_the_question(cx: &mut TestAppContext) {
        assert_eq!(pressed(cx, false, &["escape"]), (false, 0));
    }

    #[test]
    fn saves_that_stayed_are_named() {
        let mut done = Dropped {
            moved: Some("save4".into()),
            ..Dropped::default()
        };
        assert_eq!(gone(Exit::Leave, &done), "You left the career.");
        done.stayed = vec!["save3".into(), "save5".into()];
        assert!(gone(Exit::Delete, &done).contains("save3, save5"));
    }

    #[test]
    fn a_new_career_waits_for_a_free_place_only_when_the_server_said_the_limit() {
        assert_eq!(full(30, None, None), None);
        assert_eq!(full(29, Some(30), None), None);
        for count in [30, 31] {
            let text = full(count, Some(30), None).unwrap();
            assert!(text.contains(&count.to_string()) && text.ends_with("Leave or delete a career first."));
        }
    }

    #[test]
    fn a_new_career_waits_for_space_on_the_server() {
        let limit = 128 << 20;
        let at = |used| full(3, Some(30), Some(Storage { used, limit }));
        assert_eq!(at(limit - super::NEW_SAVE), None);
        for used in [limit - super::NEW_SAVE + 1, limit, u64::MAX] {
            assert!(at(used).unwrap().ends_with("Leave or delete a career first."));
        }
    }
}
