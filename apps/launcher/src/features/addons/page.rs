use super::SPLIT_AT;
use super::model::{Facet, Group, Sort, State, chosen, pick, shown_addons};
use crate::services::library::{AddonItem, Source};
use crate::shell::notices::{Notification, Notify};
use crate::shell::{Page, Shell};
use crate::ui::label;
use crate::ui::scale::{Hit, px};
use crate::ui::theme::Palette;
use crate::ui::tokens::space::{GAP, GUTTER};
use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::menu::{DropdownMenu, PopupMenuItem};
use gpui_kit::component::tooltip::Tooltip;
use gpui_kit::component::{Disableable, Icon, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use std::path::PathBuf;
use std::time::Duration;
use swofty_core::addons::import::{self, Route};
use swofty_core::profile::VANILLA;
use swofty_i18n::{fill, tr, trf, trn};

impl Shell {
    pub(crate) fn pick_addons(&mut self, folder: bool, window: &mut Window, cx: &mut Context<Self>) {
        let rx = cx.prompt_for_paths(PathPromptOptions {
            files: !folder,
            directories: folder,
            multiple: true,
            prompt: Some("Install".into()),
        });
        cx.spawn_in(window, async move |this, cx| {
            if let Ok(Ok(Some(paths))) = rx.await
                && !paths.is_empty()
            {
                this.update_in(cx, |s, window, cx| s.install_picked(paths, window, cx))
                    .ok();
            }
        })
        .detach();
    }

    pub(super) fn install_picked(
        &mut self,
        paths: Vec<PathBuf>,
        window: &mut Window,
        cx: &mut Context<Self>,
    ) {
        if self.games.side().is_some() {
            return self.install_side(paths, window, cx);
        }
        let registry = self.lib().registry.clone();
        let profile = self.lib().profile.clone();
        let (addons, other): (Vec<PathBuf>, Vec<PathBuf>) = paths
            .into_iter()
            .partition(|p| import::route(&registry, &profile, p) == Some(Route::Addon));
        if !other.is_empty() {
            self.drop_paths(other, window, cx);
        }
        if addons.is_empty() {
            return;
        }
        let store = self.store.clone();
        cx.spawn_in(window, async move |this, cx| {
            let results = cx
                .background_executor()
                .spawn(async move {
                    addons
                        .iter()
                        .flat_map(|path| {
                            let name = path.file_name().map_or_else(
                                || path.display().to_string(),
                                |n| n.to_string_lossy().into_owned(),
                            );
                            let store = &store;
                            store.install_addons(path).into_iter().map(move |r| match r {
                                Ok(m) => Ok((swofty_core::tracks::left_out_lines(store, &m), m)),
                                Err(e) => {
                                    crate::app::app_log::action("install addon").file(path).failed(&e);
                                    Err(format!("{name}: {e}"))
                                }
                            })
                        })
                        .collect::<Vec<_>>()
                })
                .await;
            this.update_in(cx, |s, window, cx| {
                let mut last = None;
                for r in results {
                    match r {
                        Ok((left_out, m)) => {
                            let text = trf!("Installed {name} {version}", name = m.name, version = m.version);
                            let (shell, id) = (cx.entity().downgrade(), m.id.clone());
                            window.notify(
                                Notification::success(text).action(tr("Turn on"), move |window, cx| {
                                    shell
                                        .update(cx, |s, cx| s.set_addon_enabled(&id, true, window, cx))
                                        .ok();
                                }),
                                cx,
                            );
                            if !left_out.is_empty() {
                                let note = Notification::warning(left_out.join("\n"))
                                    .title(tr("Track can't be used"))
                                    .autohide(false);
                                window.notify(note, cx);
                            }
                            last = Some(m.id);
                        }
                        Err(e) => window.notify(Notification::error(e), cx),
                    }
                }
                s.reload(cx);
                if let Some(id) = last {
                    s.show_addon(&id, cx);
                }
            })
            .ok();
        })
        .detach();
    }

    /// Turns off every addon except those that are always on and those whose
    /// turning off warns about saves, which keep their own switch.
    pub(super) fn turn_off_all(&mut self, window: &mut Window, cx: &mut Context<Self>) {
        let registry = self.lib().registry.clone();
        let profile = &self.lib().profile;
        let (mut off, mut kept) = (Vec::new(), Vec::new());
        for m in self.lib().listed().filter(|m| m.enabled && !m.locked) {
            match self.turn_off_warning(&m.manifest.id) {
                Some(_) => kept.push(m.manifest.name.clone()),
                None => off.push(m.manifest.id.clone()),
            }
        }
        if off.is_empty() {
            return;
        }
        let before = profile.addons.clone();
        self.update_profile(window, cx, |p| {
            off.iter().try_for_each(|id| registry.set_enabled(p, id, false))
        });
        let shell = cx.entity().downgrade();
        let text = trn(off.len(), "Turned off {count} addon", "Turned off {count} addons");
        let note = Notification::success(text).action(tr("Undo"), move |window, cx| {
            let before = before.clone();
            shell
                .update(cx, |s, cx| {
                    s.update_profile(window, cx, |p| {
                        let rest: Vec<_> = p
                            .addons
                            .iter()
                            .filter(|a| !before.iter().any(|b| b.id == a.id))
                            .cloned()
                            .collect();
                        p.addons = before.into_iter().chain(rest).collect();
                        Ok(())
                    })
                })
                .ok();
        });
        window.notify(note, cx);
        if !kept.is_empty() {
            window.notify(
                Notification::info(trf!(
                    "Left on: {kept}. Turning it off warns about your saves, so use its own switch.",
                    kept = kept.join(", ")
                )),
                cx,
            );
        }
    }

    pub(crate) fn addons_page(&mut self, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        self.sync_addons();
        self.refresh_problems();
        let flagged = self.fix_bar(p, cx);
        let mut query = self.addons.search.read(cx).value().trim().to_lowercase();
        let highlight = self.sync_highlight(&mut query, cx);
        self.keep_panel_addon(&query);
        let pending = self.pending_note(p);
        let side = self.games.side().is_some();
        let saves = (!side).then(|| self.saves_banner(false, p, cx)).flatten();
        let notes = self.side_library_notes(cx);
        let folder = self.side_folder_line(p);
        let tracks = self.tracks_note(p, cx);
        let updates = self.updates_strip(p, cx).or_else(|| self.vanilla_note(p, cx));
        let split = self.layout.content_width >= SPLIT_AT;
        let selected = self.navigation.open_addon.clone().filter(|id| {
            self.lib()
                .listed()
                .any(|a| &a.manifest.id == id && self.passes(a, &query, None))
        });
        if selected.is_none() {
            self.navigation.open_addon = None;
        }
        if self.addons.opened_from.as_ref().map(|(id, _)| id) != selected.as_ref() {
            self.addons.opened_from = None;
        }
        if self.vanilla() {
            self.addons.selection.clear();
        } else {
            let listed: std::collections::HashSet<String> =
                self.lib().listed().map(|a| a.manifest.id.clone()).collect();
            self.addons.selection.retain(|id| listed.contains(id));
        }
        let workspace = if split { self.workspace_width() } else { 0. };
        let panel_on = split && selected.is_some();
        self.addons.list_w = match panel_on {
            true => self.layout.content_width - 2. * GUTTER - workspace - GAP,
            false => self.layout.content_width - 2. * GUTTER,
        };
        let list = self.addon_list(&query, highlight.as_ref(), split, p, cx);
        let detail = selected.filter(|_| split).map(|id| {
            let panel = self.addon_detail(&id, false, p, cx);
            if cx.reduce_motion() {
                return panel;
            }
            div()
                .h_full()
                .flex_shrink_0()
                .child(panel)
                .with_animation(
                    SharedString::from(format!("addon-detail-enter-{id}")),
                    Animation::new(Duration::from_millis(150)).with_easing(ease_out_quint()),
                    |el, t| el.opacity(0.65 + 0.35 * t),
                )
                .into_any_element()
        });
        let toolbar = self.toolbar(&query, p, cx);
        let footer = self.list_footer(split && !panel_on, p, cx);
        let bar = self.library_bar_preview(p, cx);
        v_flex()
            .size_full()
            .children(bar)
            .children(saves)
            .children(notes)
            .children(pending)
            .children(flagged)
            .children(updates)
            .children(tracks)
            .child(
                h_flex()
                    .flex_1()
                    .min_h_0()
                    .items_start()
                    .px(px(GUTTER))
                    .pt(px(GAP))
                    .pb(px(24.))
                    .gap(px(GAP))
                    .child(
                        v_flex()
                            .flex_1()
                            .min_w(px(400.))
                            .h_full()
                            .rounded(px(12.))
                            .bg(p.surface)
                            .overflow_hidden()
                            .child(toolbar)
                            .child(self.notch_anchor(cx))
                            .child(div().flex_1().min_h_0().flex().child(list))
                            .child(footer),
                    )
                    .children(detail),
            )
            .children(folder)
            .into_any_element()
    }

    fn list_footer(&self, show_room: bool, p: Palette, cx: &mut Context<Self>) -> Div {
        let shell = cx.entity().downgrade();
        let side = self.games.side().is_some();
        let vanilla = self.vanilla();
        let checkable = !vanilla && !side && !self.addons.conflicts.checking && !self.launching();
        let folder = side.then(|| self.side_open_folder_path()).flatten();
        let more = Button::new("addons-more")
            .outline()
            .h(px(40.))
            .w(px(40.))
            .icon(IconName::Ellipsis)
            .tooltip(tr("More"))
            .dropdown_menu_with_anchor(Anchor::TopRight, move |mut menu, _, _| {
                if let Some(dir) = folder.clone() {
                    menu = menu.item(
                        PopupMenuItem::new(tr("Open folder"))
                            .icon(IconName::FolderOpen)
                            .on_click(move |_, _, cx| {
                                std::fs::create_dir_all(&dir).ok();
                                crate::services::reveal::show(&dir, cx);
                            }),
                    );
                }
                if !vanilla {
                    let (folder_shell, check_shell, off_shell) =
                        (shell.clone(), shell.clone(), shell.clone());
                    menu = menu.item(
                        PopupMenuItem::new(tr("New folder"))
                            .icon(IconName::FolderPlus)
                            .on_click(move |_, window, cx| {
                                folder_shell.update(cx, |s, cx| s.new_folder(window, cx)).ok();
                            }),
                    );
                    if !side {
                        menu = menu.item(
                            PopupMenuItem::new(tr("Check conflicts"))
                                .icon(IconName::RefreshCw)
                                .disabled(!checkable)
                                .on_click(move |_, _, cx| {
                                    check_shell
                                        .update(cx, |s, cx| super::AddonsPage::check(s, cx))
                                        .ok();
                                }),
                        );
                    }
                    menu = menu.separator().item(
                        PopupMenuItem::new(tr("Turn off all"))
                            .icon(IconName::PowerOff)
                            .on_click(move |_, window, cx| {
                                off_shell.update(cx, |s, cx| s.turn_off_all(window, cx)).ok();
                            }),
                    );
                }
                menu
            });
        h_flex()
            .flex_shrink_0()
            .gap(px(8.))
            .px(px(14.))
            .py(px(12.))
            .items_center()
            .border_t_1()
            .border_color(p.border)
            .child(div().flex_1().min_w_0().child(match side {
                true => self.side_install_button("side-install", cx).into_any_element(),
                false => self.install_computer_button(cx).into_any_element(),
            }))
            .child(more)
            .when(show_room, |d| d.child(self.room_switch(p, cx)))
    }

    pub(crate) fn install_computer_button(&self, cx: &mut Context<Self>) -> impl IntoElement {
        let shell = cx.entity().downgrade();
        Button::new("install-addon-computer")
            .outline()
            .w_full()
            .h(px(40.))
            .icon(IconName::Upload)
            .label(tr("Install from computer"))
            .dropdown_menu_with_anchor(Anchor::TopRight, move |menu, _, _| {
                let (file, folder) = (shell.clone(), shell.clone());
                menu.item(
                    PopupMenuItem::new(tr("Choose a file…"))
                        .icon(IconName::File)
                        .on_click(move |_, window, cx| {
                            file.update(cx, |s, cx| s.pick_addons(false, window, cx)).ok();
                        }),
                )
                .item(
                    PopupMenuItem::new(tr("Choose a folder…"))
                        .icon(IconName::FolderOpen)
                        .on_click(move |_, window, cx| {
                            folder.update(cx, |s, cx| s.pick_addons(true, window, cx)).ok();
                        }),
                )
            })
    }

    pub(super) fn list_heading(&self, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let vanilla = self.vanilla();
        let sort = self.addons.sort;
        let cols = super::row::Cols::for_width(self.addons.list_w);
        let (matched, total) = self.addons.shown;
        let shown: Vec<String> = shown_addons(&self.addons.list_items)
            .into_iter()
            .map(str::to_owned)
            .collect();
        let ticks = self.addons.selection.ticks(&shown);
        let select_all = (!vanilla && !shown.is_empty()).then(|| {
            div()
                .id("addons-tick-all")
                .cursor_pointer()
                .child(super::list::tick_box(ticks, p))
                .tooltip(|window, cx| Tooltip::new(tr("Select all shown")).build(window, cx))
                .on_click(cx.listener(move |this, _, _, cx| {
                    this.addons.selection.toggle_all(&shown);
                    cx.notify();
                }))
        });
        let title = match (vanilla, sort) {
            (true, _) => tr("Addon").to_owned(),
            (false, Sort::LoadOrder) => tr("Addon, lower in the list wins").to_owned(),
            (false, s) => trf!("Addon, sorted by {sort}", sort = s.label().to_lowercase()),
        };
        let col = |w: f32, text: &'static str| div().w(px(w)).flex_shrink_0().truncate().child(text);
        h_flex()
            .flex_shrink_0()
            .h(px(38.))
            .pl(px(14.))
            .pr(px(20.))
            .gap(px(super::row::COL_GAP))
            .items_center()
            .text_size(px(13.))
            .text_color(p.text_placeholder)
            .border_y_1()
            .border_color(p.border)
            .child(
                div()
                    .w(px(super::row::LEAD))
                    .flex_shrink_0()
                    .flex()
                    .justify_end()
                    .children(select_all),
            )
            .child(
                h_flex()
                    .flex_1()
                    .min_w_0()
                    .gap(px(8.))
                    .child(div().truncate().child(title))
                    .when(matched != total, |d| {
                        d.child(div().flex_shrink_0().child(trf!(
                            "{matched} of {total}",
                            matched = matched,
                            total = total
                        )))
                    }),
            )
            .when(cols.shown(), |d| {
                d.child(col(cols.category, tr("Category")))
                    .child(col(cols.from, tr("From")))
                    .child(col(cols.notes, tr("Notes")))
            })
            .child(
                div()
                    .w(px(cols.on))
                    .flex_shrink_0()
                    .flex()
                    .justify_end()
                    .child(tr("On")),
            )
            .into_any_element()
    }
}

impl Shell {
    /// The strip over the list while addons have updates: how many, Show to list them and
    /// Update all for the ones the play bar would update.
    fn updates_strip(&self, p: Palette, cx: &mut Context<Self>) -> Option<Div> {
        if self.vanilla() {
            return None;
        }
        let ready: Vec<&str> = self
            .lib()
            .listed()
            .filter(|m| self.update_ready(m))
            .map(|m| m.manifest.name.as_str())
            .collect();
        if ready.is_empty() {
            return None;
        }
        let due = self.addon_updates().len();
        let running = self.updating_addons();
        let showing = chosen(&self.addons.facets, Group::State) == [Facet::State(State::Update)];
        let show = (!showing).then(|| {
            Button::new("updates-show")
                .ghost()
                .tap_sm()
                .label(tr("Show"))
                .on_click(cx.listener(|this, _, _, cx| {
                    pick(
                        &mut this.addons.facets,
                        Group::State,
                        Some(Facet::State(State::Update)),
                    );
                    cx.notify();
                }))
        });
        let waits = self.playing_in_place();
        let update = (due > 0 || running).then(|| {
            Button::new("updates-all")
                .primary()
                .tap_sm()
                .icon(IconName::CircleArrowUp)
                .loading(running)
                .disabled(running || waits.is_some())
                .label(update_all_label(running, due, ready.len()))
                .when_some(waits, |b, game| {
                    b.tooltip(crate::features::browser::close_to_update(game))
                })
                .on_click(cx.listener(|this, _, window, cx| this.update_addons(window, cx)))
        });
        Some(
            h_flex()
                .mx(px(GUTTER))
                .mb(px(12.))
                .px(px(14.))
                .py(px(8.))
                .gap(px(12.))
                .flex_shrink_0()
                .items_center()
                .rounded(px(8.))
                .border_1()
                .border_color(p.accent.opacity(0.45))
                .bg(p.accent.opacity(0.08))
                .child(
                    Icon::new(IconName::CircleArrowUp)
                        .size(px(18.))
                        .flex_shrink_0()
                        .text_color(p.accent),
                )
                .child(
                    div()
                        .flex_shrink_0()
                        .text_size(px(14.))
                        .font_weight(FontWeight::SEMIBOLD)
                        .child(trn(
                            ready.len(),
                            "{count} update available",
                            "{count} updates available",
                        )),
                )
                .child(
                    div()
                        .flex_1()
                        .min_w_0()
                        .truncate()
                        .text_size(px(13.))
                        .text_color(p.text_muted)
                        .child(ready.join(", ")),
                )
                .children(show)
                .children(update),
        )
    }
}

impl Shell {
    /// The strip over the list in the vanilla profile: it plays without addons, and Switch to
    /// the first profile that has them.
    fn vanilla_note(&self, p: Palette, cx: &mut Context<Self>) -> Option<Div> {
        if !self.vanilla() {
            return None;
        }
        let other = self
            .lib()
            .profiles
            .iter()
            .find(|pr| !pr.vanilla())
            .map(|pr| pr.name.clone());
        let switch = other.map(|name| {
            Button::new("vanilla-switch")
                .outline()
                .tap_sm()
                .label(trf!("Switch to {name}", name = name))
                .on_click(cx.listener(move |this, _, window, cx| this.switch_profile(&name, window, cx)))
        });
        Some(
            h_flex()
                .mx(px(GUTTER))
                .mb(px(12.))
                .px(px(14.))
                .py(px(10.))
                .gap(px(12.))
                .flex_shrink_0()
                .items_center()
                .rounded(px(8.))
                .border_1()
                .border_color(p.border)
                .bg(p.surface)
                .child(
                    Icon::new(IconName::ShieldCheck)
                        .size(px(18.))
                        .flex_shrink_0()
                        .text_color(p.text_muted),
                )
                .child(
                    v_flex()
                        .flex_1()
                        .min_w_0()
                        .gap(px(2.))
                        .child(
                            div()
                                .text_size(px(14.))
                                .font_weight(FontWeight::SEMIBOLD)
                                .child(match self.games.side() {
                                    Some(side) => trf!(
                                        "{vanilla} plays {game} without addons",
                                        vanilla = VANILLA,
                                        game = side.def.info.name
                                    ),
                                    None => trf!("{vanilla} plays F1 25 without addons", vanilla = VANILLA),
                                }),
                        )
                        .child(div().text_size(px(13.)).text_color(p.text_muted).child(tr(
                            "Your addons stay installed. Switch to a profile to turn them on and set their order.",
                        ))),
                )
                .children(switch),
        )
    }
}

/// The label of the strip's update button: Update all when it updates every addon that has one,
/// else how many it updates.
pub(super) fn update_all_label(running: bool, due: usize, ready: usize) -> String {
    match running {
        true => tr("Updating…").to_owned(),
        false if due >= ready => tr("Update all").to_owned(),
        false => trn(due, "Update {count} addon", "Update {count} addons"),
    }
}

/// How many listed addons the Addons page's subtitle says are installed and on. Built-in ones aren't counted, as
/// the play bar doesn't count them.
pub(super) fn subtitle_counts<'a>(
    listed: impl Iterator<Item = &'a AddonItem>,
    on: impl Fn(&AddonItem) -> bool,
) -> (usize, usize) {
    listed
        .filter(|m| m.source != Source::Builtin)
        .fold((0, 0), |(installed, n), m| {
            (installed + 1, n + usize::from(on(m)))
        })
}

