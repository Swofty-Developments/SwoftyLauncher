//! Discover's parts of the section bar.

use gpui_kit::*;

use crate::shell::Shell;
use crate::ui::theme::Palette;

impl Shell {
    /// The left of Discover's section bar: where the addons come from.
    pub(crate) fn discover_bar_left(&mut self, _p: Palette, _cx: &mut Context<Self>) -> Option<AnyElement> {
        None
    }

    /// The right of Discover's section bar: Creators.
    pub(crate) fn discover_bar_right(&mut self, _p: Palette, _cx: &mut Context<Self>) -> Option<AnyElement> {
        None
    }
}
