//! The loopback link native and JS add-ons reach the launcher over: one JSON object a line on 127.0.0.1, and
//! the `launcher-link.json` in the game's native folder that says where and with which token.

use std::io::{ErrorKind, Read, Write};
use std::net::{Ipv4Addr, TcpListener, TcpStream};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};
use std::sync::mpsc::{Receiver, SyncSender, sync_channel};
use std::sync::{Arc, Mutex, MutexGuard};
use std::thread::JoinHandle;
use std::time::{Duration, Instant};

use serde::{Deserialize, Serialize};
use serde_json::{Value, json};
use swofty_addon::social::{ApiError, ErrorCode};

use super::{Api, Caller, Change, current, hex, random};

pub const FILE: &str = "launcher-link.json";
pub const LINE_CAP: usize = 64 * 1024;
pub const CONNECTIONS: usize = 4;
const HELLO_WITHIN: Duration = Duration::from_secs(5);
const POLL: Duration = Duration::from_millis(100);

/// F1 25's native folder.
pub fn native_dir(game_dir: &Path) -> PathBuf {
    game_dir.join(crate::install::LOADER_DIR)
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct LinkFile {
    pub port: u16,
    pub token: String,
    pub game: String,
    pub addons: Vec<String>,
}

/// Writes a file only the player's own user can read.
pub(super) fn write_private(path: &Path, bytes: &[u8]) -> std::io::Result<()> {
    let temp = path.with_extension("new");
    let mut options = std::fs::OpenOptions::new();
    options.write(true).create(true).truncate(true);
    #[cfg(unix)]
    {
        use std::os::unix::fs::OpenOptionsExt;
        options.mode(0o600);
    }
    options.open(&temp)?.write_all(bytes)?;
    std::fs::rename(&temp, path)
}

struct Subscriber {
    connection: usize,
    addon: String,
    events: Vec<String>,
    send: SyncSender<String>,
}

struct Shared {
    api: Arc<Api>,
    game: String,
    token: String,
    addons: Mutex<Vec<String>>,
    subscribers: Mutex<Vec<Subscriber>>,
    connections: AtomicUsize,
    accepted: AtomicUsize,
    stop: AtomicBool,
}

fn lock<T>(mutex: &Mutex<T>) -> MutexGuard<'_, T> {
    mutex.lock().unwrap_or_else(|e| e.into_inner())
}

/// One game's listener. Dropping it closes the connections and removes the file.
pub struct Server {
    dir: PathBuf,
    port: u16,
    shared: Arc<Shared>,
    accepting: Option<JoinHandle<()>>,
}

impl Server {
    /// Listens for `game`'s add-ons. With `kept`, the file a launcher before this one wrote, on its port
    /// and token when the port is free.
    pub fn start(
        api: Arc<Api>,
        dir: &Path,
        game: &str,
        addons: Vec<String>,
        kept: Option<LinkFile>,
    ) -> std::io::Result<Self> {
        let old = kept
            .as_ref()
            .and_then(|k| TcpListener::bind((Ipv4Addr::LOCALHOST, k.port)).ok());
        let listener = match old {
            Some(listener) => listener,
            None => TcpListener::bind((Ipv4Addr::LOCALHOST, 0))?,
        };
        listener.set_nonblocking(true)?;
        let port = listener.local_addr()?.port();
        let token = match kept {
            Some(k) => k.token,
            None => hex(&random()?),
        };
        let shared = Arc::new(Shared {
            api,
            game: game.into(),
            token,
            addons: Mutex::new(addons),
            subscribers: Mutex::default(),
            connections: AtomicUsize::new(0),
            accepted: AtomicUsize::new(0),
            stop: AtomicBool::new(false),
        });
        let mut server = Self {
            dir: dir.to_path_buf(),
            port,
            shared: shared.clone(),
            accepting: None,
        };
        server.write()?;
        server.accepting = Some(std::thread::spawn(move || accept(listener, shared)));
        Ok(server)
    }

    /// The server again for a game an earlier launcher left a link file for, on its port and token.
    pub fn resume(
        api: Arc<Api>,
        dir: &Path,
        game: &str,
        addons: Vec<String>,
    ) -> std::io::Result<Option<Self>> {
        let kept = std::fs::read(dir.join(FILE))
            .ok()
            .and_then(|b| serde_json::from_slice::<LinkFile>(&b).ok())
            .filter(|k| k.game == game && !k.token.is_empty());
        match kept {
            Some(kept) if !addons.is_empty() => Self::start(api, dir, game, addons, Some(kept)).map(Some),
            _ => Ok(None),
        }
    }

