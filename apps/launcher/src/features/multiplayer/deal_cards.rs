//! The manager deals of an F1 Manager 2024 room, on the room page's rail: the deals the host's book holds for this
//! player, each with the answers the player can give (accept, decline or withdraw). The host's book is read through
//! the module (`deals.book`) and the answers go back through it (`deals.send`), so the host's engine checks each one.
//!
//! The rules the cards follow are in [`cards`], [`actions`] and [`topic`], which the tests cover.

use std::time::{Duration, Instant};

use gpui_kit::component::button::Button;
use gpui_kit::component::{Disableable, h_flex, v_flex};
use gpui_kit::prelude::FluentBuilder;
use gpui_kit::*;
use serde_json::{Value, json};
use swofty_core::games::f1_manager_24::multiplayer::{self as mp, Room};
use swofty_i18n::tr;

use crate::shell::Shell;
use crate::shell::notices::{Notification, post};
use crate::ui::scale::{Hit, px};
use crate::ui::theme::Palette;
use crate::ui::{rail_card, rail_note};

const DEALS_EVERY: Duration = Duration::from_secs(15);

#[derive(Default)]
pub(crate) struct Deals {
    pub(crate) rows: Vec<Value>,
    read: Option<Instant>,
    reading: bool,
    sending: bool,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub(crate) struct Card {
    pub id: u64,
    pub kind: String,
    pub from: String,
    pub to: String,
    pub by: String,
    pub status: String,
    pub note: String,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(crate) enum Act {
    Accept,
    Decline,
}

/// The deals the book holds for the player, in the order the book sends them.
pub(crate) fn cards(rows: &[Value]) -> Vec<Card> {
    rows.iter()
        .filter_map(|row| {
            Some(Card {
                id: row.get("id")?.as_u64()?,
                kind: row.get("kind")?.as_str()?.to_owned(),
                from: row.get("from")?.as_str()?.to_owned(),
                to: row.get("to")?.as_str()?.to_owned(),
                by: row.get("by")?.as_str()?.to_owned(),
                status: row.get("status")?.as_str()?.to_owned(),
                note: row
                    .get("note")
                    .and_then(Value::as_str)
                    .unwrap_or_default()
                    .to_owned(),
            })
        })
        .collect()
}

/// The answers `me` can give to `card`: the other side accepts or declines an open offer, and the proposer withdraws
/// it (a decline). A ready deal waits for the day step, and a closed deal has no answers.
pub(crate) fn actions(card: &Card, me: &str) -> Vec<Act> {
    let open = card.status == "offered";
    let party = card.from == me || card.to == me;
    match (open, party, card.by == me) {
        (true, true, true) => vec![Act::Decline],
        (true, true, false) => vec![Act::Accept, Act::Decline],
        _ => Vec::new(),
    }
}

/// The topic that sends `act` to the host.
pub(crate) fn topic(act: Act) -> &'static str {
    match act {
        Act::Accept => "deals.accept",
        Act::Decline => "deals.decline",
    }
}

/// The topic body for `act` on deal `id`.
pub(crate) fn body(id: u64) -> Value {
    json!({ "id": id })
}

/// The kind of deal as the card names it.
pub(crate) fn kind_label(kind: &str) -> String {
    match kind {
        "loan" => tr("Driver loan").to_owned(),
        "reserve_loan" => tr("Reserve loan").to_owned(),
        "swap" => tr("Driver swap").to_owned(),
        "design" => tr("Design copy").to_owned(),
        "engine_supply" => tr("Engine supply").to_owned(),
        "hire" => tr("Hire").to_owned(),
        other => other.to_owned(),
    }
}

/// What the card says about the deal's state.
pub(crate) fn status_label(status: &str) -> String {
    match status {
        "offered" => tr("Waiting for an answer").to_owned(),
        "ready" => tr("Agreed, applies at the next day").to_owned(),
        "applied" => tr("Applied").to_owned(),
        "declined" => tr("Declined").to_owned(),
        "expired" => tr("Expired").to_owned(),
        "refused" => tr("Refused by the career's rules").to_owned(),
        "ended" => tr("Ended").to_owned(),
        other => other.to_owned(),
    }
}

impl Shell {
    pub(crate) fn deal_poll(&mut self, cx: &mut Context<Self>) {
        let has_career = self
            .manager
            .view
            .room
            .as_ref()
            .is_some_and(|r| r.career.is_some());
        let d = &self.manager.deals;
        if !has_career || d.reading || d.sending || d.read.is_some_and(|at| at.elapsed() < DEALS_EVERY) {
            return;
        }
        let Ok(ask) = self.manager_ask() else {
            return;
        };
        let d = &mut self.manager.deals;
        d.reading = true;
        d.read = Some(Instant::now());
        cx.spawn(async move |this, cx| {
            let got = cx
                .background_executor()
                .spawn(async move {
                    let client = mp::load(&ask.root, &ask.token).map_err(|e| e.why)?;
                    client.deals(&ask.user)
                })
                .await;
            this.update(cx, |this, cx| {
                let d = &mut this.manager.deals;
                d.reading = false;
                if let Ok(rows) = got
                    && rows != d.rows
                {
                    d.rows = rows;
                    cx.notify();
                }
            })
            .ok();
        })
        .detach();
    }

