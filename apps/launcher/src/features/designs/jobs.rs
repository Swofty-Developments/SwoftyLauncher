//! What Car Designs does off the UI thread: the server's list and its pages, the thumbnails, a design's download and
//! its hand-over to Car Designer, and the deletes and reports.

use std::path::PathBuf;
use std::sync::{Arc, Mutex};
use std::time::Instant;

use gpui_kit::component::WindowExt;
use gpui_kit::*;
use swofty_core::games::f1_25::designs::api::Client;
use swofty_core::games::f1_25::designs::{Design, Query, Sort};
use swofty_core::online::server::api::ApiError;
use swofty_core::view::Event;
use swofty_i18n::{tr, trf};

use super::{ADDON, CACHE_DIR, Hand, PAGE_SIZE, SEARCH_WAIT, THUMBS_DIR, cache_name, mock};
use crate::features::browser::Browser;
use crate::features::sections::{Reporter, import_paths};
use crate::shell::notices::{Notification, Notify};
use crate::shell::{Page, Shell};

/// How many designs are read, for the same car and for any, to find those like the open one.
const POOL: u64 = 60;

/// Where Car Designer stands on this computer for a hand-over.
#[derive(Clone, Debug, PartialEq, Eq)]
pub(crate) enum CarDesigner {
    /// On, with its design section, which takes the click of the hand-over.
    Ready(String),
    Off,
    Missing,
    Unlisted,
    NoSection,
}

/// Car Designer's state from what the launcher knows: installed, on, listed in the catalog, and its design section.
pub(crate) fn designer_state(
    installed: bool,
    enabled: bool,
    listed: bool,
    section: Option<String>,
) -> CarDesigner {
    match (installed, enabled, section) {
        (true, false, _) => CarDesigner::Off,
        (true, true, Some(section)) => CarDesigner::Ready(section),
        (true, true, None) => CarDesigner::NoSection,
        (false, _, _) if listed => CarDesigner::Missing,
        (false, _, _) => CarDesigner::Unlisted,
    }
}

impl Shell {
    pub(crate) fn designs_client(&self) -> Client {
        Client::new(
            swofty_core::catalog::base_url(),
            self.account.session.as_ref().map(|s| s.token.clone()),
        )
    }

    pub(crate) fn car_designer(&self) -> CarDesigner {
        let section = self
            .lib()
            .sections
            .iter()
            .find(|s| s.addon == ADDON && s.is_design())
            .map(|s| s.spec.id.clone());
        designer_state(
            self.installed_version(ADDON).is_some(),
            self.library.profile.enabled().any(|id| id == ADDON),
            self.browser.find(ADDON).is_some(),
            section,
        )
    }

    /// Opens the Car Designs section, and the page of `id` when one is given.
    pub(crate) fn open_car_designs(&mut self, id: Option<&str>, cx: &mut Context<Self>) {
        if self.navigation.page != Page::CarDesigns {
            self.open_page(Page::CarDesigns, cx);
        }
        match id {
            Some(id) => self.open_design(id, cx),
            None => self.close_design(cx),
        }
        self.enter_designs(cx);
    }

    pub(crate) fn enter_designs(&mut self, cx: &mut Context<Self>) {
        if self.designs.stale() {
            self.fetch_designs(true, cx);
        }
    }

    /// Searches once the player stops typing for a moment.
    pub(crate) fn search_designs_later(&mut self, cx: &mut Context<Self>) {
        self.designs.typed += 1;
        let typed = self.designs.typed;
        cx.spawn(async move |this, cx| {
            cx.background_executor().timer(SEARCH_WAIT).await;
            this.update(cx, |this, cx| {
                if this.designs.typed == typed {
                    this.fetch_designs(true, cx);
                }
            })
            .ok();
        })
        .detach();
    }

    pub(crate) fn design_query(&self, offset: u64, cx: &App) -> Query {
        Query {
            search: self.designs.search.read(cx).value().trim().to_owned(),
            sort: self.designs.sort,
            kind: self.designs.kind,
            car: None,
            season: self.designs.season.clone(),
            by: None,
            offset,
            limit: PAGE_SIZE,
        }
    }