    pub fn file(&self) -> LinkFile {
        LinkFile {
            port: self.port,
            token: self.shared.token.clone(),
            game: self.shared.game.clone(),
            addons: lock(&self.shared.addons).clone(),
        }
    }

    fn write(&self) -> std::io::Result<()> {
        std::fs::create_dir_all(&self.dir)?;
        let bytes = serde_json::to_vec(&self.file()).map_err(std::io::Error::other)?;
        write_private(&self.dir.join(FILE), &bytes)
    }

    /// Takes the add-ons that are on now, and writes the file again if it changed or is gone.
    pub fn keep(&self, addons: Vec<String>) -> std::io::Result<()> {
        let changed = {
            let mut now = lock(&self.shared.addons);
            let changed = *now != addons;
            *now = addons;
            changed
        };
        match changed || !self.dir.join(FILE).is_file() {
            true => self.write(),
            false => Ok(()),
        }
    }

    pub fn publish(&self, changes: &[Change]) {
        let listed = lock(&self.shared.addons).clone();
        for s in lock(&self.shared.subscribers).iter() {
            if !listed.contains(&s.addon) {
                continue;
            }
            for change in changes {
                let Some((event, data)) = self.shared.api.event(&s.addon, change) else {
                    continue;
                };
                if s.events.iter().any(|e| e == event) {
                    let line = json!({ "event": event, "addon": s.addon, "data": data }).to_string();
                    s.send.try_send(line).ok();
                }
            }
        }
    }
}

impl Drop for Server {
    fn drop(&mut self) {
        self.shared.stop.store(true, Ordering::SeqCst);
        // The port is free once the listener's thread has ended.
        if let Some(accepting) = self.accepting.take() {
            accepting.join().ok();
        }
        remove_file(&self.dir);
    }
}

static SERVERS: Mutex<Vec<Server>> = Mutex::new(Vec::new());

/// Serves the add-ons that are on for a game the launcher started, and writes its link file; with none on,
/// stops. Safe to call again while the game runs. `root` is the launcher's data folder.
pub fn arm(root: &Path, native_dir: &Path, game: &str, addons: Vec<String>) -> std::io::Result<()> {
    if addons.is_empty() {
        disarm(native_dir);
        return Ok(());
    }
    let Some(api) = current().filter(|a| a.data_root() == root) else {
        return Ok(());
    };
    let mut servers = lock(&SERVERS);
    if let Some(server) = servers.iter().find(|s| s.dir == native_dir) {
        return server.keep(addons);
    }
    servers.push(Server::start(api, native_dir, game, addons, None)?);
    Ok(())
}

/// Like [`arm`] for a game already running when the launcher started: serves only where an earlier launcher
/// left a link file, keeping its port and token.
pub fn relink(root: &Path, native_dir: &Path, game: &str, addons: Vec<String>) -> std::io::Result<()> {
    let Some(api) = current().filter(|a| a.data_root() == root) else {
        return Ok(());
    };
    let mut servers = lock(&SERVERS);
    if let Some(server) = servers.iter().find(|s| s.dir == native_dir) {
        return server.keep(addons);
    }
    servers.extend(Server::resume(api, native_dir, game, addons)?);
    Ok(())
}

/// Stops serving a game; whether it was being served.
pub fn disarm(native_dir: &Path) -> bool {
    let mut servers = lock(&SERVERS);
    let before = servers.len();
    servers.retain(|s| s.dir != native_dir);
    before != servers.len()
}

pub fn remove_file(native_dir: &Path) {
    std::fs::remove_file(native_dir.join(FILE)).ok();
}

pub fn publish(changes: &[Change]) {
    if changes.is_empty() {
        return;
    }
    for server in lock(&SERVERS).iter() {
        server.publish(changes);
    }
}

fn accept(listener: TcpListener, shared: Arc<Shared>) {
    while !shared.stop.load(Ordering::SeqCst) {
        let Ok((stream, _)) = listener.accept() else {
            std::thread::sleep(POLL);
            continue;
        };
        if shared.connections.fetch_add(1, Ordering::SeqCst) >= CONNECTIONS {
            shared.connections.fetch_sub(1, Ordering::SeqCst);
            continue;
        }
        let shared = shared.clone();
        std::thread::spawn(move || {
            let connection = shared.accepted.fetch_add(1, Ordering::SeqCst);
            serve(stream, &shared, connection);
            lock(&shared.subscribers).retain(|s| s.connection != connection);
            shared.connections.fetch_sub(1, Ordering::SeqCst);
        });
    }
}