    pub(crate) fn deal_answer(&mut self, act: Act, id: u64, cx: &mut Context<Self>) {
        let Ok(ask) = self.manager_ask() else {
            return;
        };
        self.manager.deals.sending = true;
        cx.spawn(async move |this, cx| {
            let sent = cx
                .background_executor()
                .spawn(async move {
                    let client = mp::load(&ask.root, &ask.token).map_err(|e| e.why)?;
                    client.deal_send(topic(act), body(id))
                })
                .await;
            this.update(cx, |this, cx| {
                let d = &mut this.manager.deals;
                d.sending = false;
                d.read = None;
                if let Err(why) = sent {
                    post(Notification::info(why), cx);
                }
                cx.notify();
            })
            .ok();
        })
        .detach();
    }

    pub(crate) fn deal_card(&self, room: &Room, p: Palette, cx: &mut Context<Self>) -> Option<AnyElement> {
        room.career.as_ref()?;
        let me = room.user.clone();
        let deals = cards(&self.manager.deals.rows);
        let card = rail_card(tr("DEALS"), p);
        if deals.is_empty() {
            return Some(
                card.child(rail_note(
                    tr("Deals with other managers show here once you make one."),
                    p,
                ))
                .into_any_element(),
            );
        }
        let sending = self.manager.deals.sending;
        let rows = deals.into_iter().map(|c| {
            let answers = actions(&c, &me);
            let line = format!("{} \u{00b7} {}", kind_label(&c.kind), status_label(&c.status));
            let id = c.id;
            v_flex()
                .gap(px(6.))
                .child(
                    div()
                        .text_size(px(13.))
                        .text_color(p.text)
                        .font_weight(FontWeight::MEDIUM)
                        .child(line),
                )
                .when(!c.note.is_empty(), |d| {
                    d.child(
                        div()
                            .text_size(px(12.))
                            .text_color(p.text_muted)
                            .child(c.note.clone()),
                    )
                })
                .child(h_flex().gap(px(8.)).children(answers.into_iter().map(|act| {
                    let label = match act {
                        Act::Accept => tr("Accept"),
                        Act::Decline if c.by == me => tr("Withdraw"),
                        Act::Decline => tr("Decline"),
                    };
                    Button::new((
                        "f1m-mp-deal",
                        (id as usize) * 2 + usize::from(act == Act::Decline),
                    ))
                    .outline()
                    .tap_sm()
                    .label(label)
                    .disabled(sending)
                    .on_click(cx.listener(move |this, _, _, cx| this.deal_answer(act, id, cx)))
                })))
        });
        Some(card.children(rows).into_any_element())
    }
}

#[cfg(test)]
mod tests {
    use serde_json::Value;

    use super::{Act, actions, body, cards, topic};

    fn row(id: u64, status: &str, by: &str) -> Value {
        let mut m = serde_json::Map::new();
        m.insert("id".into(), Value::from(id));
        m.insert("kind".into(), Value::from("loan"));
        m.insert("from".into(), Value::from("a"));
        m.insert("to".into(), Value::from("b"));
        m.insert("by".into(), Value::from(by));
        m.insert("status".into(), Value::from(status));
        m.insert("note".into(), Value::from(""));
        Value::Object(m)
    }

    #[test]
    fn the_other_side_accepts_or_declines_an_open_offer() {
        let c = &cards(&[row(1, "offered", "a")])[0];
        assert_eq!(actions(c, "b"), vec![Act::Accept, Act::Decline]);
        assert_eq!(actions(c, "a"), vec![Act::Decline]);
        assert!(actions(c, "z").is_empty());
    }

    #[test]
    fn a_closed_or_ready_deal_has_no_answers() {
        let closed = ["ready", "applied", "declined", "expired", "refused", "ended"];
        for status in closed {
            let c = &cards(&[row(1, status, "a")])[0];
            assert!(actions(c, "b").is_empty());
        }
    }

    #[test]
    fn answers_go_to_the_topic_the_host_checks() {
        assert_eq!(topic(Act::Accept), "deals.accept");
        assert_eq!(topic(Act::Decline), "deals.decline");
        assert_eq!(body(7)["id"], 7);
    }

    #[test]
    fn rows_missing_their_parties_are_left_out() {
        assert!(cards(&[Value::from(1)]).is_empty());
    }
}
