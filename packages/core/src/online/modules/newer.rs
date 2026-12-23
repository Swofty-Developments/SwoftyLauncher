//! Whether the server offers a newer file of a module than the one this process loaded.

use std::sync::{Mutex, MutexGuard};
use std::time::{Duration, Instant};

use super::fetch::{self, Source};
use super::{Module, Server, platform};
use crate::online::server::api::Api;

/// How long an answer stands, and how long a server that gave none is left alone.
const ANSWERED: Duration = Duration::from_secs(10 * 60);
const UNANSWERED: Duration = Duration::from_secs(60);
const CALL: Duration = Duration::from_secs(10);

#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub enum Newer {
    #[default]
    Unasked,
    /// Nothing newer than the loaded file is offered for this platform and abi: it is the same or an older one, or none.
    No,
    Yes,
    /// One is, but when the module was loaded it could not be had and the cached copy stood in. The next start may take
    /// that copy again.
    Missed,
    /// The server could not be asked.
    Unknown,
}

struct Known {
    version: Option<String>,
    /// The loaded file is the cached copy, in place of the server's.
    stood_in: bool,
    asking: bool,
    asked: Option<Instant>,
    newer: Newer,
}

impl Known {
    fn due(&self, now: Instant) -> bool {
        let wait = match self.newer {
            Newer::Unknown => UNANSWERED,
            _ => ANSWERED,
        };
        !self.asking
            && self
                .asked
                .is_none_or(|at| now.saturating_duration_since(at) >= wait)
    }
}

/// What the server said about the module `name` this process loaded.
pub struct Watch {
    name: &'static str,
    abi: u32,
    known: Mutex<Known>,
}

impl Watch {
    pub const fn new(name: &'static str, abi: u32) -> Self {
        Self {
            name,
            abi,
            known: Mutex::new(Known {
                version: None,
                stood_in: false,
                asking: false,
                asked: None,
                newer: Newer::Unasked,
            }),
        }
    }

    fn known(&self) -> MutexGuard<'_, Known> {
        self.known.lock().unwrap_or_else(|e| e.into_inner())
    }

    pub(crate) fn loaded(&self, module: &Module) {
        let mut known = self.known();
        known.version = Some(module.version.clone());
        known.stood_in = module.fallback.is_some();
    }

    /// The last answer.
    pub fn newer(&self) -> Newer {
        let known = self.known();
        match known.newer {
            Newer::Yes if known.stood_in => Newer::Missed,
            newer => newer,
        }
    }

    /// Asks the server on its own thread, unless nothing is loaded or the last answer still stands. Returns at once.
    pub fn ask(&'static self, token: &str) {
        let version = {
            let mut known = self.known();
            let Some(version) = known.version.clone() else {
                return;
            };
            if !known.due(Instant::now()) {
                return;
            }
            known.asking = true;
            version
        };
        let api = Api::new(token);
        let asked = std::thread::Builder::new()
            .name("module-newer".into())
            .spawn(move || self.answered(newer(&api, self.name, platform(), self.abi, &version)));
        if asked.is_err() {
            self.answered(Newer::Unknown);
        }
    }

    fn answered(&self, newer: Newer) {
        let mut known = self.known();
        known.asking = false;
        known.asked = Some(Instant::now());
        // A server that gives no answer takes no newer file back.
        if newer != Newer::Unknown || known.newer != Newer::Yes {
            known.newer = newer;
        }
    }
}

fn newer(api: &Api, name: &str, platform: &str, abi: u32, version: &str) -> Newer {
    let source = Server { name, platform, abi };
    match source.ask(api, CALL) {
        Ok(answer) => match source.pick(answer) {
            Ok(offer) if fetch::order(&offer.version) > fetch::order(version) => Newer::Yes,
            _ => Newer::No,
        },
        Err(e) if fetch::unreachable(&e) => Newer::Unknown,
        Err(_) => Newer::No,
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::online::modules::WINDOWS;
    use crate::online::modules::tests::{listing, offer_of};
    use crate::online::server::integrity::tests::{pair, serve};

    fn said(status: &'static str, body: Vec<u8>) -> Newer {
        let (url, _, t) = serve(vec![("/v1/modules?", status, body)], 1);
        let api = Api::with_server(&url, "tok");
        let got = newer(&api, "tt-game", WINDOWS, 1, "1.9");
        t.join().unwrap();
        got
    }

    #[test]
    fn only_a_later_version_on_offer_is_newer() {
        let key = pair();
        let offered = |version: &str| listing(&[offer_of(&key, version, 1, b"a build")]);
        assert_eq!(said("200 OK", offered("1.9")), Newer::No);
        assert_eq!(said("200 OK", offered("1.10")), Newer::Yes);
        assert_eq!(
            said("200 OK", offered("1.8")),
            Newer::No,
            "the server went back a version"
        );
        assert_eq!(said("200 OK", listing(&[])), Newer::No);
        assert_eq!(said("403 Forbidden", b"{}".to_vec()), Newer::No);
        assert_eq!(said("503 Service Unavailable", b"{}".to_vec()), Newer::Unknown);
    }

    #[test]
    fn a_server_without_an_answer_takes_no_newer_file_back() {
        let watch = Watch::new("tt-game", 1);
        watch.answered(Newer::Unknown);
        assert_eq!(watch.newer(), Newer::Unknown);
        for newer in [Newer::Yes, Newer::Unknown] {
            watch.answered(newer);
            assert_eq!(watch.newer(), Newer::Yes);
        }
        watch.answered(Newer::No);
        assert_eq!(watch.newer(), Newer::No);
    }

    #[test]
    fn a_newer_module_that_could_not_be_had_at_the_start_is_not_promised_for_the_next_one() {
        let watch = Watch::new("tt-game", 1);
        let mut module = Module {
            name: "tt-game".into(),
            version: "1.9".into(),
            path: "tt-game.dll".into(),
            sha256: String::new(),
            fallback: Some("its download broke off a short while ago".into()),
        };
        watch.loaded(&module);
        watch.answered(Newer::Yes);
        assert_eq!(watch.newer(), Newer::Missed);
        watch.answered(Newer::Unknown);
        assert_eq!(watch.newer(), Newer::Missed, "it is still on offer");
        watch.answered(Newer::No);
        assert_eq!(watch.newer(), Newer::No);
        module.fallback = None;
        watch.loaded(&module);
        watch.answered(Newer::Yes);
        assert_eq!(watch.newer(), Newer::Yes);
    }

    #[test]
    fn an_answer_stands_for_a_while_and_a_missing_one_for_less() {
        let now = Instant::now();
        let mut known = Known {
            version: None,
            stood_in: false,
            asking: false,
            asked: None,
            newer: Newer::Unasked,
        };
        assert!(known.due(now));
        known.asked = Some(now);
        known.newer = Newer::No;
        assert!(!known.due(now + UNANSWERED) && known.due(now + ANSWERED));
        known.newer = Newer::Unknown;
        assert!(!known.due(now) && known.due(now + UNANSWERED));
        known.asking = true;
        assert!(!known.due(now + ANSWERED));
    }
}