impl Shell {
    fn addons_subtitle(&self) -> String {
        let (installed, on) = subtitle_counts(self.lib().listed(), |m| self.addon_on(m));
        let installed = trf!("{count} installed", count = installed);
        if self.vanilla() {
            installed
        } else {
            let line = match self.prefs.use_profiles {
                true => trf!(
                    "{installed} · {on} on in {name}",
                    installed = installed,
                    on = on,
                    name = self.lib().profile.name
                ),
                false => trf!("{installed} · {on} on", installed = installed, on = on),
            };
            match self.attention() {
                0 => line,
                n => trf!(
                    "{line} · {amount}",
                    line = line,
                    amount = trn(
                        n,
                        "{count} addon needs attention",
                        "{count} addons need attention"
                    )
                ),
            }
        }
    }

    fn pending_note(&self, p: Palette) -> Option<Div> {
        (!self.vanilla() && !self.lib().rebuild.is_empty()).then(|| {
            let note = trn(
                self.lib().rebuild.len(),
                "{count} database setting changed since the last build · the next launch rebuilds {name}",
                "{count} database settings changed since the last build · the next launch rebuilds {name}",
            );
            h_flex()
                .px(px(GUTTER))
                .pb(px(12.))
                .gap(px(8.))
                .flex_shrink_0()
                .text_size(px(13.))
                .text_color(p.text_muted)
                .child(
                    Icon::new(IconName::CircleAlert)
                        .size(px(14.))
                        .text_color(p.warning),
                )
                .child(fill(&note, &[("name", self.lib().profile.name.to_string())]))
        })
    }