    /// Lists the designs: the first page again when `reset`, else the next one after those shown.
    pub(crate) fn fetch_designs(&mut self, reset: bool, cx: &mut Context<Self>) {
        if self.designs.fetching && !reset {
            return;
        }
        if reset {
            self.designs.epoch += 1;
        }
        if crate::features::social::mock() {
            let page = mock::page();
            let d = &mut self.designs;
            d.list = page.designs;
            d.total = page.total;
            d.checked = Some(Instant::now());
            d.reached = true;
            d.trouble = None;
            cx.notify();
            return;
        }
        let epoch = self.designs.epoch;
        let offset = if reset { 0 } else { self.designs.list.len() as u64 };
        let query = self.design_query(offset, cx);
        self.designs.fetching = true;
        let client = self.designs_client();
        cx.spawn(async move |this, cx| {
            let listed = cx
                .background_executor()
                .spawn(async move { client.list(&query) })
                .await;
            this.update(cx, |this, cx| {
                let d = &mut this.designs;
                if d.epoch != epoch {
                    return;
                }
                d.fetching = false;
                d.checked = Some(Instant::now());
                match listed {
                    Ok(page) => {
                        if reset {
                            d.list = page.designs;
                        } else {
                            d.list.extend(page.designs);
                        }
                        d.total = page.total;
                        d.reached = true;
                        d.trouble = None;
                    }
                    Err(e) => {
                        crate::app::app_log::action("list the car designs").failed(&e);
                        d.reached = false;
                        d.trouble = Some(e.message);
                    }
                }
                this.load_design_images(cx);
                cx.notify();
            })
            .ok();
        })
        .detach();
        cx.notify();
    }

    /// Loads the pictures of the designs shown that are not loaded yet.
    pub(crate) fn load_design_images(&mut self, cx: &mut Context<Self>) {
        let client = self.designs_client();
        let urls: Vec<String> = self
            .designs
            .list
            .iter()
            .chain(self.designs.detail.iter())
            .chain(&self.designs.pool)
            .filter_map(|d| client.thumbnail_url(d))
            .collect();
        let wanted: Vec<String> = urls
            .into_iter()
            .filter(|u| !self.designs.images.contains_key(u) && self.designs.asked.insert(u.clone()))
            .collect();
        if wanted.is_empty() {
            return;
        }
        let dir = self
            .store
            .root
            .join(swofty_core::catalog::CACHE_DIR)
            .join(THUMBS_DIR);
        cx.spawn(async move |this, cx| {
            let loaded = cx
                .background_executor()
                .spawn(async move {
                    wanted
                        .into_iter()
                        .filter_map(|u| crate::features::news::image(&dir, &u).map(|i| (u, i)))
                        .collect::<Vec<_>>()
                })
                .await;
            this.update(cx, |this, cx| {
                this.designs.images.extend(loaded);
                cx.notify();
            })
            .ok();
        })
        .detach();
    }

    /// Opens the page of design `id`, with the full design fetched behind it.
    pub(crate) fn open_design(&mut self, id: &str, cx: &mut Context<Self>) {
        let d = &mut self.designs;
        d.open = Some(id.to_owned());
        d.detail = d.design(id).cloned();
        d.detail_smooth.cancel();
        d.detail_scroll.set_offset(Point::default());
        cx.notify();
        if crate::features::social::mock() {
            return;
        }
        let client = self.designs_client();
        let id = id.to_owned();
        cx.spawn(async move |this, cx| {
            let got = cx
                .background_executor()
                .spawn({
                    let id = id.clone();
                    async move {
                        let design = client.get(&id)?;
                        let like = |car: Option<String>| Query {
                            sort: Sort::Trending,
                            car,
                            limit: POOL,
                            ..Query::default()
                        };
                        let mut pool = Vec::new();
                        for query in [like(Some(design.car.id.clone())), like(None)] {
                            match client.list(&query) {
                                Ok(page) => pool.extend(page.designs),
                                Err(e) => {
                                    crate::app::app_log::action("list designs like the open one").failed(&e);
                                }
                            }
                        }
                        Ok::<_, ApiError>((design, pool))
                    }
                })
                .await;
            this.update(cx, |this, cx| {
                if this.designs.open.as_deref() != Some(id.as_str()) {
                    return;
                }
                match got {
                    Ok((design, pool)) => {
                        this.designs.detail = Some(design);
                        this.designs.pool = pool;
                    }
                    Err(e) => crate::app::app_log::action("open a car design").failed(&e),
                }
                this.load_design_images(cx);
                cx.notify();
            })
            .ok();
        })
        .detach();
    }

    pub(crate) fn close_design(&mut self, cx: &mut Context<Self>) {
        self.designs.open = None;
        self.designs.detail = None;
        cx.notify();
    }

