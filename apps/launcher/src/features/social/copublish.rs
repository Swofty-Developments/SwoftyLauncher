//! Invitations to publish an addon with someone: answering one, and reloading the catalog when who publishes
//! what changed.

use gpui_kit::*;
use swofty_core::social::{Notification, NotificationKind};
use swofty_i18n::{tr, trf};

use crate::features::browser::Browser;
use crate::shell::Shell;
use crate::shell::notices::{Notification as Notice, post};

impl Shell {
    pub(crate) fn publishers_notice(&mut self, n: &Notification, cx: &mut Context<Self>) {
        if n.kind.copublish() && n.kind != NotificationKind::CopublishInvite {
            Browser::fetch_catalog(self, cx);
        }
    }

    /// Accepts or declines the invitation `note` carries; a refusal shows the server's sentence.
    pub(crate) fn answer_publisher_invite(
        &mut self,
        note: &Notification,
        accept: bool,
        cx: &mut Context<Self>,
    ) {
        let text = |key: &str| note.data[key].as_str().unwrap_or_default().to_owned();
        let (invite, addon) = (text("invite_id"), text("addon_name"));
        let answer = if accept { "accepted" } else { "declined" };
        self.social.read_notification(&note.id, cx);
        if self.social.mock {
            self.social.data.answer_publisher_invite(&invite, Some(answer));
            return;
        }
        self.social.data.answer_publisher_invite(&invite, Some("pending"));
        cx.notify();
        let sent = invite.clone();
        self.social.call(
            cx,
            move |c| Ok(c.answer_publisher_invite(&sent, accept)),
            move |shell, result, cx| {
                let data = &mut shell.social.data;
                match result {
                    Ok(Ok(())) => {
                        data.answer_publisher_invite(&invite, Some(answer));
                        if accept {
                            post(
                                Notice::success(trf!("You're now a publisher of {addon}", addon = addon)),
                                cx,
                            );
                            Browser::fetch_catalog(shell, cx);
                        }
                    }
                    refused => {
                        let refused = refused.ok().and_then(Result::err).unwrap_or_default();
                        data.answer_publisher_invite(&invite, refused.gone.then_some("closed"));
                        let message = refused.message.unwrap_or_else(|| {
                            tr("The server couldn't take your answer. Try again later.").to_owned()
                        });
                        post(Notice::error(message), cx);
                    }
                }
            },
        );
    }
}
