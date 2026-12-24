use std::rc::Rc;

use gpui_kit::component::WindowExt;
use gpui_kit::*;

const DIALOG: &str = "Dialog";

const ARROWS: [(&str, &str); 4] = [
    ("left", "root::TabPrev"),
    ("up", "root::TabPrev"),
    ("right", "root::Tab"),
    ("down", "root::Tab"),
];

pub(crate) fn init(cx: &mut App) {
    bind_arrows(cx);
    cx.intercept_keystrokes(press_focused).detach();
}

/// Enter presses the control that has the focus. With the focus on none, as after a click on the title strip, it
/// does nothing: the dialog's own Enter would run its `on_ok`, which deletes in some questions.
fn press_focused(event: &KeystrokeEvent, window: &mut Window, cx: &mut App) {
    let stroke = &event.keystroke;
    if stroke.key != "enter" || stroke.modifiers.modified() {
        return;
    }
    if !event.context_stack.last().is_some_and(|c| c.contains(DIALOG)) {
        return;
    }
    if !window.has_active_dialog(cx) {
        return;
    }
    cx.stop_propagation();
    if !window.focused(cx).is_some_and(|f| f.tab_stop) {
        return;
    }
    window.defer(cx, |window, cx| {
        let keystroke = Keystroke::parse("space").expect("space is a keystroke");
        window.dispatch_event(
            PlatformInput::KeyDown(KeyDownEvent {
                keystroke: keystroke.clone(),
                is_held: false,
                prefer_character_input: false,
            }),
            cx,
        );
        window.dispatch_event(PlatformInput::KeyUp(KeyUpEvent { keystroke }), cx);
    });
}

fn bind_arrows(cx: &mut App) {
    let Ok(context) = KeyBindingContextPredicate::parse(DIALOG).map(Rc::new) else {
        return;
    };
    let mut bindings = Vec::new();
    for (key, action) in ARROWS {
        match cx
            .build_action(action, None)
            .map_err(|e| e.to_string())
            .and_then(|a| {
                KeyBinding::load(key, a, Some(context.clone()), false, None, cx).map_err(|e| e.to_string())
            }) {
            Ok(binding) => bindings.push(binding),
            Err(e) => crate::app::app_log::note(&format!("ui: no {key} key in dialogs: {e}")),
        }
    }
    cx.bind_keys(bindings);
}

#[cfg(test)]
mod tests {
    use std::cell::Cell;
    use std::rc::Rc;

    use gpui_kit::component::{TitleBar, WindowExt};
    use gpui_kit::{
        AppContext, Context, IntoElement, Modifiers, ParentElement, Render, Styled, TestAppContext,
        VisualTestContext, Window, div, point, px, size,
    };

    struct Page;

    impl Render for Page {
        fn render(&mut self, _: &mut Window, _: &mut Context<Self>) -> impl IntoElement {
            div().size_full().child(TitleBar::new())
        }
    }

    struct Question<'a> {
        cx: &'a mut VisualTestContext,
        deleted: Rc<Cell<usize>>,
    }

    impl Question<'_> {
        fn click(&mut self, x: f32, y: f32) {
            self.cx.simulate_click(point(px(x), px(y)), Modifiers::default());
            self.draw();
        }

        fn press(&mut self, keys: &str) {
            self.cx.simulate_keystrokes(keys);
            self.draw();
        }

        fn draw(&mut self) {
            self.cx.run_until_parked();
            self.cx.update(|window, cx| window.draw(cx).clear(cx));
        }

        fn is_open(&mut self) -> bool {
            self.cx.update(|window, cx| window.has_active_dialog(cx))
        }

        #[track_caller]
        fn still_asks(&mut self) {
            assert_eq!(self.deleted.get(), 0);
            assert!(self.is_open());
        }

        fn on_a_button(&mut self) -> bool {
            self.cx
                .update(|window, cx| window.focused(cx).is_some_and(|f| f.tab_stop))
        }

        /// After a click that took the focus off the buttons, Enter does nothing, Tab gets back to them, Escape cancels.
        #[track_caller]
        fn enter_does_nothing(&mut self) {
            self.still_asks();
            assert!(!self.on_a_button());
            self.press("enter");
            self.still_asks();
            self.press("tab");
            assert!(self.on_a_button());
            self.press("escape");
            assert!(!self.is_open());
            assert_eq!(self.deleted.get(), 0);
        }
    }

    fn ask(cx: &mut TestAppContext) -> Question<'_> {
        cx.update(|cx| {
            gpui_kit::init(cx);
            super::init(cx);
            cx.set_reduce_motion(true);
        });
        let (_, cx) = cx.add_window_view(|window, cx| {
            let page = cx.new(|_| Page);
            gpui_kit::component::Root::new(page, window, cx)
        });
        cx.simulate_resize(size(px(1000.), px(800.)));
        let deleted = Rc::new(Cell::new(0));
        let count = deleted.clone();
        cx.update(|window, cx| {
            window.open_alert_dialog(cx, move |alert, _, _| {
                let count = count.clone();
                alert
                    .title("Delete this career?")
                    .description("Its save goes too.")
                    .ok_text("Delete career")
                    .show_cancel(true)
                    .on_ok(move |_, _, _| {
                        count.set(count.get() + 1);
                        true
                    })
            });
        });
        let mut question = Question { cx, deleted };
        question.draw();
        question.draw();
        question.still_asks();
        question
    }

    #[gpui_kit::test]
    fn enter_after_a_click_on_the_title_strip_does_nothing(cx: &mut TestAppContext) {
        let mut question = ask(cx);
        question.click(500., 10.);
        question.enter_does_nothing();
    }

    /// These clicks leave the focus on Cancel, so Enter cancels.
    #[gpui_kit::test]
    fn enter_after_a_click_on_an_empty_spot_never_deletes(cx: &mut TestAppContext) {
        let mut question = ask(cx);
        question.click(60., 700.);
        question.still_asks();
        let surface = question
            .cx
            .debug_bounds("dialog-0")
            .expect("the question is drawn");
        let corner = surface.bottom_left();
        question.click(f32::from(corner.x) + 8., f32::from(corner.y) - 8.);
        question.still_asks();
        assert!(question.on_a_button());
        question.press("enter");
        assert_eq!(question.deleted.get(), 0);
        assert!(!question.is_open());
    }

    #[gpui_kit::test]
    fn enter_presses_the_button_tab_went_to(cx: &mut TestAppContext) {
        let mut question = ask(cx);
        question.press("tab");
        question.press("enter");
        assert_eq!(question.deleted.get(), 1);
        assert!(!question.is_open());
    }

    #[gpui_kit::test]
    fn enter_on_a_question_just_opened_cancels(cx: &mut TestAppContext) {
        let mut question = ask(cx);
        assert!(question.on_a_button());
        question.press("enter");
        assert_eq!(question.deleted.get(), 0);
        assert!(!question.is_open());
    }

    #[gpui_kit::test]
    fn escape_cancels(cx: &mut TestAppContext) {
        let mut question = ask(cx);
        question.press("escape");
        assert_eq!(question.deleted.get(), 0);
        assert!(!question.is_open());
    }
}
