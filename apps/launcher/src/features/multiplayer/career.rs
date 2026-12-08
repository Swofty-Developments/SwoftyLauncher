//! Career rooms: the player's saved 2-player careers, the create form's choice between a race room and a career
//! room, and what a career room's page says. Pure: the pages draw what these functions return.

use std::time::{Duration, Instant};

use swofty_core::online::multiplayer::types::{
    Career, MemberStage, MemberState, Phase, RoomInfo, RoomMode, RoomSettings, SessionState, SessionStep,
    StepState,
};
use swofty_i18n::{tr, trf};

use super::model::JoinStep;

/// How often the saved careers are read again while the page shows.
pub(super) const CAREERS_EVERY: Duration = Duration::from_secs(30);
/// How long an answer that career rooms aren't there stands before the page asks again.
pub(super) const CAREERS_RETRY: Duration = Duration::from_secs(60);

/// Which career a career room plays, in the create form.
#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub(crate) enum Pick {
    #[default]
    New,
    Saved(String),
}

/// The player's saved careers as the page last read them, and what the create form asks for.
#[derive(Debug, Default)]
pub(crate) struct Careers {
    /// Whether career rooms are there: `None` until the first answer, `Some(false)` from a session module or a
    /// room server from before them, whose create form offers race rooms only.
    pub(super) supported: Option<bool>,
    pub(super) list: Vec<Career>,
    /// Why the last read or delete failed.
    pub(super) error: Option<String>,
    pub(super) polling: bool,
    pub(super) at: Option<Instant>,
    /// The career being deleted.
    pub(super) deleting: Option<String>,
    pub(super) mode: RoomMode,
    pub(super) pick: Pick,
    /// The career room this launcher is in had no career when it was first seen, so its career is a new one.
    pub(super) began_new: bool,
    /// The career of the room this launcher is in, as last seen.
    pub(super) room_career: Option<String>,
}

impl Careers {
    /// Whether the create form offers a career room.
    pub(crate) fn available(&self) -> bool {
        self.supported == Some(true)
    }

    /// Whether the create form is set to a career room.
    pub(crate) fn chosen(&self) -> bool {
        self.available() && self.mode == RoomMode::Career
    }

    /// Reads the saved careers again at once.
    pub(super) fn refresh(&mut self) {
        self.at = None;
    }

    pub(super) fn due(&self, now: Instant) -> bool {
        let every = if self.available() {
            CAREERS_EVERY
        } else {
            CAREERS_RETRY
        };
        !self.polling && super::state::due(self.at, every, now)
    }

    /// Takes a read of the saved careers. An error before any list was read means career rooms aren't there; one
    /// after it keeps the list shown and says why.
    pub(super) fn took(&mut self, result: Result<Vec<Career>, String>, now: Instant) {
        self.polling = false;
        self.at = Some(now);
        match result {
            Ok(list) => {
                self.supported = Some(true);
                self.list = list;
                self.error = None;
                self.keep_pick();
            }
            Err(e) => {
                if !self.available() {
                    self.supported = Some(false);
                }
                self.error = Some(e);
            }
        }
    }

    /// A picked career that is no longer listed gives way to a new career.
    fn keep_pick(&mut self) {
        if let Pick::Saved(id) = &self.pick
            && !self.list.iter().any(|c| c.career_id == *id)
        {
            self.pick = Pick::New;
        }
    }

    /// Sets what the create form opens. True when that changed it.
    pub(super) fn set_mode(&mut self, mode: RoomMode) -> bool {
        let changed = self.mode != mode;
        self.mode = mode;
        changed
    }

    /// Picks a new career, or a saved one that is listed.
    pub(super) fn pick(&mut self, pick: Pick) {
        self.pick = pick;
        self.keep_pick();
    }

    /// The settings the create form asks for. A career room holds two players, whatever size the form has, and
    /// names the saved career it continues.
    pub(crate) fn settings(&self, name: String, public: bool, max: u8) -> RoomSettings {
        if !self.chosen() {
            return RoomSettings {
                name: Some(name),
                public,
                max_members: max,
                ..RoomSettings::default()
            };
        }
        let career = match &self.pick {
            Pick::New => None,
            Pick::Saved(id) => Some(id.clone()),
        };
        RoomSettings::career(Some(name), public, career)
    }

    /// Starts deleting a career. False while another delete runs.
    pub(super) fn begin_delete(&mut self, id: &str) -> bool {
        if self.deleting.is_some() {
            return false;
        }
        self.deleting = Some(id.to_owned());
        self.error = None;
        true
    }

    /// Takes the answer to a delete: the career leaves the list, or the server's refusal shows.
    pub(super) fn deleted(&mut self, id: &str, result: Result<(), String>) {
        self.deleting = None;
        match result {
            Ok(()) => {
                self.list.retain(|c| c.career_id != id);
                self.keep_pick();
                self.refresh();
            }
            Err(e) => self.error = Some(e),
        }
    }

