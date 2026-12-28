//! Discover's Setups: the car setups drivers share from Time Trial, by season.

use std::time::Duration;

use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::input::{Input, InputEvent, InputState};
use gpui_kit::component::{Disableable, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_i18n::tr;

use super::board::SETUP_BUTTON;
use super::look::top_line;
use super::model::*;
use super::stage::{Heading, LOWEST, Shown};
use super::{Load, Online, art_urls};
use crate::shell::Shell;
use crate::shell::host::Host;
use crate::ui::EmptyState;
use crate::ui::format::lap_time;
use crate::ui::kit::{Btn, find, muted};
use crate::ui::scale::{self, Hit, font_px, px};
use crate::ui::theme::{Palette, ScrollArea};

const TYPING: Duration = Duration::from_millis(300);
/// What the bars over the page and a few rows of the list take of the window's height.
const BELOW: f32 = 205.;
const BARS: f32 = 190.;
/// In a window lower than this the car opens under its row and scrolls with the list.
const SHORT: f32 = LOWEST + BARS + BELOW;

/// The car gets the page's height without a few rows of the list, and never less than its boxes need.
fn stage_height(window: f32) -> f32 {
    (window - BARS - BELOW).clamp(LOWEST, 860.)
}

fn track_name(r: &SharedSetup) -> String {
    if r.wet {
        swofty_i18n::trf!("{track} (wet)", track = r.track)
    } else {
        r.track.clone()
    }
}

pub(super) struct Setups {
    list: Load<SetupList>,
    season: Option<String>,
    search: Option<Entity<InputState>>,
    query: String,
    /// A request waits or is under way: Show more would replace it.
    busy: bool,
    asked: u64,
}

impl Default for Setups {
    fn default() -> Self {
        Self {
            list: Load::Idle,
            season: None,
            search: None,
            query: String::new(),
            busy: false,
            asked: 0,
        }
    }
}

impl Online {
    pub(crate) fn enter_setups<H: Host<Self>>(host: &mut H, cx: &mut Context<H>) {
        Self::load_setups(host, 0, Duration::ZERO, cx);
    }

    /// Reads the setups from `offset` on after `wait`; a later call replaces one still waiting or under way.
    fn load_setups<H: Host<Self>>(host: &mut H, offset: u32, wait: Duration, cx: &mut Context<H>) {
        let (o, needs) = host.split();
        o.api.set_token(needs.token.map(str::to_owned));
        let s = &mut o.setups;
        s.asked += 1;
        s.busy = true;
        if offset == 0 && !matches!(s.list, Load::Ready(_)) {
            s.list = Load::Loading;
        }
        let (api, asked) = (o.api.clone(), s.asked);
        let (season, query) = (s.season.clone(), s.query.clone());
        cx.spawn(async move |this, cx| {
            cx.background_executor().timer(wait).await;
            let current = this.update(cx, |host, _| host.split().0.setups.asked == asked);
            if !current.unwrap_or(false) {
                return;
            }
            let page = cx
                .background_executor()
                .spawn(async move { api.setups(season.as_deref(), &query, offset) })
                .await;
            this.update(cx, |host, cx| {
                if host.split().0.setups.asked != asked {
                    return;
                }
                if let Ok(p) = &page {
                    let urls = art_urls(p.rows.iter().map(|r| &r.driver));
                    Self::prefetch(host, urls, cx);
                }
                let s = &mut host.split().0.setups;
                s.busy = false;
                match (offset, page, &mut s.list) {
                    (0, page, list) => *list = Load::from(page),
                    (_, Ok(next), Load::Ready(list)) => list.add(next),
                    _ => {}
                }
                cx.notify();
            })
            .ok();
        })
        .detach();
        cx.notify();
    }
}

impl Shell {
    fn setups_prepare(&mut self, window: &mut Window, cx: &mut Context<Self>) {
        self.online_prepare(window, cx);
        if self.online.setups.search.is_some() {
            return;
        }
        let search = cx.new(|cx| InputState::new(window, cx).placeholder(tr("Find a driver, car or track")));
        cx.subscribe(&search, |shell, input, event, cx| {
            let typed = input.read(cx).value().trim().to_owned();
            if matches!(event, InputEvent::Change) && typed != shell.online.setups.query {
                shell.online.setups.query = typed;
                Online::load_setups(shell, 0, TYPING, cx);
            }
        })
        .detach();
        self.online.setups.search = Some(search);
    }

    pub(crate) fn setups_page(
        &mut self,
        p: Palette,
        window: &mut Window,
        cx: &mut Context<Self>,
    ) -> AnyElement {
        self.setups_prepare(window, cx);
        let head = top_line(tr("Setups"))
            .child(div().flex_1())
            .child(
                div().w(px(280.)).child(find(
                    div().children(
                        self.online
                            .setups
                            .search
                            .as_ref()
                            .map(|s| Input::new(s).appearance(false)),
                    ),
                    false,
                    p,
                )),
            )
            .child(
                Btn::icon_only("setups-refresh", IconName::RefreshCw, p)
                    .tooltip(tr("Refresh"))
                    .on_click(cx.listener(|this, _, _, cx| Online::enter_setups(this, cx))),
            );
        let body = match &self.online.setups.list {
            Load::Idle | Load::Loading => self.skeleton(p, 6, 40.),
            Load::Failed(e) => EmptyState::new(IconName::CloudOff, tr("Can't load the setups"))
                .body(e.message.clone())
                .action(
                    Button::new("setups-retry")
                        .outline()
                        .tap_sm()
                        .icon(IconName::RefreshCw)
                        .label(tr("Try again"))
                        .on_click(cx.listener(|this, _, _, cx| Online::enter_setups(this, cx))),
                )
                .into_any_element(),
            Load::Ready(list) => {
                let list = list.clone();
                let room = window.viewport_size().height.as_f32() / scale::current();
                if list.seasons.is_empty() {
                    self.setups_none(room, p, cx)
                } else {
                    self.setups_list(&list, room, p, cx)
                }
            }
        };
        v_flex()
            .size_full()
            .child(head)
            .child(v_flex().flex_1().min_h_0().child(body))
            .into_any_element()
    }

    /// The bare car, to look around on, and how setups get here.
    fn setups_none(&mut self, room: f32, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let how = tr(
            "Set Share Car Setup to Yes when you pick your team in Time Trial, and the setups of your laps show up here.",
        );
        let shown = Shown {
            lap: "",
            setup: &Setup::default(),
            mine: None,
            car: "",
            heading: Some(Heading {
                title: tr("No setups yet").to_owned(),
                line: how.to_owned(),
            }),
        };
        match self.setup_stage(shown, stage_height(room + BELOW), p, cx) {
            Some(stage) => v_flex()
                .flex_1()
                .min_h_0()
                .scroll_y("setups-none")
                .child(stage)
                .into_any_element(),
            None => EmptyState::new(IconName::SlidersHorizontal, tr("No setups yet"))
                .body(how)
                .into_any_element(),
        }
    }

    fn setups_list(&mut self, list: &SetupList, room: f32, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let open = self.online.setup_open.clone();
        let short = room < SHORT;
        let on_car = list
            .rows
            .iter()
            .find(|r| open.as_deref() == Some(r.lap_id.as_str()))
            .or(list.rows.first().filter(|_| !short));
        let bare = Setup::default();
        let shown = Shown {
            lap: on_car.map_or("", |r| r.lap_id.as_str()),
            setup: on_car.map_or(&bare, |r| &r.setup),
            mine: None,
            car: on_car.map_or("", |r| r.car.as_str()),
            heading: on_car.map(|r| Heading {
                title: track_name(r),
                line: format!(
                    "{} \u{b7} {} \u{b7} {} \u{b7} {}",
                    r.driver.name,
                    r.car,
                    r.season,
                    lap_time(r.time_ms)
                ),
            }),
        };
        let mut stage = (!short || on_car.is_some())
            .then(|| self.setup_stage(shown, stage_height(room), p, cx))
            .flatten();
        let on_car = on_car
            .filter(|_| stage.is_some() && !short)
            .map(|r| r.lap_id.as_str());
        let picked = self.online.setups.season.as_deref();
        let all: u32 = list.seasons.iter().map(|s| s.setups).sum();
        let seasons = h_flex()
            .flex_wrap()
            .gap_x(px(22.))
            .gap_y(px(6.))
            .child(self.setups_season(None, tr("All seasons").to_owned(), all, picked.is_none(), p, cx))
            .children(list.seasons.iter().map(|s| {
                let on = picked == Some(s.id.as_str());
                self.setups_season(Some(s.id.clone()), s.name.clone(), s.setups, on, p, cx)
            }));
        let wide = self.layout.content_width >= 1000. && picked.is_none();
        let mut rows: Vec<AnyElement> = Vec::new();
        for r in &list.rows {
            rows.push(self.setups_row(r, wide, on_car == Some(r.lap_id.as_str()), p, cx));
            if on_car.is_none() && open.as_deref() == Some(r.lap_id.as_str()) {
                let car = stage.take();
                rows.push(car.unwrap_or_else(|| self.setup_panel(&r.setup, None, p, cx)));
            }
        }
        let none = rows.is_empty().then(|| {
            div()
                .py(px(24.))
                .child(muted(tr("No setups match your search."), p))
        });
        let more = list.more().then(|| {
            let at = list.read;
            Button::new("setups-more")
                .outline()
                .tap_sm()
                .disabled(self.online.setups.busy)
                .label(if self.online.setups.busy {
                    tr("Loading…")
                } else {
                    tr("Show more setups")
                })
                .on_click(cx.listener(move |this, _, _, cx| {
                    Online::load_setups(this, at, Duration::ZERO, cx);
                }))
        });
        v_flex()
            .flex_1()
            .min_h_0()
            .children(stage)
            .child(
                v_flex()
                    .flex_1()
                    .min_h_0()
                    .scroll_y("setups-list")
                    .px(px(28.))
                    .pt(px(12.))
                    .pb(px(28.))
                    .gap(px(16.))
                    .child(seasons)
                    .child(v_flex().children(rows).children(none))
                    .children(more),
            )
            .into_any_element()
    }

    fn setups_season(
        &self,
        id: Option<String>,
        name: String,
        count: u32,
        on: bool,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> AnyElement {
        h_flex()
            .id(SharedString::from(format!(
                "setups-season-{}",
                id.as_deref().unwrap_or("all")
            )))
            .gap(px(6.))
            .items_baseline()
            .cursor_pointer()
            .text_size(font_px(14.))
            .text_color(if on { p.text } else { p.text_muted })
            .when(on, |d| d.font_weight(FontWeight::BOLD))
            .hover(move |s| s.text_color(p.text))
            .child(name)
            .child(
                div()
                    .text_size(font_px(12.))
                    .text_color(p.text_placeholder)
                    .child(count.to_string()),
            )
            .on_click(cx.listener(move |this, _, _, cx| {
                if this.online.setups.season != id {
                    this.online.setups.season = id.clone();
                    Online::load_setups(this, 0, Duration::ZERO, cx);
                }
            }))
            .into_any_element()
    }

    fn setups_row(
        &self,
        r: &SharedSetup,
        season: bool,
        on_car: bool,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> AnyElement {
        let driver = r.driver.clone();
        let quiet = |width: f32, text: String| {
            div()
                .w(px(width))
                .flex_shrink_0()
                .truncate()
                .text_size(font_px(13.))
                .text_color(p.text_muted)
                .child(text)
        };
        h_flex()
            .id(SharedString::from(format!("shared-setup-{}", r.lap_id)))
            .min_h(px(44.))
            .gap(px(14.))
            .items_center()
            .border_t_1()
            .border_color(p.border_variant)
            .child(
                div()
                    .w(px(240.))
                    .flex_shrink_0()
                    .truncate()
                    .font_weight(FontWeight::MEDIUM)
                    .when(on_car, |d| d.text_color(p.accent_hi))
                    .child(track_name(r)),
            )
            .child(
                h_flex()
                    .id(SharedString::from(format!("setup-driver-{}", r.lap_id)))
                    .flex_1()
                    .min_w_0()
                    .gap(px(10.))
                    .items_center()
                    .cursor_pointer()
                    .hover(move |s| s.text_color(p.accent_hover))
                    .child(self.tt_face(&r.driver, 26., p))
                    .child(div().truncate().child(r.driver.name.clone()))
                    .on_click(cx.listener(move |this, _, _, cx| {
                        Online::go(this, super::Target::Profile(driver.clone()), cx);
                    })),
            )
            .child(quiet(130., r.car.clone()))
            .when(season, |d| d.child(quiet(170., r.season.clone())))
            .child(
                div()
                    .w(px(88.))
                    .flex_shrink_0()
                    .font_weight(FontWeight::BOLD)
                    .child(lap_time(r.time_ms)),
            )
            .child(
                h_flex()
                    .w(px(SETUP_BUTTON))
                    .flex_shrink_0()
                    .justify_end()
                    .child(if on_car {
                        div()
                            .px(px(8.))
                            .text_size(font_px(13.))
                            .text_color(p.accent_hi)
                            .child(tr("On the car"))
                            .into_any_element()
                    } else {
                        self.setup_button(&format!("shared-{}", r.lap_id), &r.lap_id, cx)
                            .ghost()
                            .tap_sm()
                            .into_any_element()
                    }),
            )
            .into_any_element()
    }
}
