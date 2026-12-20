//! The Library's parts of the section bar and its Tools page.

use gpui_kit::*;

use crate::shell::Shell;
use crate::ui::theme::Palette;

impl Shell {
    /// The left of the Library's section bar: what the page applies to, the profile.
    pub(crate) fn library_bar_left(&mut self, _p: Palette, _cx: &mut Context<Self>) -> Option<AnyElement> {
        None
    }

    /// The right of the Library's section bar: the tools pinned there.
    pub(crate) fn library_bar_right(&mut self, _p: Palette, _cx: &mut Context<Self>) -> Option<AnyElement> {
        None
    }

    /// The Library's Tools page: every tool page of the game.
    pub(crate) fn library_tools_page(
        &mut self,
        p: Palette,
        _window: &mut Window,
        cx: &mut Context<Self>,
    ) -> AnyElement {
        div().size_full().child(self.tools_page(p, cx)).into_any_element()
    }
}