    /// Follows the room this launcher is in: whether its career is a new one. A career the room gains or loses
    /// reads the saved careers again.
    pub(super) fn saw(&mut self, state: &SessionState) {
        let Some(room) = state.room.as_ref().filter(|r| r.is_career()) else {
            return;
        };
        if room.career_id.is_none() {
            self.began_new = true;
        }
        if room.career_id != self.room_career {
            self.room_career.clone_from(&room.career_id);
            self.refresh();
        }
    }

    /// The room was left.
    pub(super) fn left(&mut self) {
        self.began_new = false;
        self.room_career = None;
        self.refresh();
    }

    /// The saved career with `id`.
    pub(crate) fn find(&self, id: &str) -> Option<&Career> {
        self.list.iter().find(|c| c.career_id == id)
    }
}

/// The other member of `career`: its partner for the player who started it, and the player who started it for
/// its partner.
fn partner(career: &Career) -> Option<&str> {
    if career.members.len() < 2 {
        return None;
    }
    let mut others = career
        .members
        .iter()
        .filter(|m| (m.user_id == career.owner) != career.owned);
    match (others.next(), others.next()) {
        (Some(one), None) => Some(one.name.as_str()),
        _ => None,
    }
}

/// Who a saved career is with: the other member, or every member when the list doesn't tell which one that is.
pub(crate) fn career_title(career: &Career) -> String {
    if let Some(partner) = partner(career) {
        return trf!("With {partner}", partner = partner);
    }
    if career.members.len() < 2 {
        return tr("No partner yet").to_owned();
    }
    let names: Vec<&str> = career.members.iter().map(|m| m.name.as_str()).collect();
    names.join(" & ")
}

/// What the delete prompt asks for `career`.
pub(crate) fn delete_question(career: &Career) -> String {
    match partner(career) {
        Some(partner) => trf!("Delete the career with {partner}?", partner = partner),
        None => tr("Delete this career?").to_owned(),
    }
}

/// What the delete prompt warns of: the save goes for the partner too.
pub(crate) fn delete_warning(career: &Career) -> String {
    match partner(career) {
        Some(partner) => trf!(
            "Its save is deleted for you and {partner}, and can't be restored.",
            partner = partner
        ),
        None => tr("Its save is deleted and can't be restored.").to_owned(),
    }
}

/// A saved career's second line: its kind when the server names it, its save, when it was last played (`now`
/// in Unix seconds) and the room that has it open.
pub(crate) fn career_meta(career: &Career, now: u64) -> String {
    let mut parts = Vec::new();
    if let Some(kind) = career.kind.as_deref().filter(|k| !k.trim().is_empty()) {
        parts.push(crate::ui::format::capitalised(&kind.replace('_', " ")));
    }
    if career.version > 0 {
        parts.push(trf!("Save {version}", version = career.version));
    }
    if career.updated_at > 0 {
        let when = crate::ui::format::ago(now.saturating_sub(career.updated_at) as f64);
        parts.push(trf!("Played {when}", when = when));
    }
    if let Some(code) = &career.room {
        parts.push(trf!("Open in room {code}", code = code));
    }
    parts.join(" \u{00b7} ")
}

/// Whether `state` is a career room's.
pub(crate) fn is_career(state: &SessionState) -> bool {
    state.room.as_ref().is_some_and(RoomInfo::is_career)
}

/// Which career a career room plays.
#[derive(Debug, Clone, PartialEq, Eq)]
pub(crate) enum CareerNow {
    /// A new one that the host hasn't created in the game yet.
    New,
    /// A new one, created in this room.
    Created(String),
    /// A saved one.
    Continuing(String),
}

impl CareerNow {
    /// From the room's career and whether the room was seen without one.
    pub(crate) fn of(career_id: Option<&str>, began_new: bool) -> Self {
        match career_id {
            None => Self::New,
            Some(id) if began_new => Self::Created(id.to_owned()),
            Some(id) => Self::Continuing(id.to_owned()),
        }
    }

    pub(crate) fn id(&self) -> Option<&str> {
        match self {
            Self::New => None,
            Self::Created(id) | Self::Continuing(id) => Some(id.as_str()),
        }
    }

    pub(crate) fn title(&self) -> &'static str {
        match self {
            Self::New | Self::Created(_) => tr("New career"),
            Self::Continuing(_) => tr("Continuing a saved career"),
        }
    }

    /// Where the career stands, for the host or the partner. A saved career that the saved careers list
    /// (`listed`) is told by who it is with there, and otherwise by its id.
    pub(crate) fn detail(&self, host: bool, listed: bool) -> Option<String> {
        match self {
            Self::New if host => Some(tr("Not created yet. You create it in F1 25.").to_owned()),
            Self::New => Some(tr("Not created yet. The host creates it in F1 25.").to_owned()),
            Self::Created(_) => Some(tr("Created in this room").to_owned()),
            Self::Continuing(_) if listed => None,
            Self::Continuing(id) => Some(trf!("Career ID {id}", id = id)),
        }
    }
}

