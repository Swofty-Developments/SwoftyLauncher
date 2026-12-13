//! Swap tracks, over the Calendar section: pick a round of the season and the track it should be at, a stock track or
//! a custom track of an addon on, see the round before and after, and swap. A custom track the career doesn't race yet
//! goes in with one click on the round it fits best. Save then writes the career after the usual backup.

use std::collections::HashMap;
use std::sync::Arc;

use gpui_kit::assets::IconName;
use gpui_kit::component::button::{Button, ButtonVariants};
use gpui_kit::component::tooltip::Tooltip;
use gpui_kit::component::{Disableable, Icon, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use swofty_core::games::f1_manager_24::career::swap::{self, Choice, Custom, File, Offer, Round};
use swofty_core::games::f1_manager_24::career::{Career, names};
use swofty_i18n::{tr, trf};

use crate::shell::Shell;
use crate::shell::notices::{Notification, post};
use crate::ui::Callout;
use crate::ui::scale::{Hit, px};
use crate::ui::side_scroll_on;
use crate::ui::theme::Palette;

/// Whether a box run has shown the game races a track swapped into a career (run 20261213-033211-career: Bahrain
/// Reverse swapped into round 1 of a sample career, raced live to lap 9); the Calendar offers Swap tracks only then,
/// or with `SWOFTY_SHOW_UNPROVEN` set.
pub(crate) const SWAP_PROVEN: bool = true;

const ROUND_W: f32 = 156.;
const TRACK_W: f32 = 176.;
const PHOTO_H: f32 = 88.;
const SIDE_W: f32 = 236.;

fn shown() -> bool {
    SWAP_PROVEN || std::env::var_os("SWOFTY_SHOW_UNPROVEN").is_some()
}

/// A picture of an addon as an image the page can draw, by its file's extension.
fn image(file: &File) -> Option<Arc<Image>> {
    let format = match file.ext.as_str() {
        "svg" => ImageFormat::Svg,
        "png" => ImageFormat::Png,
        "jpg" | "jpeg" => ImageFormat::Jpeg,
        "webp" => ImageFormat::Webp,
        _ => return None,
    };
    Some(Arc::new(Image::from_bytes(format, file.bytes.clone())))
}

/// A day of the career without its year: `2 Mar`.
fn short_day(day: i64) -> String {
    let shown = names::shown(day);
    shown.split(',').next().unwrap_or(&shown).to_owned()
}

/// The Swap tracks area of the open career.
pub(crate) struct Swap {
    /// The custom tracks of the addons on, with their flags and photos by their place in the list.
    customs: Vec<Custom>,
    flags: HashMap<usize, Arc<Image>>,
    photos: HashMap<usize, Arc<Image>>,
    offer: Option<Offer>,
    /// The round picked, by RaceID, and the track picked for it, by TrackID.
    round: Option<i64>,
    track: Option<i64>,
    rounds_scroll: ScrollHandle,
    tracks_scroll: ScrollHandle,
}

impl Default for Swap {
    fn default() -> Self {
        Self {
            customs: Vec::new(),
            flags: HashMap::new(),
            photos: HashMap::new(),
            offer: None,
            round: None,
            track: None,
            rounds_scroll: ScrollHandle::new(),
            tracks_scroll: ScrollHandle::new(),
        }
    }
}

impl Swap {
    fn set_customs(&mut self, customs: Vec<Custom>) {
        let pictures = |pick: fn(&Custom) -> Option<&File>| {
            customs
                .iter()
                .enumerate()
                .filter_map(|(i, c)| Some((i, image(pick(c)?)?)))
                .collect()
        };
        self.flags = pictures(|c| c.flag.as_ref());
        self.photos = pictures(|c| c.photo.as_ref());
        self.customs = customs;
    }

    /// Reads what the area offers again from `career`, and lets go of a pick it no longer has.
    pub(crate) fn reload(&mut self, career: &Career) {
        self.offer = career.swap_offer(&self.customs).ok();
        let Some(offer) = self.offer.as_ref() else {
            return;
        };
        let round = self
            .round
            .and_then(|r| offer.round(r))
            .filter(|r| r.fixed.is_none());
        if round.is_none() {
            self.round = None;
        }
        let track = self.track.and_then(|t| offer.choice(t));
        if track.is_none() || round.is_some_and(|r| Some(r.track) == self.track) {
            self.track = None;
        }
    }

    /// The flag a round or a track shows: its custom track's own, or its country's.
    fn flag(
        &self,
        custom: Option<usize>,
        country: Option<i64>,
        flags: &HashMap<i64, Arc<Image>>,
    ) -> Option<Arc<Image>> {
        custom
            .and_then(|i| self.flags.get(&i))
            .or_else(|| country.and_then(|c| flags.get(&c)))
            .cloned()
    }

    /// The photo a round or a track shows: its custom track's own, or the stock photo of its slot or base track.
    fn photo(
        &self,
        custom: Option<usize>,
        stock: i64,
        photos: &HashMap<i64, Arc<Image>>,
    ) -> Option<Arc<Image>> {
        custom
            .and_then(|i| self.photos.get(&i))
            .or_else(|| photos.get(&stock))
            .cloned()
    }
}

/// How a track looks on the page: its name, flag and photo.
struct Look {
    name: String,
    flag: Option<Arc<Image>>,
    photo: Option<Arc<Image>>,
    custom: bool,
}

fn flag_box(flag: Option<Arc<Image>>, w: f32, p: Palette) -> Div {
    div()
        .w(px(w))
        .h(px(w * 2. / 3.))
        .flex_shrink_0()
        .rounded(px(2.))
        .overflow_hidden()
        .bg(p.hover)
        .children(flag.map(|f| img(f).size_full().object_fit(ObjectFit::Cover)))
}

fn photo_box(photo: Option<Arc<Image>>, h: f32, p: Palette) -> Div {
    div()
        .w_full()
        .h(px(h))
        .flex_shrink_0()
        .overflow_hidden()
        .bg(p.hover)
        .flex()
        .items_center()
        .justify_center()
        .child(match photo {
            Some(photo) => img(photo)
                .size_full()
                .object_fit(ObjectFit::Cover)
                .into_any_element(),
            None => Icon::new(IconName::Flag)
                .size(px(22.))
                .text_color(p.text_placeholder)
                .into_any_element(),
        })
}

fn tag(text: String, colour: Hsla, p: Palette) -> Div {
    div()
        .px(px(6.))
        .py(px(1.))
        .rounded(px(4.))
        .bg(colour.opacity(0.9))
        .text_size(px(10.))
        .font_weight(FontWeight::SEMIBOLD)
        .text_color(p.on_accent)
        .child(text)
}

impl Shell {
    /// Reads the custom tracks of the addons on, off the UI thread, for the open career's Swap tracks area and the
    /// names of the slots they take.
    pub(crate) fn career_read_customs(&mut self, cx: &mut Context<Self>) {
        if !shown() || self.save_editor.open.is_none() {
            return;
        }
        let root = self.store.root.clone();
        cx.spawn(async move |this, cx| {
            let customs = cx
                .background_executor()
                .spawn(async move { swap::customs(&root) })
                .await;
            this.update(cx, |this, cx| {
                if let Some(open) = this.save_editor.open.as_mut() {
                    if let Some(career) = open.career.as_mut()
                        && let Err(e) = career.name_tracks(&customs)
                    {
                        crate::app::app_log::note(&format!("db editor: custom track names: {e}"));
                    }
                    open.swap.set_customs(customs);
                }
                this.career_reload(cx);
            })
            .ok();
        })
        .detach();
    }

    fn career_swap_round(&mut self, race: i64, cx: &mut Context<Self>) {
        if let Some(open) = self.save_editor.open.as_mut() {
            let s = &mut open.swap;
            s.round = Some(race);
            let here = s.offer.as_ref().and_then(|o| o.round(race)).map(|r| r.track);
            if here.is_some() && here == s.track {
                s.track = None;
            }
            cx.notify();
        }
    }

    fn career_swap_pick(&mut self, track: i64, cx: &mut Context<Self>) {
        if let Some(open) = self.save_editor.open.as_mut() {
            open.swap.track = Some(track);
            cx.notify();
        }
    }

    /// Puts `track` on the round `race` in the working copy; Save writes it into the career.
    fn career_swap_apply(&mut self, race: i64, track: i64, cx: &mut Context<Self>) {
        if !self.save_editor.editable() {
            return;
        }
        let Some(open) = self.save_editor.open.as_mut() else {
            return;
        };
        let Some(career) = open.career.as_mut() else {
            return;
        };
        let name = open
            .swap
            .offer
            .as_ref()
            .and_then(|o| Some((o.round(race)?.round, o.choice(track)?.name.clone())));
        match career.swap_track(race, track, &open.swap.customs) {
            Ok(_) => {
                open.swap.round = None;
                open.swap.track = None;
                if let Some((round, name)) = name {
                    post(
                        Notification::success(trf!(
                            "Round {round} is now at {track}. Save to write it into the career.",
                            round = round,
                            track = name
                        )),
                        cx,
                    );
                }
            }
            Err(e) => post(Notification::warning(e.to_string()), cx),
        }
        self.career_reload(cx);
    }

    fn career_swap_look(&self, custom: Option<usize>, country: Option<i64>, photo: i64, name: &str) -> Look {
        let open = self.save_editor.open.as_ref();
        let swap = open.map(|o| &o.swap);
        let pictures = open.map(|o| &o.pictures);
        Look {
            name: name.to_owned(),
            flag: swap
                .zip(pictures)
                .and_then(|(s, pi)| s.flag(custom, country, &pi.flags)),
            photo: swap
                .zip(pictures)
                .and_then(|(s, pi)| s.photo(custom, photo, &pi.tracks)),
            custom: custom.is_some(),
        }
    }

    /// The Swap tracks area over the Calendar section, while it is offered.
    pub(super) fn career_swap_tracks(&self, p: Palette, cx: &mut Context<Self>) -> Option<AnyElement> {
        let open = self.save_editor.open.as_ref()?;
        if !shown() || open.section() != Some("calendar") {
            return None;
        }
        let swap = &open.swap;
        let offer = swap.offer.as_ref()?;
        let prompts: Vec<AnyElement> = offer
            .prompts
            .iter()
            .filter_map(|prompt| {
                let c = swap.customs.get(prompt.custom)?;
                Some(self.career_swap_prompt(
                    c,
                    prompt.custom,
                    prompt.race.and_then(|r| offer.round(r)),
                    p,
                    cx,
                ))
            })
            .collect();
        let unbacked: Vec<AnyElement> = offer
            .unbacked
            .iter()
            .filter_map(|race| offer.round(*race))
            .map(|r| {
                Callout::warning(trf!(
                    "Round {round} is at the {track} slot, which no track addon on fills, so the game has no track to race there. Turn the track's addon on in Library, or swap the round to another track.",
                    round = r.round,
                    track = r.name
                ))
                .into_any_element()
            })
            .collect();
        let rounds: Vec<AnyElement> = offer
            .rounds
            .iter()
            .map(|r| self.career_swap_round_chip(r, p, cx))
            .collect();
        let picked = swap.round.and_then(|r| offer.round(r));
        let tracks: Vec<AnyElement> = offer
            .choices
            .iter()
            .map(|c| self.career_swap_track_card(offer, c, picked, p, cx))
            .collect();
        let rounds_row = h_flex()
            .id("career-swap-rounds")
            .w_full()
            .gap(px(8.))
            .pb(px(2.))
            .overflow_x_scroll()
            .restrict_scroll_to_axis()
            .children(rounds);
        let tracks_row = h_flex()
            .id("career-swap-tracks")
            .w_full()
            .gap(px(10.))
            .pb(px(2.))
            .overflow_x_scroll()
            .restrict_scroll_to_axis()
            .children(tracks);
        let step = |n: &str, text: &'static str| {
            h_flex()
                .gap(px(8.))
                .items_center()
                .child(
                    div()
                        .size(px(18.))
                        .flex_shrink_0()
                        .flex()
                        .items_center()
                        .justify_center()
                        .rounded_full()
                        .bg(p.selected)
                        .text_size(px(11.))
                        .font_weight(FontWeight::SEMIBOLD)
                        .text_color(p.accent)
                        .child(n.to_owned()),
                )
                .child(
                    div()
                        .text_size(px(12.))
                        .font_weight(FontWeight::MEDIUM)
                        .text_color(p.text_muted)
                        .child(text),
                )
        };
        let preview = picked
            .zip(swap.track.and_then(|t| offer.choice(t)))
            .map(|(round, choice)| self.career_swap_preview(offer, round, choice, p, cx));
        Some(
            v_flex()
                .flex_shrink_0()
                .mb(px(14.))
                .p(px(16.))
                .gap(px(12.))
                .rounded(px(12.))
                .border_1()
                .border_color(p.border_variant)
                .bg(p.surface)
                .child(
                    h_flex()
                        .gap(px(10.))
                        .items_center()
                        .child(Icon::new(IconName::ArrowRightLeft).size(px(18.)).text_color(p.accent))
                        .child(
                            div()
                                .text_size(px(16.))
                                .font_weight(FontWeight::SEMIBOLD)
                                .child(tr("Swap tracks")),
                        )
                        .child(
                            div()
                                .flex_1()
                                .min_w_0()
                                .text_size(px(12.))
                                .text_color(p.text_muted)
                                .child(tr(
                                    "Put another track on a round. Each round keeps its date and format. This season only: the next season's calendar is the game's own again.",
                                )),
                        ),
                )
                .children(prompts)
                .children(unbacked)
                .child(step("1", tr("Pick a round")))
                .child(side_scroll_on("career-swap-rounds-more", rounds_row, &swap.rounds_scroll, p.surface, p, cx))
                .child(step("2", tr("Pick its new track")))
                .child(side_scroll_on("career-swap-tracks-more", tracks_row, &swap.tracks_scroll, p.surface, p, cx))
                .children(preview)
                .into_any_element(),
        )
    }

    /// A custom track the career doesn't race yet, with a button that puts it on the round it fits best.
    fn career_swap_prompt(
        &self,
        c: &Custom,
        index: usize,
        round: Option<&Round>,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> AnyElement {
        let look = self.career_swap_look(Some(index), None, c.base, &c.track.name);
        let editable = self.save_editor.editable();
        let why = self.save_editor.why_not();
        let slot = c.slot;
        let fits = round.map(|r| {
            trf!(
                "Goes on round {round}, {track}, on {date}",
                round = r.round,
                track = r.name,
                date = names::shown(r.day)
            )
        });
        let race = round.map(|r| r.race);
        let put = Button::new(SharedString::from(format!("career-swap-put-{index}")))
            .primary()
            .icon(IconName::Plus)
            .label(trf!("Put {track} into this career", track = c.track.name))
            .disabled(!editable || race.is_none())
            .when_some(why, |b, why| b.tooltip(why))
            .when(race.is_none(), |b| {
                b.tooltip(tr("Every round has started or been run"))
            })
            .on_click(cx.listener(move |this, _, _, cx| {
                if let Some(race) = race {
                    this.career_swap_apply(race, slot, cx);
                }
            }));
        let other = Button::new(SharedString::from(format!("career-swap-other-{index}")))
            .ghost()
            .tap_sm()
            .label(tr("Pick the round"))
            .on_click(cx.listener(move |this, _, _, cx| this.career_swap_pick(slot, cx)));
        h_flex()
            .gap(px(14.))
            .items_center()
            .p(px(12.))
            .rounded(px(10.))
            .border_1()
            .border_color(p.accent.opacity(0.5))
            .bg(p.accent.opacity(0.08))
            .child(
                div()
                    .w(px(112.))
                    .rounded(px(8.))
                    .overflow_hidden()
                    .flex_shrink_0()
                    .child(photo_box(look.photo, 60., p)),
            )
            .child(
                v_flex()
                    .flex_1()
                    .min_w_0()
                    .gap(px(3.))
                    .child(
                        h_flex()
                            .gap(px(8.))
                            .items_center()
                            .child(flag_box(look.flag, 21., p))
                            .child(
                                div()
                                    .text_size(px(15.))
                                    .font_weight(FontWeight::SEMIBOLD)
                                    .truncate()
                                    .child(look.name),
                            ),
                    )
                    .child(div().text_size(px(12.)).text_color(p.text_muted).child(trf!(
                        "A custom track from {addon} {version}, not in this career yet.",
                        addon = c.addon_name,
                        version = c.version
                    )))
                    .children(fits.map(|f| div().text_size(px(12.)).text_color(p.text).child(f))),
            )
            .child(
                v_flex()
                    .gap(px(4.))
                    .items_end()
                    .flex_shrink_0()
                    .child(put)
                    .child(other),
            )
            .into_any_element()
    }

    fn career_swap_round_chip(&self, r: &Round, p: Palette, cx: &mut Context<Self>) -> AnyElement {
        let look = self.career_swap_look(r.custom, r.country, r.photo, &r.name);
        let picked = self.save_editor.open.as_ref().and_then(|o| o.swap.round) == Some(r.race);
        let race = r.race;
        let fixed = r.fixed.clone();
        let chip = h_flex()
            .id(SharedString::from(format!("career-swap-round-{race}")))
            .w(px(ROUND_W))
            .flex_shrink_0()
            .gap(px(8.))
            .items_center()
            .px(px(10.))
            .py(px(8.))
            .rounded(px(8.))
            .border_1()
            .border_color(if picked { p.accent } else { p.border_variant })
            .bg(if picked {
                p.accent.opacity(0.14)
            } else {
                p.background
            })
            .child(flag_box(look.flag, 21., p))
            .child(
                v_flex()
                    .min_w_0()
                    .child(
                        div()
                            .text_size(px(11.))
                            .text_color(p.text_placeholder)
                            .child(trf!(
                                "R{round} · {date}",
                                round = r.round,
                                date = short_day(r.day)
                            )),
                    )
                    .child(
                        div()
                            .text_size(px(13.))
                            .font_weight(FontWeight::MEDIUM)
                            .truncate()
                            .when(look.custom, |d| d.text_color(p.accent))
                            .child(look.name),
                    ),
            );
        match fixed {
            Some(why) => chip
                .opacity(0.45)
                .tooltip(move |window, cx| Tooltip::new(why.clone()).build(window, cx))
                .into_any_element(),
            None => chip
                .cursor_pointer()
                .hover(move |s| s.border_color(p.accent.opacity(0.6)))
                .on_click(cx.listener(move |this, _, _, cx| this.career_swap_round(race, cx)))
                .into_any_element(),
        }
    }

    fn career_swap_track_card(
        &self,
        offer: &Offer,
        c: &Choice,
        picked: Option<&Round>,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> AnyElement {
        let look = self.career_swap_look(c.custom, c.country, c.photo, &c.name);
        let chosen = self.save_editor.open.as_ref().and_then(|o| o.swap.track) == Some(c.track);
        let at = c.race.and_then(|race| offer.round(race));
        let here = picked.is_some_and(|r| r.track == c.track);
        let blocked = match at {
            _ if here => Some(tr("This round's track").to_owned()),
            Some(r) => r.fixed.clone(),
            None => None,
        };
        let badge = match (look.custom, at) {
            (_, Some(r)) => Some(tag(trf!("R{round}", round = r.round), p.text_muted, p)),
            (true, None) => Some(tag(tr("Custom").to_owned(), p.accent, p)),
            (false, None) => None,
        };
        let track = c.track;
        let card = v_flex()
            .id(SharedString::from(format!("career-swap-track-{track}")))
            .w(px(TRACK_W))
            .flex_shrink_0()
            .rounded(px(10.))
            .overflow_hidden()
            .border_1()
            .border_color(if chosen { p.accent } else { p.border_variant })
            .bg(if chosen {
                p.accent.opacity(0.14)
            } else {
                p.background
            })
            .child(
                div()
                    .relative()
                    .child(photo_box(look.photo, PHOTO_H, p))
                    .children(badge.map(|b| div().absolute().top(px(6.)).left(px(6.)).child(b))),
            )
            .child(
                h_flex()
                    .gap(px(7.))
                    .items_center()
                    .px(px(10.))
                    .py(px(8.))
                    .child(flag_box(look.flag, 18., p))
                    .child(
                        div()
                            .min_w_0()
                            .text_size(px(13.))
                            .font_weight(FontWeight::MEDIUM)
                            .truncate()
                            .when(look.custom, |d| d.text_color(p.accent))
                            .child(look.name),
                    ),
            );
        match blocked {
            Some(why) => card
                .opacity(0.45)
                .tooltip(move |window, cx| Tooltip::new(why.clone()).build(window, cx))
                .into_any_element(),
            None => card
                .cursor_pointer()
                .hover(move |s| s.border_color(p.accent.opacity(0.6)))
                .on_click(cx.listener(move |this, _, _, cx| this.career_swap_pick(track, cx)))
                .into_any_element(),
        }
    }

    /// The picked round before and after it takes the picked track, and the button that swaps them; when the track
    /// is on another round, both rounds as they trade.
    fn career_swap_preview(
        &self,
        offer: &Offer,
        round: &Round,
        choice: &Choice,
        p: Palette,
        cx: &mut Context<Self>,
    ) -> AnyElement {
        let other = choice.race.and_then(|race| offer.round(race));
        let before = self.career_swap_look(round.custom, round.country, round.photo, &round.name);
        let after = self.career_swap_look(choice.custom, choice.country, choice.photo, &choice.name);
        let when = |r: &Round| {
            trf!(
                "Round {round} · {date}",
                round = r.round,
                date = names::shown(r.day)
            )
        };
        let side = |label: String, look: Look| {
            v_flex()
                .w(px(SIDE_W))
                .flex_shrink_0()
                .rounded(px(10.))
                .overflow_hidden()
                .border_1()
                .border_color(p.border_variant)
                .bg(p.background)
                .child(photo_box(look.photo, 96., p))
                .child(
                    v_flex()
                        .px(px(10.))
                        .py(px(8.))
                        .gap(px(2.))
                        .child(
                            div()
                                .text_size(px(11.))
                                .text_color(p.text_placeholder)
                                .child(label),
                        )
                        .child(
                            h_flex()
                                .gap(px(7.))
                                .items_center()
                                .child(flag_box(look.flag, 21., p))
                                .child(
                                    div()
                                        .min_w_0()
                                        .text_size(px(14.))
                                        .font_weight(FontWeight::SEMIBOLD)
                                        .truncate()
                                        .when(look.custom, |d| d.text_color(p.accent))
                                        .child(look.name),
                                ),
                        ),
                )
        };
        let arrow = || {
            Icon::new(IconName::ArrowRight)
                .size(px(20.))
                .flex_shrink_0()
                .text_color(p.text_muted)
        };
        let pair = |label: String, from: Look, to: Look| {
            h_flex()
                .gap(px(12.))
                .items_center()
                .child(side(label.clone(), from))
                .child(arrow())
                .child(side(label, to))
        };
        let mut pairs = vec![pair(when(round), before, after)];
        let what = match other {
            Some(o) => {
                let from = self.career_swap_look(choice.custom, choice.country, choice.photo, &choice.name);
                let to = self.career_swap_look(round.custom, round.country, round.photo, &round.name);
                pairs.push(pair(when(o), from, to));
                trf!(
                    "Rounds {a} and {b} trade tracks, each with its weather. Both keep their dates and formats.",
                    a = round.round.min(o.round),
                    b = round.round.max(o.round)
                )
            }
            None => trf!(
                "Round {round} keeps its date and format and takes the weather {track} usually has.",
                round = round.round,
                track = choice.name
            ),
        };
        let (race, track) = (round.race, choice.track);
        let editable = self.save_editor.editable();
        let why = self.save_editor.why_not();
        v_flex()
            .gap(px(10.))
            .pt(px(4.))
            .child(
                h_flex()
                    .id("career-swap-preview")
                    .gap(px(18.))
                    .items_center()
                    .overflow_x_scroll()
                    .children(pairs),
            )
            .child(
                h_flex()
                    .gap(px(12.))
                    .items_center()
                    .child(
                        Button::new("career-swap-apply")
                            .primary()
                            .icon(IconName::ArrowRightLeft)
                            .label(tr("Swap tracks"))
                            .disabled(!editable)
                            .when_some(why, |b, why| b.tooltip(why))
                            .on_click(
                                cx.listener(move |this, _, _, cx| this.career_swap_apply(race, track, cx)),
                            ),
                    )
                    .child(
                        div()
                            .flex_1()
                            .min_w_0()
                            .text_size(px(12.))
                            .text_color(p.text_muted)
                            .child(what),
                    ),
            )
            .into_any_element()
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use core::prelude::v1::test;

    #[test]
    fn an_addon_picture_is_drawn_by_its_extension() {
        let file = |ext: &str| File {
            bytes: b"<svg/>".to_vec(),
            ext: ext.into(),
        };
        assert_eq!(image(&file("svg")).map(|i| i.format()), Some(ImageFormat::Svg));
        assert_eq!(image(&file("png")).map(|i| i.format()), Some(ImageFormat::Png));
        assert!(image(&file("dds")).is_none());
    }

    #[test]
    fn a_short_day_has_no_year() {
        assert_eq!(short_day(45353), "2 Mar");
    }
}
