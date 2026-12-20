//! The Friends dock on the right of every page: your lobby, your friends and the open chat.

use gpui_kit::*;

use crate::shell::Shell;
use crate::ui::theme::Palette;

/// The dock's width open, and as a rail of faces when collapsed.
pub(crate) const DOCK_OPEN: f32 = 320.;
pub(crate) const DOCK_RAIL: f32 = 72.;

impl Shell {
    /// The dock beside the page, or None where it doesn't show (signed out, or a game without friends).
    pub(crate) fn dock_panel(
        &mut self,
        _p: Palette,
        _window: &mut Window,
        _cx: &mut Context<Self>,
    ) -> Option<AnyElement> {
        None
    }
}