    fn tracks_note(&self, p: Palette, cx: &mut Context<Self>) -> Option<Div> {
        let hidden = self.lib().addons.iter().filter(|m| m.track).count()
            - self.lib().listed().filter(|m| m.track).count();
        self.lib().tracks_page.filter(|_| hidden > 0).map(|i| {
            h_flex()
                .px(px(GUTTER))
                .pb(px(12.))
                .gap(px(8.))
                .flex_shrink_0()
                .items_center()
                .text_size(px(13.))
                .text_color(p.text_muted)
                .child(Icon::new(IconName::Map).size(px(14.)))
                .child(trn(
                    hidden,
                    "{count} track addon is on the Tracks page",
                    "{count} track addons are on the Tracks page",
                ))
                .child(
                    Button::new("open-tracks")
                        .ghost()
                        .tap_sm()
                        .label(tr("Open Tracks"))
                        .on_click(cx.listener(move |this, _, _, cx| this.open_page(Page::Section(i), cx))),
                )
        })
    }
}

#[cfg(test)]
mod tests {
    use super::{subtitle_counts, update_all_label};
    use crate::services::library::{AddonItem, Source};
    use swofty_core::manifest::AddonManifest;

    fn item(id: &str, source: Source, enabled: bool, locked: bool) -> AddonItem {
        let manifest = AddonManifest::parse(&format!(
            r#"{{"schema_version":1,"id":"{id}","name":"{id}","version":"1.0.0","author":"t","compat":{{"game":"f1_25"}}}}"#
        ))
        .unwrap();
        AddonItem {
            manifest,
            enabled,
            locked,
            icon: None,
            track: false,
            package: false,
            source,
            left_out: Vec::new(),
        }
    }

    #[test]
    fn the_subtitle_counts_addons_on_as_the_play_bar_does_without_the_built_in_ones() {
        let addons = [
            item(swofty_core::addons::builtin::CORE_ID, Source::Builtin, true, true),
            item("t.weekend", Source::Installed, true, false),
            item("t.track", Source::Installed, true, false),
            item("t.off", Source::Installed, false, false),
            item("t.db", Source::DbEditor, true, false),
        ];
        let on = |m: &AddonItem| m.enabled || m.locked;
        assert_eq!(subtitle_counts(addons.iter(), on), (4, 3));
        let bar = addons
            .iter()
            .filter(|m| m.source != Source::Builtin && m.enabled)
            .count();
        assert_eq!(subtitle_counts(addons.iter(), on).1, bar);
        assert_eq!(subtitle_counts(addons[..1].iter(), on), (0, 0));
    }

    #[test]
    fn the_update_button_says_all_only_when_it_updates_every_one() {
        assert_eq!(update_all_label(false, 3, 3), "Update all");
        assert_eq!(update_all_label(false, 2, 3), "Update 2 addons");
        assert_eq!(update_all_label(false, 1, 3), "Update 1 addon");
        assert_eq!(update_all_label(true, 0, 3), "Updating…");
    }
}
