//! The options bridge: while F1 Manager 2024 runs, a loopback HTTP listener the in-game core reads every option value
//! through and sets one with. Each Gameface view keeps its own storage, so an option changed in the SWOFTY menu only
//! reaches the other views (Home, a race weekend) through the launcher. The build puts the bridge's URL in the
//! registry: `http://127.0.0.1:<port>/swofty/f1m/<secret>/options`, the secret made once per data folder and kept
//! in `bridge.json` beside the addons, the port the first free one in [`PORTS`].

use std::net::{Ipv4Addr, TcpListener};
use std::ops::RangeInclusive;
use std::path::Path;
use std::sync::{Mutex, PoisonError};

use serde::{Deserialize, Serialize};

use super::addons::Store;

/// The ports the bridge listens on, the first free one.
pub const PORTS: RangeInclusive<u16> = 47_990..=47_999;
/// The bridge's secret and the port the last build put in the registry, in the game's folder of the data folder.
pub const FILE: &str = "bridge.json";
/// When set, the build puts this URL in the registry as the bridge and Play listens on nothing, so a stand-in can
/// answer the core.
pub const URL_ENV: &str = "SWOFTY_F1M_BRIDGE_URL";

/// What `bridge.json` keeps.
#[derive(Debug, Clone, Default, PartialEq, Eq, Serialize, Deserialize)]
pub struct Saved {
    pub secret: String,
    /// The port the last build put in the registry.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub port: Option<u16>,
}

/// The port the bridge of this process listens on, while one does.
static RUNNING: Mutex<Option<u16>> = Mutex::new(None);

#[cfg(test)]
thread_local! {
    static ON_IN_TEST: std::cell::Cell<bool> = const { std::cell::Cell::new(false) };
}

/// Whether builds and Play use the bridge: always, but in this crate's own tests only on a thread that turned it on,
/// so tests running at once don't take each other's ports.
#[cfg(not(test))]
fn on() -> bool {
    true
}

#[cfg(test)]
fn on() -> bool {
    ON_IN_TEST.with(std::cell::Cell::get)
}

#[cfg(test)]
pub(crate) fn turn_on_in_test() {
    ON_IN_TEST.with(|c| c.set(true));
}

/// The path the bridge answers on for `secret`.
pub fn path(secret: &str) -> String {
    format!("/swofty/f1m/{secret}/options")
}

/// The bridge's URL on `port` for `secret`.
pub fn url(port: u16, secret: &str) -> String {
    format!("http://127.0.0.1:{port}{}", path(secret))
}

/// The URL set in [`URL_ENV`], when it is.
pub fn url_from_env() -> Option<String> {
    std::env::var(URL_ENV)
        .ok()
        .map(|u| u.trim().to_owned())
        .filter(|u| !u.is_empty())
}

/// `bridge.json` of `store`, made with a new secret when it is missing or has none.
pub fn saved(store: &Store) -> crate::Result<Saved> {
    let path = store.dir.join(FILE);
    match crate::read_json::<Saved>(&path) {
        Ok(saved) if !saved.secret.is_empty() => Ok(saved),
        _ => {
            let saved = Saved {
                secret: new_secret(),
                port: None,
            };
            std::fs::create_dir_all(&store.dir).map_err(crate::io_err(&store.dir))?;
            crate::write_json_shared(&path, &saved)?;
            Ok(saved)
        }
    }
}

fn new_secret() -> String {
    let mut raw = [0u8; 16];
    crate::online::server::sign_in::getrandom(&mut raw);
    raw.iter().map(|b| format!("{b:02x}")).collect()
}

/// Whether nothing listens on `port` of the loopback.
pub fn free(port: u16) -> bool {
    TcpListener::bind((Ipv4Addr::LOCALHOST, port)).is_ok()
}

/// The port this process's bridge listens on, while one does.
pub fn running() -> Option<u16> {
    *RUNNING.lock().unwrap_or_else(PoisonError::into_inner)
}

/// The port a build puts in the URL: the running bridge's, else the last build's while it is free, else the first
/// free one in [`PORTS`].
pub fn build_port(saved: &Saved, free: &dyn Fn(u16) -> bool) -> Option<u16> {
    running()
        .or_else(|| saved.port.filter(|p| PORTS.contains(p) && free(*p)))
        .or_else(|| PORTS.clone().find(|p| free(*p)))
}

/// The bridge URL a build of the data folder `root` puts in the registry: the one in [`URL_ENV`] when it is set, else
/// the bridge's on [`build_port`], which `bridge.json` then keeps; none when no port in [`PORTS`] is free.
pub fn build_url(root: &Path) -> Option<String> {
    if !on() {
        return None;
    }
    if let Some(url) = url_from_env() {
        return Some(url);
    }
    let store = Store::new(root);
    let mut saved = saved(&store).ok()?;
    let port = build_port(&saved, &free)?;
    if saved.port != Some(port) {
        saved.port = Some(port);
        crate::write_json_shared(&store.dir.join(FILE), &saved).ok();
    }
    Some(url(port, &saved.secret))
}

#[cfg(test)]
mod tests {
    use super::*;

    fn data(tag: &str) -> std::path::PathBuf {
        let dir = std::env::temp_dir().join(format!("swofty-f1m-bridge-{tag}-{}", std::process::id()));
        std::fs::remove_dir_all(&dir).ok();
        dir
    }

    #[test]
    fn a_build_keeps_the_last_port_while_it_is_free_else_takes_the_first_free_one() {
        let saved = |port| Saved {
            secret: "s".into(),
            port,
        };
        let all = |_: u16| true;
        assert_eq!(build_port(&saved(None), &all), Some(47_990));
        assert_eq!(build_port(&saved(Some(47_993)), &all), Some(47_993));
        assert_eq!(build_port(&saved(Some(80)), &all), Some(47_990));
        let busy = |p: u16| p != 47_993 && p != 47_990;
        assert_eq!(build_port(&saved(Some(47_993)), &busy), Some(47_991));
        assert_eq!(build_port(&saved(Some(47_993)), &|_| false), None);
    }

    #[test]
    fn the_secret_is_made_once_per_data_folder_and_the_build_url_carries_it() {
        let root = data("secret");
        assert!(build_url(&root).is_none());
        turn_on_in_test();
        let store = Store::new(&root);
        let first = saved(&store).unwrap();
        assert_eq!(first.secret.len(), 32);
        assert!(first.secret.bytes().all(|b| b.is_ascii_hexdigit()));
        assert_eq!(saved(&store).unwrap().secret, first.secret);
        assert_ne!(saved(&Store::new(&data("other"))).unwrap().secret, first.secret);

        let url = build_url(&root).unwrap();
        let kept = saved(&store).unwrap();
        let port = kept.port.unwrap();
        assert!(PORTS.contains(&port));
        assert_eq!(
            url,
            format!("http://127.0.0.1:{port}/swofty/f1m/{}/options", first.secret)
        );
        std::fs::remove_dir_all(&root).ok();
    }
}