    /// Use in the game, or Open in Car Designer: Car Designer must be on, the design is downloaded into the cache and
    /// imported as a drop would import it, then the add-on gets the click for it.
    pub(crate) fn hand_over(&mut self, id: &str, hand: Hand, window: &mut Window, cx: &mut Context<Self>) {
        match self.car_designer() {
            CarDesigner::Ready(section) => self.download_for_hand_over(id, hand, section, window, cx),
            CarDesigner::NoSection => window.notify(
                Notification::error(tr("Car Designer has no design section in this version")),
                cx,
            ),
            CarDesigner::Off => self.ask_car_designer(hand, true, window, cx),
            CarDesigner::Missing => self.ask_car_designer(hand, false, window, cx),
            CarDesigner::Unlisted => window.notify(Notification::info(tr("Car Designer isn't out yet")), cx),
        }
    }

    fn download_for_hand_over(
        &mut self,
        id: &str,
        hand: Hand,
        section: String,
        window: &mut Window,
        cx: &mut Context<Self>,
    ) {
        if !self.designs.working.insert(id.to_owned()) {
            return;
        }
        cx.notify();
        let client = self.designs_client();
        let cache: PathBuf = self
            .store
            .root
            .join(swofty_core::catalog::CACHE_DIR)
            .join(CACHE_DIR);
        let (for_job, for_ui) = (id.to_owned(), id.to_owned());
        cx.spawn_in(window, async move |this, cx| {
            let fetched = cx
                .background_executor()
                .spawn(async move {
                    let design = client.get(&for_job)?;
                    std::fs::create_dir_all(&cache).map_err(|e| ApiError::network(e.to_string()))?;
                    client.download(&design, &cache.join(cache_name(&for_job)))
                })
                .await;
            this.update_in(cx, |this, window, cx| {
                this.designs.working.remove(&for_ui);
                match fetched {
                    Ok(path) => this.import_design(path, &for_ui, hand, section, window, cx),
                    Err(e) => {
                        crate::app::app_log::action("download a car design").failed(&e);
                        window.notify(
                            Notification::error(e.message).title(tr("Couldn't get the design")),
                            cx,
                        );
                    }
                }
                cx.notify();
            })
            .ok();
        })
        .detach();
    }

    fn import_design(
        &mut self,
        path: PathBuf,
        id: &str,
        hand: Hand,
        section: String,
        window: &mut Window,
        cx: &mut Context<Self>,
    ) {
        let store = self.store.clone();
        let registry = self.library.registry.clone();
        let profile = self.library.profile.clone();
        let install = self.game.install.clone();
        let id = id.to_owned();
        cx.spawn_in(window, async move |this, cx| {
            let (_done, failed, unclaimed) = cx
                .background_executor()
                .spawn({
                    let paths = vec![path];
                    async move {
                        let reporter = Reporter(Arc::new(Mutex::new(None)));
                        import_paths(&store, &registry, &profile, install.as_ref(), &paths, &reporter)
                    }
                })
                .await;
            this.update_in(cx, |this, window, cx| {
                if !failed.is_empty() || !unclaimed.is_empty() {
                    let why = match failed.is_empty() {
                        true => tr("Car Designer didn't take the design file").to_owned(),
                        false => failed.join("\n"),
                    };
                    window.notify(Notification::error(why), cx);
                    return;
                }
                this.reload(cx);
                let control = format!("{ADDON}/{section}/design");
                this.send(
                    ADDON,
                    &section,
                    control,
                    Event::Click { id: hand.click(&id) },
                    window,
                    cx,
                );
            })
            .ok();
        })
        .detach();
    }

    /// Car Designer is off or not installed: one dialog asks; on Yes it is turned on or installed, and the player
    /// presses Use or Open again once it is ready.
    pub(crate) fn ask_car_designer(
        &mut self,
        hand: Hand,
        off: bool,
        window: &mut Window,
        cx: &mut Context<Self>,
    ) {
        let shell = cx.entity().downgrade();
        let (title, text, ok) = match off {
            true => (
                tr("Turn on Car Designer?"),
                tr("This design needs Car Designer. Turn it on to use the design; it stays on after this."),
                tr("Turn on"),
            ),
            false => (
                tr("Install Car Designer?"),
                tr(
                    "This design needs Car Designer. Install it to use the design; Discover installs it the usual way.",
                ),
                tr("Install"),
            ),
        };
        window.open_alert_dialog(cx, move |alert, _, _| {
            let shell = shell.clone();
            alert
                .title(title)
                .description(text)
                .footer(crate::ui::Answers::new(ok))
                .on_ok(move |_, window, cx| {
                    shell
                        .update(cx, |s, cx| {
                            match off {
                                true => s.set_addon_enabled(ADDON, true, window, cx),
                                false => Browser::install(s, ADDON, cx),
                            }
                            window.notify(
                                Notification::info(trf!(
                                    "Press {action} again once Car Designer is ready.",
                                    action = match hand {
                                        Hand::Use => tr("Use in the game"),
                                        Hand::Edit => tr("Open in Car Designer"),
                                    }
                                )),
                                cx,
                            );
                        })
                        .ok();
                    true
                })
        });
    }

