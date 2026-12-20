use crate::shell::{Page, PlayState, Shell};
use crate::ui::scale::px;
use crate::ui::theme::Palette;
use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::menu::{DropdownMenu, PopupMenuItem};
use gpui_kit::*;
use swofty_i18n::{tr, trf};

impl Shell {
    pub(crate) fn library_bar_left(&mut self, _p: Palette, cx: &mut Context<Self>) -> Option<AnyElement> {
        if !self.prefs.use_profiles
            || !matches!(
                self.navigation.page,
                Page::Addons | Page::Shaders | Page::Careers | Page::LibraryTools
            )
        {
            return None;
        }
        let active = self.lib().profile.name.clone();
        let vanilla = active == swofty_core::profile::VANILLA;
        let names: Vec<String> = self.lib().profiles.iter().map(|i| i.name.clone()).collect();
        let deletable = self.lib().profiles.iter().filter(|i| !i.vanilla()).count() > 1;
        let locked = self.games.side().is_none()
            && matches!(
                self.play_state(),
                PlayState::Running
                    | PlayState::Preparing
                    | PlayState::Launching
                    | PlayState::Restoring
                    | PlayState::Building
            );
        let shell = cx.entity().downgrade();
        let label = active.clone();
        Some(
            Button::new("library-profile")
                .outline()
                .h(px(40.))
                .icon(match vanilla {
                    true => IconName::ShieldCheck,
                    false => IconName::User,
                })
                .label(label)
                .dropdown_caret(true)
                .tooltip(tr("Profile: which addons and saves Play uses"))
                .dropdown_menu_with_anchor(Anchor::TopLeft, move |menu, _, _| {
                    let mut menu = menu;
                    for name in &names {
                        let (shell, pick) = (shell.clone(), name.clone());
                        menu = menu.item(
                            PopupMenuItem::new(name.clone())
                                .checked(*name == active)
                                .disabled(locked && *name != active)
                                .on_click(move |_, window, cx| {
                                    shell.update(cx, |s, cx| s.switch_profile(&pick, window, cx)).ok();
                                }),
                        );
                    }
                    menu = menu.separator();
                    let new = shell.clone();
                    menu = menu.item(
                        PopupMenuItem::new(tr("New profile"))
                            .icon(IconName::Plus)
                            .on_click(move |_, window, cx| {
                                new.update(cx, |s, cx| s.profile_prompt(None, false, window, cx))
                                    .ok();
                            }),
                    );
                    if !vanilla {
                        let (rename, copy, delete) = (active.clone(), active.clone(), active.clone());
                        let (r, c, d) = (shell.clone(), shell.clone(), shell.clone());
                        menu = menu
                            .item(
                                PopupMenuItem::new(trf!("Rename {name}", name = rename.clone()))
                                    .icon(IconName::Pencil)
                                    .on_click(move |_, window, cx| {
                                        let from = rename.clone();
                                        r.update(cx, |s, cx| s.profile_prompt(Some(from), true, window, cx))
                                            .ok();
                                    }),
                            )
                            .item(
                                PopupMenuItem::new(trf!("Duplicate {name}", name = copy.clone()))
                                    .icon(IconName::Copy)
                                    .on_click(move |_, window, cx| {
                                        let from = copy.clone();
                                        c.update(cx, |s, cx| s.profile_prompt(Some(from), false, window, cx))
                                            .ok();
                                    }),
                            );
                        if deletable {
                            menu = menu.item(
                                PopupMenuItem::new(trf!("Delete {name}", name = delete.clone()))
                                    .icon(IconName::Trash)
                                    .on_click(move |_, window, cx| {
                                        let name = delete.clone();
                                        d.update(cx, |s, cx| s.confirm_delete_profile(&name, window, cx))
                                            .ok();
                                    }),
                            );
                        }
                    }
                    menu
                })
                .into_any_element(),
        )
    }
}
