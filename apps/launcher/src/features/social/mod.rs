//! Profiles, room invites, room chat and reports: the social screens the player opens from the rest of the
//! launcher.

pub(crate) mod invite;
pub(crate) mod profile;
pub(crate) mod profile_edit;
pub(crate) mod report;
pub(crate) mod reports;
pub(crate) mod room_chat;

use gpui_kit::*;
use swofty_core::online::server::api::Api;

use crate::shell::Shell;

/// What the social screens keep between frames.
#[derive(Default)]
pub(crate) struct Social {
    /// Whose profile the Profile page shows, by handle or id; `None` is the player's own.
    pub(crate) profile_target: Option<String>,
    pub(crate) profile: profile::ProfileView,
    pub(crate) editor: Option<profile_edit::Editor>,
    pub(crate) invites: invite::Invites,
    pub(crate) room_chat: room_chat::RoomChatView,
    pub(crate) report: Option<report::ReportDialog>,
    pub(crate) reports: reports::ReportsView,
}

/// Whether a debug build fills the social screens with made-up people instead of asking the server.
pub(crate) fn mock() -> bool {
    cfg!(debug_assertions) && std::env::var_os("SWOFTY_SOCIAL_MOCK").is_some()
}

/// The Profile page.
pub(crate) fn profile_page(shell: &mut Shell, window: &mut Window, cx: &mut Context<Shell>) -> AnyElement {
    profile::render(shell, window, cx)
}

/// The signed-in player's client for the social API.
pub(crate) fn api(shell: &Shell) -> Option<Api> {
    shell.account.session.as_ref().map(|s| Api::new(&s.token))
}
