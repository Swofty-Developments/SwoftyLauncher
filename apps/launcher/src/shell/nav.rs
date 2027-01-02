use gpui_kit::component::button::Button;
use gpui_kit::*;
use std::time::Instant;

use super::tabs::after_access;
use super::{Page, Shell};

/// Which page is open, where keyboard focus is in the tabs, and what the top bar has open.
pub(crate) struct Navigation {
    pub(crate) page: Page,
    pub(crate) cursor: Option<super::tabs::Cursor>,
    pub(crate) popover: Option<super::topbar::Popover>,
    pub(crate) open_addon: Option<String>,
    /// The addon the Addons page highlights, and since when.
    pub(crate) highlight: Option<(String, Instant)>,
    pub(crate) transition: usize,
    /// The page a profile was opened from, whose tab stays lit under it and which Back goes to.
    pub(crate) profile_from: Page,
    /// The profile was opened from outside the pages (the account menu, Settings, a link), so Friends is lit under it.
    pub(crate) profile_outside: bool,
    pub(crate) notice_tab: super::topbar::NoticeTab,
}

impl Shell {
    /// Goes back from the addon page that's open: along the Addon Browser's trail, or out of
    /// the Addons page's panel. Back, Escape, Alt+Left and the mouse's back button all come here.
    pub(crate) fn page_back(&mut self, cx: &mut Context<Self>) -> bool {
        match self.navigation.page {
            Page::Browser if self.browser.has_back() => self.browse_back(cx),
            Page::Addons if self.navigation.open_addon.is_some() => self.close_addon_panel(cx),
            Page::Levels if self.levels.open.is_some() => self.close_level(cx),
            Page::CarDesigns if self.designs.open.is_some() => self.close_design(cx),
            Page::Profile => self.open_page(self.navigation.profile_from, cx),
            _ => return false,
        }
        true
    }

    pub(crate) fn page_back_button(&self, cx: &mut Context<Self>) -> Button {
        crate::ui::back_button("page-back").on_click(cx.listener(|this, _, _, cx| {
            this.page_back(cx);
        }))
    }

    pub(crate) fn cancel_scroll(&self) {
        self.news_scroll.cancel();
        self.addons.cancel_scroll();
        self.browser.smooth.cancel();
        self.levels.smooth.cancel();
        self.db.rows_motion.cancel();
        self.db.list_motion.cancel();
    }

    /// Follows access to the rooms or to Co-op being given or taken away: off the page that went with it, to
    /// the page the room the player was looking at there lives under now, else to Time Trial.
    pub(crate) fn follow_online_access(&mut self, cx: &mut Context<Self>) {
        let page = self.page_after_access();
        if page != self.navigation.page {
            self.open_page(page, cx);
        }
    }

    /// Whether the open page has gone: a section or a Design page the profile no longer has.
    pub(crate) fn page_vanished(&self) -> bool {
        match self.navigation.page {
            Page::Section(i) => i >= self.lib().sections.len(),
            page => super::tabs::design_gone(page, self.lib().design().len()),
        }
    }

    /// The section a Design page shows, by its place among the Design sections.
    pub(crate) fn design_section(&self, k: usize) -> Option<usize> {
        self.lib().design().get(k).copied()
    }

    /// The page that shows section `i`: its Design page on the Design tab, else its own page.
    pub(crate) fn page_of_section(&self, i: usize) -> Page {
        match self.lib().design().iter().position(|d| *d == i) {
            Some(k) => Page::Design(k),
            None => Page::Section(i),
        }
    }

    pub(crate) fn open_page(&mut self, page: Page, cx: &mut Context<Self>) {
        let allowed = after_access(self.signed_in(), self.nav_mp(), page);
        let page = super::games::page_for(self.games.active, allowed);
        let page = match super::tabs::design_gone(page, self.lib().design().len()) {
            true => Page::Addons,
            false => page,
        };
        if page == Page::Profile && self.navigation.page != Page::Profile {
            self.navigation.profile_from = self.navigation.page;
            self.navigation.profile_outside = false;
        }
        if self.navigation.page != page {
            self.cancel_scroll();
            self.navigation.transition = self.navigation.transition.wrapping_add(1);
            self.rooms.leave_form(self.navigation.page);
        }
        self.db_page_change(page, cx);
        let was = self.navigation.page;
        if was == Page::SaveEditor && page != Page::SaveEditor {
            self.career_save(cx);
        }
        self.navigation.page = page;
        if page == Page::Friends {
            self.social_read_open(cx);
        }
        if page == Page::Settings && was != Page::Settings {
            self.settings_follow_game();
        }
        if self.room_home() == Some(page) && was.tab() != page.tab() {
            self.rooms.show_room();
        }
        let manager = self.games.active == swofty_core::game::GameId::F1Manager24;
        if manager && page == Page::Multiplayer && was != Page::Multiplayer {
            self.enter_manager_rooms(cx);
        } else if !manager && matches!(page, Page::Online | Page::Multiplayer | Page::Coop) {
            crate::features::online::Online::enter(self, cx);
        }
        if page == Page::Shaders {
            self.sync_shaders(true, cx);
        }
        if page == Page::Careers && was != Page::Careers {
            crate::features::career_saves::SavesPage::refresh(self, cx);
        }
        if page == Page::Moderation {
            crate::features::time_trial::TtPage::open(self, cx);
        }
        if page == Page::Store {
            crate::features::store::StorePage::open(self, cx);
        }
        if page == Page::Browser {
            crate::features::store::StorePage::fetch_previews(self, cx);
        }
        if page == Page::Levels {
            self.enter_levels(cx);
        }
        if page == Page::SaveEditor && was != Page::SaveEditor {
            self.enter_save_editor(cx);
        }
        if matches!(page, Page::Addons | Page::Browser) {
            self.read_local_levels();
        }
        if page == Page::Tools && was != Page::Tools {
            self.enter_tools(cx);
        }
        if page == Page::Modpacks {
            self.enter_modpacks(cx);
        }
        if page == Page::CarDesigns {
            self.enter_designs(cx);
        }
        if page == Page::Setups {
            crate::features::online::Online::enter_setups(self, cx);
        }
        if page == Page::Addons {
            self.load_pack_icons(cx);
        }
        if let Some(i) = self.open_section().filter(|i| !self.section_loaded(*i)) {
            crate::features::sections::AddonViews::fetch(self, Some(i), cx);
        }
        cx.notify();
    }

    pub(super) fn section_loaded(&self, i: usize) -> bool {
        self.lib()
            .sections
            .get(i)
            .is_some_and(|s| self.addon_views.loaded(s))
    }
}
