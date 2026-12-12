//! Reporting a comment: a reason and an optional note, sent to the moderators.

use std::cell::Cell;
use std::rc::Rc;

use gpui_kit::component::input::{Input, InputState};
use gpui_kit::component::radio::Radio;
use gpui_kit::component::{WindowExt, v_flex};
use gpui_kit::*;
use swofty_core::social::NewReport;
use swofty_core::social::client::Client;
use swofty_core::social::comments::Reason;
use swofty_i18n::tr;

use super::mocked;
use crate::shell::Shell;
use crate::shell::notices::Notification;
use crate::ui::scale::px;

fn reason_label(r: Reason) -> &'static str {
    match r {
        Reason::Spam => tr("Spam"),
        Reason::Harassment => tr("Harassment"),
        Reason::Inappropriate => tr("Inappropriate"),
        Reason::Other => tr("Other"),
    }
}

impl Shell {
    /// Asks why the comment `id` should be reported, then reports it.
    pub(super) fn report_comment(&mut self, id: &str, window: &mut Window, cx: &mut Context<Self>) {
        let token = self.account.session.as_ref().map(|s| s.token.clone());
        if token.is_none() && !mocked() {
            return;
        }
        let reason = Rc::new(Cell::new(Reason::Spam));
        let note = cx.new(|cx| InputState::new(window, cx).placeholder(tr("Add a note (optional)")));
        let shell = cx.entity().downgrade();
        let id = id.to_owned();
        window.open_alert_dialog(cx, move |alert, _, _| {
            let radios = Reason::ALL.into_iter().enumerate().map(|(i, r)| {
                let picked = reason.clone();
                Radio::new(("comment-report-reason", i))
                    .label(reason_label(r))
                    .checked(reason.get() == r)
                    .on_change(move |on, window, _| {
                        if *on {
                            picked.set(r);
                            window.refresh();
                        }
                    })
            });
            let (reason, note, shell, id, token) = (
                reason.clone(),
                note.clone(),
                shell.clone(),
                id.clone(),
                token.clone(),
            );
            alert
                .width(px(420.))
                .title(tr("Report comment"))
                .description(tr("Tell the moderators what's wrong with it."))
                .child(
                    v_flex()
                        .w_full()
                        .gap(px(8.))
                        .children(radios)
                        .child(div().pt(px(6.)).child(Input::new(&note))),
                )
                .ok_text(tr("Report"))
                .show_cancel(true)
                .on_ok(move |_, _, cx| {
                    let (reason, text) = (reason.get(), note.read(cx).value().trim().to_owned());
                    let (id, token) = (id.clone(), token.clone());
                    shell
                        .update(cx, |s, cx| s.send_comment_report(id, token, reason, text, cx))
                        .ok();
                    true
                })
        });
    }

    fn send_comment_report(
        &mut self,
        id: String,
        token: Option<String>,
        reason: Reason,
        note: String,
        cx: &mut Context<Self>,
    ) {
        let thanks = || Notification::success(tr("Thanks, the moderators will take a look."));
        let Some(token) = token else {
            self.browser.toasts.push(thanks());
            cx.notify();
            return;
        };
        let report = NewReport {
            target: "comment".to_owned(),
            id,
            reason: reason.key().to_owned(),
            note,
        };
        self.run_comments(
            move || Client::new(&token).report(&report),
            move |s, answer, _| match answer {
                Ok(()) => s.browser.toasts.push(thanks()),
                Err(e) => s.browser.toasts.push(Notification::error(e.to_string())),
            },
            cx,
        );
    }
}