    pub(crate) fn delete_design(&mut self, id: &str, window: &mut Window, cx: &mut Context<Self>) {
        if !self.designs.working.insert(id.to_owned()) {
            return;
        }
        let client = self.designs_client();
        let id = id.to_owned();
        cx.spawn_in(window, async move |this, cx| {
            let deleted = cx
                .background_executor()
                .spawn({
                    let id = id.clone();
                    async move { client.delete(&id) }
                })
                .await;
            this.update_in(cx, |this, window, cx| {
                this.designs.working.remove(&id);
                match deleted {
                    Ok(()) => {
                        this.designs.list.retain(|d| d.id != id);
                        this.designs.total = this.designs.total.saturating_sub(1);
                        if this.designs.open.as_deref() == Some(id.as_str()) {
                            this.close_design(cx);
                        }
                        window.notify(Notification::success(tr("Deleted the design")), cx);
                    }
                    Err(e) => {
                        crate::app::app_log::action("delete a car design").failed(&e);
                        window.notify(Notification::error(e.message), cx);
                    }
                }
                cx.notify();
            })
            .ok();
        })
        .detach();
    }

    /// Whether the signed-in player published `design`.
    pub(crate) fn owns_design(&self, design: &Design) -> bool {
        self.account
            .session
            .as_ref()
            .and_then(|s| s.id.as_deref())
            .is_some_and(|me| me == design.uploader.id)
    }

    /// The Design tab of Car Designer, for a link or a button: said why not when the add-on can't show it.
    pub(crate) fn car_designer_tab(&mut self, window: &mut Window, cx: &mut Context<Self>) {
        match self.car_designer() {
            CarDesigner::Ready(_) => self.open_page(Page::Design(0), cx),
            other => self.say_car_designer_unavailable(&other, window, cx),
        }
    }

    /// A `swofty://car-designer/publish/<id>` link: the add-on asks for the publish dialog of its local design.
    pub(crate) fn car_designer_publish(&mut self, local: &str, window: &mut Window, cx: &mut Context<Self>) {
        match self.car_designer() {
            CarDesigner::Ready(section) => {
                let control = format!("{ADDON}/{section}/publish");
                self.send(
                    ADDON,
                    &section,
                    control,
                    Event::Click {
                        id: format!("publish_design:{local}"),
                    },
                    window,
                    cx,
                );
            }
            other => self.say_car_designer_unavailable(&other, window, cx),
        }
    }

    fn say_car_designer_unavailable(
        &mut self,
        state: &CarDesigner,
        window: &mut Window,
        cx: &mut Context<Self>,
    ) {
        let text = match state {
            CarDesigner::Off => tr("Car Designer is off. Turn it on to use this link."),
            CarDesigner::Missing => tr("Car Designer isn't installed. Install it to use this link."),
            CarDesigner::Unlisted => tr("Car Designer isn't out yet"),
            CarDesigner::NoSection => tr("Car Designer has no design section in this version"),
            CarDesigner::Ready(_) => return,
        };
        window.notify(Notification::info(text), cx);
    }
}

#[cfg(test)]
mod tests {
    use super::{CarDesigner, designer_state};

    #[test]
    fn car_designer_is_ready_only_when_on_with_its_section() {
        let section = Some("design".to_owned());
        assert_eq!(
            designer_state(true, true, true, section.clone()),
            CarDesigner::Ready("design".to_owned())
        );
        assert_eq!(designer_state(true, false, true, section), CarDesigner::Off);
        assert_eq!(designer_state(true, true, true, None), CarDesigner::NoSection);
    }

    #[test]
    fn car_designer_not_installed_is_missing_when_listed_else_unlisted() {
        assert_eq!(designer_state(false, false, true, None), CarDesigner::Missing);
        assert_eq!(designer_state(false, false, false, None), CarDesigner::Unlisted);
    }
}