/// What a player does in F1 25 once a career room has started it, as the room page lists it: the host creates
/// or continues the career and waits in its lobby, and the partner joins it there.
pub(crate) fn career_steps(host: bool, now: &CareerNow) -> Vec<JoinStep> {
    let step = |title: &str, detail: &str| JoinStep {
        title: title.to_owned(),
        detail: detail.to_owned(),
    };
    let last = match (host, now) {
        (true, CareerNow::New) => step(
            tr("Create the career"),
            tr("Then wait in its lobby until your partner joins."),
        ),
        (true, _) => step(
            tr("Continue the career"),
            tr("Pick it, then wait in its lobby until your partner joins."),
        ),
        (false, CareerNow::New) => step(
            tr("Join the host's career"),
            tr("It shows up once the host has created it. Create your driver if F1 25 asks."),
        ),
        (false, _) => step(
            tr("Join the host's career"),
            tr("Pick it while the host waits in its lobby, and create your driver if F1 25 asks."),
        ),
    };
    vec![
        step(
            tr("Wait for F1 25"),
            tr("It starts for the room by itself and stops on its main menu."),
        ),
        step(
            tr("Open Two Player Career"),
            tr("On the main menu, open Career, then Two Player Career."),
        ),
        last,
    ]
}

/// The last thing joining a career room does, as the join popup lists it.
pub(crate) fn career_join_step(host: &str, running: bool) -> JoinStep {
    JoinStep {
        title: trf!("Joining {host}'s career", host = host),
        detail: if running {
            tr("F1 25 is open, so it restarts for the room. On its main menu you open Career, then Two Player Career.")
        } else {
            tr("F1 25 starts for the room. On its main menu you open Career, then Two Player Career.")
        }
        .to_owned(),
    }
}

/// A step's title in a career room, where it differs from a race room's: the game is in the room's session once
/// the player opened Two Player Career and the career is up.
pub(crate) fn career_step_title(id: &str) -> Option<&'static str> {
    (id == "lobby").then(|| tr("Open Two Player Career"))
}

/// What a career room's step is doing, where it differs from a race room's.
pub(crate) fn career_doing(id: &str, state: StepState) -> Option<&'static str> {
    match (id, state) {
        ("lobby", StepState::Done) => Some(tr("In Two Player Career")),
        ("lobby", _) => Some(tr("In F1 25, open Career, then Two Player Career")),
        _ => None,
    }
}

/// A member's word in a career room once their game is in the room's session: the career, where a race room has
/// its lobby.
pub(crate) fn career_member_word(m: &MemberState) -> Option<&'static str> {
    (m.connected && m.stage == Some(MemberStage::InLobby)).then(|| tr("In the career"))
}

/// Whether a career room's step list leaves `step` out: the race step, which only a host's race button moves,
/// unless it carries a problem.
pub(crate) fn skips_step(step: &SessionStep) -> bool {
    step.id == "race" && step.state != StepState::Failed && !step.warns()
}

/// Whether a career room's step shows the session's own line under it. The lobby step's waits speak of a race
/// room's LAN lobby, so that step shows only what stopped it or what it warns of.
pub(crate) fn keeps_detail(step: &SessionStep) -> bool {
    step.id != "lobby" || step.state == StepState::Failed || step.warns()
}

/// What a career room's page says about its career.
#[derive(Debug, Clone, PartialEq, Eq)]
pub(crate) struct CareerCard {
    pub(crate) title: &'static str,
    /// Where the career stands, then who it is with and how far it is once the saved careers list it.
    pub(crate) lines: Vec<String>,
    /// What the player still does in F1 25. Empty once the game is in the career.
    pub(crate) steps: Vec<JoinStep>,
}

impl CareerCard {
    /// `None` outside a career room and once the room is over. `now` is in Unix seconds.
    pub(crate) fn of(state: &SessionState, careers: &Careers, now: u64) -> Option<Self> {
        let room = state
            .room
            .as_ref()
            .filter(|r| r.is_career() && !state.phase.is_over())?;
        let career = CareerNow::of(room.career_id.as_deref(), careers.began_new);
        let saved = career.id().and_then(|id| careers.find(id)).map(|listed| {
            // The room that has it open is this one.
            let here = Career {
                room: None,
                ..listed.clone()
            };
            let title = career_title(&here);
            match career_meta(&here, now) {
                meta if meta.is_empty() => title,
                meta => format!("{title} \u{00b7} {meta}"),
            }
        });
        let lines = career
            .detail(state.host, saved.is_some())
            .into_iter()
            .chain(saved)
            .collect();
        let playing = matches!(state.phase, Phase::InLobby | Phase::Racing);
        Some(Self {
            title: career.title(),
            lines,
            steps: if playing {
                Vec::new()
            } else {
                career_steps(state.host, &career)
            },
        })
    }
}