fn same(a: &[u8], b: &[u8]) -> bool {
    a.len() == b.len() && a.iter().zip(b).fold(0, |d, (x, y)| d | (x ^ y)) == 0
}

fn send(stream: &mut TcpStream, line: &str) -> std::io::Result<()> {
    stream.write_all(line.as_bytes())?;
    stream.write_all(b"\n")
}

fn serve(mut stream: TcpStream, shared: &Shared, connection: usize) {
    if stream.set_nonblocking(false).is_err()
        || stream.set_read_timeout(Some(POLL)).is_err()
        || stream.set_write_timeout(Some(Duration::from_secs(2))).is_err()
    {
        return;
    }
    let (events, queued): (SyncSender<String>, Receiver<String>) = sync_channel(64);
    let started = Instant::now();
    let mut greeted = false;
    let mut buffer = Vec::new();
    let mut chunk = [0; 4096];
    while !shared.stop.load(Ordering::SeqCst) {
        while let Ok(line) = queued.try_recv() {
            if send(&mut stream, &line).is_err() {
                return;
            }
        }
        if !greeted && started.elapsed() > HELLO_WITHIN {
            return;
        }
        match stream.read(&mut chunk) {
            Ok(0) => return,
            Ok(n) => buffer.extend_from_slice(&chunk[..n]),
            Err(e) if matches!(e.kind(), ErrorKind::WouldBlock | ErrorKind::TimedOut) => continue,
            Err(_) => return,
        }
        while let Some(end) = buffer.iter().position(|b| *b == b'\n') {
            if end > LINE_CAP {
                return;
            }
            let line: Vec<u8> = buffer.drain(..=end).collect();
            let message: Option<Value> = serde_json::from_slice(&line).ok();
            let reply = match message {
                Some(message) if greeted => handle(shared, connection, &events, &message),
                Some(message) => match hello(shared, &message) {
                    Some(reply) => {
                        greeted = true;
                        Some(reply)
                    }
                    None => return,
                },
                None => return,
            };
            if let Some(reply) = reply
                && send(&mut stream, &reply.to_string()).is_err()
            {
                return;
            }
        }
        if buffer.len() > LINE_CAP {
            return;
        }
    }
}

fn hello(shared: &Shared, message: &Value) -> Option<Value> {
    let hello = message.get("hello")?;
    let token = hello.get("token")?.as_str()?;
    if !same(token.as_bytes(), shared.token.as_bytes()) || hello.get("game")?.as_str()? != shared.game {
        return None;
    }
    let caller = Caller {
        addon: "",
        game: &shared.game,
        by_player: false,
    };
    let info = shared.api.call(caller, "launcher", &Value::Null).ok()?;
    Some(json!({ "ok": info }))
}

fn handle(shared: &Shared, connection: usize, events: &SyncSender<String>, message: &Value) -> Option<Value> {
    let id = message.get("id").cloned().unwrap_or(Value::Null);
    let addon = message.get("addon").and_then(Value::as_str).unwrap_or_default();
    let listed = lock(&shared.addons).iter().any(|a| a == addon);
    let failed = |e: ApiError| Some(json!({ "id": id, "error": e }));
    if !listed {
        return failed(ApiError::new(ErrorCode::Refused, "the add-on is not on"));
    }
    if let Some(wanted) = message.get("subscribe").and_then(Value::as_array) {
        let wanted: Vec<String> = wanted
            .iter()
            .filter_map(Value::as_str)
            .map(str::to_owned)
            .collect();
        if wanted.iter().any(|w| w != "user") {
            shared.api.social.asked(addon);
        }
        let mut subscribers = lock(&shared.subscribers);
        subscribers.retain(|s| s.connection != connection || s.addon != addon);
        subscribers.push(Subscriber {
            connection,
            addon: addon.into(),
            events: wanted,
            send: events.clone(),
        });
        return None;
    }
    let method = message.get("method").and_then(Value::as_str).unwrap_or_default();
    let params = message.get("params").unwrap_or(&Value::Null);
    let by_player = message.get("by_player").or_else(|| params.get("by_player")) == Some(&Value::Bool(true));
    let caller = Caller {
        addon,
        game: &shared.game,
        by_player,
    };
    match shared.api.call(caller, method, params) {
        Ok(result) => Some(json!({ "id": id, "result": result })),
        Err(e) => failed(e),
    }
}
