//! Play for F1 Manager 2024: builds the addons on, applies the build to the copy's `~mods/`, where it stays between
//! sessions ([`super::applied`]), and starts the game: through Steam for a Steam copy, else its exe. The game Play
//! follows is the game's own `F1Manager24/Binaries/Win64/F1Manager24.exe`, which the root exe of the same name
//! starts.

use std::path::{Path, PathBuf};
use std::sync::{Mutex, MutexGuard, PoisonError, TryLockError};
use std::time::{Duration, Instant, SystemTime};

use serde::{Deserialize, Serialize};

use super::addons::{self, Store};
use super::applied::{self, Applied, Wanted};
use super::build;
use super::native;
use crate::game_folder::baseline::{sha256_file, sha256_opt};
use crate::games::{Followed, How, Note, Process, Setup, Started};
use crate::platform::ClientNote;
use crate::platform::steam::{self, GameInstall, client};
use crate::{Error, Result, io_err};

pub const APP_ID: u32 = 2_591_280;
/// The exe file name of both the root exe and the game's own.
pub const EXE: &str = "F1Manager24.exe";
/// The game's own exe in the copy, which the root exe starts.
pub const INNER_EXE: &str = "F1Manager24/Binaries/Win64/F1Manager24.exe";
/// How long Play waits for the game to start: Steam runs the game's install script on its first start.
pub const FIND_TIMEOUT: Duration = Duration::from_secs(180);
pub const SESSION_FILE: &str = "session.json";
/// When set, [`running`] sees no F1 Manager 2024 process, so a test of the CLI doesn't depend on the games running
/// on the computer it runs on.
pub const IGNORE_PROCESSES_ENV: &str = "SWOFTY_F1M_IGNORE_PROCESSES";

/// One apply at a time in this process: the launcher's tidy, Play and a restore all change the journal and `~mods/`.
static APPLYING: Mutex<()> = Mutex::new(());

fn applying() -> MutexGuard<'static, ()> {
    APPLYING.lock().unwrap_or_else(PoisonError::into_inner)
}
/// A game found by its start time must have started this close to the request or after it.
const START_SLACK: Duration = Duration::from_secs(2);

/// What a session records: the copy, the addons on and the files Play applied for it.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct Session {
    pub launcher: String,
    pub game_dir: PathBuf,
    pub started: i64,
    /// The addons on, `<id> <version>`, in load order.
    pub addons: Vec<String>,
    pub applied: Vec<applied::File>,
}

/// An F1 Manager 2024 process running on this computer.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Running {
    pub pid: u32,
    /// It runs the game's own exe, not the root exe that starts it.
    pub inner: bool,
    pub started: Option<SystemTime>,
}

/// Every F1 Manager 2024 process running on this computer.
pub fn running() -> Vec<Running> {
    if std::env::var_os(IGNORE_PROCESSES_ENV).is_some_and(|v| !v.is_empty()) {
        return Vec::new();
    }
    crate::platform::process::running_named(EXE)
        .into_iter()
        .map(|pid| Running {
            pid,
            inner: crate::platform::process::command_line(pid).is_some_and(|l| inner_command(&l)),
            started: crate::platform::process::started_at(pid),
        })
        .collect()
}

/// Whether a command line runs the game's own exe: its path has `Binaries/Win64/`, with either slash in any case.
pub fn inner_command(line: &str) -> bool {
    line.replace('\\', "/")
        .to_ascii_lowercase()
        .contains("binaries/win64/")
}

/// The game a start waits for among `running`: the game's own exe started since `since`, else any game's own exe
/// when the system keeps no start times.
pub fn started_game(running: &[Running], since: SystemTime) -> Option<u32> {
    let inner: Vec<&Running> = running.iter().filter(|r| r.inner).collect();
    inner
        .iter()
        .find(|r| r.started.is_some_and(|t| t + START_SLACK >= since))
        .or_else(|| inner.iter().find(|r| r.started.is_none()))
        .map(|r| r.pid)
}

/// What a start asks of the computer.
pub trait Host {
    fn running(&mut self) -> Vec<Running>;
    /// Brings the Steam that installed the copy up and signed in.
    fn bring_up(&mut self, install: &GameInstall, start_store: bool, note: Note<'_>) -> Result<()>;
    /// Asks that Steam to start the game.
    fn applaunch(&mut self, install: &GameInstall) -> Result<()>;
    /// Starts the copy's root exe itself.
    fn spawn(&mut self, game_dir: &Path) -> Result<()>;
    fn wait(&self) -> client::Wait {
        client::Wait {
            timeout: FIND_TIMEOUT,
            poll: client::POLL_INTERVAL,
        }
    }
}

/// This computer.
pub struct Here;

impl Host for Here {
    fn running(&mut self) -> Vec<Running> {
        running()
    }

    fn bring_up(&mut self, install: &GameInstall, start_store: bool, note: Note<'_>) -> Result<()> {
        let ready = crate::platform::Steam
            .bring_up_for(&install.dir, start_store, note)
            .map_err(Error::Other)?;
        match ready {
            crate::platform::ClientReady::LeftClosed => Err(Error::Other(
                "Steam isn't running and starting it is turned off (Settings > Start Steam automatically); open \
                 Steam and press Play again"
                    .into(),
            )),
            _ => Ok(()),
        }
    }

    fn applaunch(&mut self, install: &GameInstall) -> Result<()> {
        client::applaunch(&install.steam_root, APP_ID, &[])
            .map_err(|e| Error::Other(format!("could not ask Steam to start F1 Manager 2024: {e}")))
    }

    fn spawn(&mut self, game_dir: &Path) -> Result<()> {
        let exe = game_dir.join(EXE);
        let mut c = std::process::Command::new(&exe);
        c.current_dir(game_dir);
        let mut child = crate::platform::process::detach(&mut c).map_err(io_err(&exe))?;
        std::thread::spawn(move || child.wait().ok());
        Ok(())
    }
}

/// How Play starts a copy.
#[derive(Debug, Clone, PartialEq)]
pub enum Route {
    /// Steam starts the copy it installed.
    Steam(GameInstall),
    /// The launcher starts the root exe itself.
    Direct,
}

/// How Play starts the copy in `game_dir`: through Steam when Steam installed it and its program is here, unless
/// `how` says to start the exe; on Linux only through Steam, which runs it under Proton.
pub fn route(game_dir: &Path, how: How) -> Result<Route> {
    let install = steam::copy_in(APP_ID, game_dir, &steam::steam_roots())
        .filter(|i| client::can_applaunch(&i.steam_root));
    match (install, how.direct) {
        (Some(install), false) => Ok(Route::Steam(install)),
        _ if cfg!(windows) => Ok(Route::Direct),
        (Some(_), true) => Err(Error::Other(
            "on Linux F1 Manager 2024 starts through Steam, which runs it under Proton; press Play without --direct"
                .into(),
        )),
        (None, _) => Err(Error::Other(
            "on Linux F1 Manager 2024 starts through Steam, and this copy isn't one Steam installed with Steam's \
             program here"
                .into(),
        )),
    }
}

/// The current launcher version, for the session and the inputs.
fn launcher() -> String {
    crate::updates::release::current_version().to_string()
}

/// Builds the addons on in `root` and applies the build to the copy in `game_dir`, in the folder Play keeps the
/// files in; with no addon on, takes every file the launcher placed back out. Gives a line for what it built and
/// each change.
pub fn apply_now(root: &Path, game_dir: &Path) -> Result<Vec<String>> {
    apply_into(root, game_dir, &super::files_dir(game_dir)?)
}

/// [`apply_now`] into the folder `dir`; files kept in another folder come out of it.
pub fn apply_into(root: &Path, game_dir: &Path, dir: &Path) -> Result<Vec<String>> {
    let store = Store::new(root);
    let inputs = addons::inputs(&store, game_dir, dir, &launcher());
    if store.on().is_empty() {
        return match Applied::read(&store) {
            Some(_) => applied::restore(&store, &inputs),
            None => Ok(Vec::new()),
        };
    }
    let built = build::run(root, game_dir)?;
    let mut lines = built.lines;
    lines.extend(built.warnings.into_iter().map(|w| format!("warning: {w}")));
    let mut wanted: Vec<Wanted> = built
        .files
        .into_iter()
        .map(|p| Wanted {
            name: p.name,
            src: p.src,
        })
        .collect();
    let natives: Vec<Wanted> = wanted
        .iter()
        .filter(|w| native::is_native(&w.name))
        .cloned()
        .collect();
    let blocked = applied::foreign(&store, game_dir, dir, &natives)?;
    if !blocked.is_empty() {
        wanted.retain(|w| !native::is_native(&w.name));
        lines.push(format!(
            "warning: native capabilities are off: {} in the game's exe folder belongs to another mod, and the \
             launcher never replaces another mod's files",
            blocked
                .iter()
                .map(|p| p.display().to_string())
                .collect::<Vec<_>>()
                .join(", ")
        ));
    }
    lines.extend(applied::apply(&store, game_dir, dir, &wanted, &inputs)?);
    Ok(lines)
}

/// Whether the launcher's files in the copy in `game_dir` arm Swofty Std native: the last apply placed `arm.json`.
pub fn armed(root: &Path, game_dir: &Path) -> bool {
    let arm = native::win64_name(&format!("{}/{}", native::NATIVE_DIR, native::ARM_FILE));
    Applied::read(&Store::new(root))
        .is_some_and(|a| a.game_dir == game_dir && a.files.iter().any(|f| f.name == arm))
}

fn already_running(r: &Running) -> Error {
    Error::Other(format!(
        "F1 Manager 2024 is already running (pid {}); close it first",
        r.pid
    ))
}

/// Starts the copy in `game_dir` with the addons on in `root`: applies them, then starts the game the way
/// [`route`] says and follows the game's own exe.
pub fn start(root: &Path, game_dir: &Path, how: How, note: Note<'_>) -> Result<Started> {
    if let Some(r) = running().first() {
        return Err(already_running(r));
    }
    let route = route(game_dir, how)?;
    start_with(root, game_dir, &route, how.start_store, &mut Here, note)
}

/// [`start`] the way `route` says on `host`; Steam may be started when `start_store`.
pub fn start_with(
    root: &Path,
    game_dir: &Path,
    route: &Route,
    start_store: bool,
    host: &mut dyn Host,
    note: Note<'_>,
) -> Result<Started> {
    if let Some(r) = host.running().first() {
        return Err(already_running(r));
    }
    let held = applying();
    for line in apply_now(root, game_dir)? {
        note(ClientNote::Log(line));
    }
    drop(held);
    let ours = applied::Applied::read(&Store::new(root));
    let players = applied::players_paks(game_dir, ours.as_ref());
    if !players.is_empty() {
        note(ClientNote::Log(format!(
            "the game's pak folders also have files the launcher leaves alone: {}",
            players.join(", ")
        )));
    }
    let store = Store::new(root);
    let now = crate::catalog::now_secs();
    let dir = store.next_session_dir(now);
    std::fs::create_dir_all(&dir).map_err(io_err(&dir))?;
    let session = Session {
        launcher: launcher(),
        game_dir: game_dir.to_path_buf(),
        started: now,
        addons: store
            .on()
            .iter()
            .map(|a| format!("{} {}", a.manifest.id, a.manifest.version))
            .collect(),
        applied: Applied::read(&store).map(|a| a.files).unwrap_or_default(),
    };
    crate::write_json(&dir.join(SESSION_FILE), &session)?;
    let mut placed = Vec::new();
    if armed(root, game_dir) {
        let grant = native::start_session(game_dir, &dir, now)?;
        note(ClientNote::Log(format!(
            "native: {} names the session folder for native.log{}",
            grant.display(),
            match native::read_grant(game_dir)
                .map(|g| g.capabilities)
                .unwrap_or_default()
            {
                caps if caps.is_empty() => String::new(),
                caps => format!(" and grants {} for this session", caps.join(", ")),
            }
        )));
        placed.push(grant);
    }
    let since = SystemTime::now();
    match route {
        Route::Steam(install) => {
            host.bring_up(install, start_store, note)?;
            note(ClientNote::Log(format!(
                "asking Steam to start F1 Manager 2024 for the session {}",
                dir.display()
            )));
            note(ClientNote::Stage("Waiting for Steam to start F1 Manager 2024…"));
            host.applaunch(install)?;
        }
        Route::Direct => {
            note(ClientNote::Log(format!(
                "starting {} for the session {}",
                game_dir.join(EXE).display(),
                dir.display()
            )));
            note(ClientNote::Stage("Starting F1 Manager 2024…"));
            host.spawn(game_dir)?;
        }
    }
    let wait = host.wait();
    let asked = Instant::now();
    let pid = loop {
        if let Some(pid) = started_game(&host.running(), since) {
            break pid;
        }
        if asked.elapsed() >= wait.timeout {
            return Err(Error::Other(format!(
                "F1 Manager 2024 didn't start within {} s; check Steam for an update or a message waiting, then press \
                 Play again",
                wait.timeout.as_secs()
            )));
        }
        std::thread::sleep(wait.poll);
    };
    note(ClientNote::Log(format!(
        "F1 Manager 2024 started (pid {pid}) after {:.1} s",
        asked.elapsed().as_secs_f64()
    )));
    Ok(Started {
        process: Process::Found(Followed::new(pid, EXE)),
        session: dir,
        exe: game_dir.join(INNER_EXE),
        placed,
        record: None,
    })
}

/// F1 Manager 2024 as a launch option change names it.
pub const APP: steam::options::App = steam::options::App {
    id: APP_ID,
    name: "F1 Manager 2024",
    running: || running().first().map(|r| r.pid),
};

/// Whether an addon on in `root` asks for a native capability this launcher knows.
pub fn native_asked(root: &Path) -> bool {
    Store::new(root).on().iter().any(|a| {
        a.manifest
            .native
            .iter()
            .any(|n| native::CAPABILITIES.contains(&n.as_str()))
    })
}

/// The Steam install whose launch options for the copy in `game_dir` still need [`native::with_override`]: on
/// Linux, for a copy Steam installed, when an addon on asks for native capabilities and the native files are
/// installed with this launcher, while some Steam user's options lack it.
pub fn needs_override(root: &Path, game_dir: &Path) -> Option<GameInstall> {
    if cfg!(windows) || !native_asked(root) || native::find_dist().is_none() {
        return None;
    }
    let install = steam::copy_in(APP_ID, game_dir, &steam::steam_roots())
        .filter(|i| client::can_applaunch(&i.steam_root))?;
    override_missing(&install.steam_root).then_some(install)
}

/// Whether some Steam user of `steam_root` has launch options for the game without [`native::with_override`].
pub fn override_missing(steam_root: &Path) -> bool {
    steam::plan_launch_options(steam_root, APP_ID, |o| Ok(native::with_override(o)))
        .is_ok_and(|plan| plan.iter().any(|c| c.before != c.after))
}

/// The change Play needs first for the copy in `game_dir`: on Linux, the Steam launch option that has Proton load
/// the native loader ([`needs_override`]).
pub fn setup(root: &Path, game_dir: &Path) -> Result<Option<Setup>> {
    if let Some(r) = running().first() {
        return Err(already_running(r));
    }
    let Some(install) = needs_override(root, game_dir) else {
        return Ok(None);
    };
    let mut client = steam::options::HereClient {
        steam_root: install.steam_root,
        app: APP,
    };
    let restarts = steam::options::Client::running(&mut client);
    if let Some(why) = steam::options::Client::busy(&mut client).filter(|_| restarts) {
        return Err(Error::Other(why));
    }
    Ok(Some(Setup::SteamLaunchOption { restarts }))
}

/// Makes the change [`setup`] names: every Steam user's launch options for the game get the version override, with
/// Steam closed for the change and started again after.
pub fn set_up(root: &Path, game_dir: &Path, note: Note<'_>) -> Result<()> {
    let Some(install) = needs_override(root, game_dir) else {
        return Ok(());
    };
    let mut client = steam::options::HereClient {
        steam_root: install.steam_root.clone(),
        app: APP,
    };
    steam::options::change_options(&install.steam_root, &APP, &mut client, note, |o| {
        Ok(native::with_override(o))
    })
    .map(|_| ())
}

/// The copy Play uses for the data folder `root`.
fn play_copy(root: &Path) -> Option<PathBuf> {
    super::DEF
        .play_copy(&crate::store::Store::new(root).config())
        .map(|f| f.dir)
}

/// Brings the copy Play uses in line with the addons on, while no F1 Manager 2024 runs and no other apply of this
/// launcher is going on: settles an apply that was cut short, then applies again when the addons, their options,
/// the player's picks or the copy changed since the last apply (and takes everything out when no addon is on). Gives
/// a line for each thing done.
pub fn tidy(root: &Path) -> Vec<String> {
    tidy_with(
        root,
        &running(),
        play_copy(root).as_deref(),
        super::Place::current(),
    )
}

/// [`tidy`] with the processes `running`, the copy Play uses, `copy`, and the place it keeps the files in.
pub fn tidy_with(root: &Path, running: &[Running], copy: Option<&Path>, place: super::Place) -> Vec<String> {
    let store = Store::new(root);
    if !running.is_empty() {
        return Vec::new();
    }
    let mut lines = settle_room(root);
    let _held = match APPLYING.try_lock() {
        Ok(held) => held,
        Err(TryLockError::Poisoned(p)) => p.into_inner(),
        Err(TryLockError::WouldBlock) => return lines,
    };
    lines.extend(applied::settle(&store));
    let Some(copy) = copy else {
        return lines;
    };
    if native::stale_grant(copy, crate::catalog::now_secs()) {
        match native::revoke_grant(copy) {
            Ok(_) => lines.push(format!(
                "took the session grant a start left out of {}",
                native::grant_path(copy).display()
            )),
            Err(e) => lines.push(format!("could not take the session grant out: {e}")),
        }
    }
    let before = Applied::read(&store);
    if before.is_none() && store.on().is_empty() {
        return lines;
    }
    let dir = match place.dir(copy) {
        Ok(dir) => dir,
        Err(e) => {
            lines.push(format!("could not apply the addons to {}: {e}", copy.display()));
            return lines;
        }
    };
    let inputs = addons::inputs(&store, copy, &dir, &launcher());
    if before.is_some_and(|b| b.inputs == inputs && b.game_dir == copy) {
        return lines;
    }
    match apply_into(root, copy, &dir) {
        Ok(done) => lines.extend(done),
        Err(e) => lines.push(format!("could not apply the addons to {}: {e}", copy.display())),
    }
    lines
}

/// Settles a multiplayer session that ended while the launcher wasn't watching: the room's career goes into its
/// slot and the player's own autosave comes back.
fn settle_room(root: &Path) -> Vec<String> {
    super::multiplayer::settle(root)
}

/// Takes every file the launcher placed back out of the copy it placed them in, once no F1 Manager 2024 runs;
/// they go back in at the next Play or addon change.
pub fn restore(root: &Path) -> Result<Vec<String>> {
    if let Some(r) = running().first() {
        return Err(Error::Other(format!(
            "F1 Manager 2024 is running (pid {}); close it, then restore its files",
            r.pid
        )));
    }
    let store = Store::new(root);
    let inputs = play_copy(root)
        .and_then(|copy| {
            let dir = super::files_dir(&copy).ok()?;
            Some(addons::inputs(&store, &copy, &dir, &launcher()))
        })
        .unwrap_or_default();
    let _held = applying();
    applied::restore(&store, &inputs)
}

/// What Play would do for the copy in `game_dir`, without changing it: the build (made in the data folder), the
/// files it would place, replace or take out, and how it would start the game.
pub fn dry_run(root: &Path, game_dir: &Path, how: How) -> Result<Vec<String>> {
    let store = Store::new(root);
    let mut lines = vec![format!("copy {}", game_dir.display())];
    let built = build::run(root, game_dir)?;
    lines.extend(built.lines);
    lines.extend(built.warnings.into_iter().map(|w| format!("warning: {w}")));
    let before = Applied::read(&store).filter(|a| a.game_dir == game_dir);
    let mods = super::files_dir(game_dir)?;
    let on = !store.on().is_empty();
    for p in built.files.iter().filter(|_| on) {
        let path = applied::target(game_dir, &mods, &p.name);
        let kept = before.as_ref().is_some_and(|b| {
            b.files_dir() == mods
                && b.files.iter().any(|f| {
                    f.name == p.name
                        && sha256_opt(&path).ok().flatten().as_deref() == Some(f.sha256.as_str())
                        && sha256_file(&p.src).ok().as_deref() == Some(f.sha256.as_str())
                })
        });
        lines.push(if kept {
            format!("keep {} (placed before)", path.display())
        } else {
            format!("place {} from {}", path.display(), p.src.display())
        });
    }
    if let Some(b) = &before {
        for f in &b.files {
            if !on || b.files_dir() != mods || !built.files.iter().any(|p| p.name == f.name) {
                lines.push(format!("take out {}", b.target(&f.name).display()));
            }
        }
    }
    if on && built.files.iter().any(|p| native::is_native(&p.name)) {
        lines.push(format!(
            "write {} for the session (its folder for native.log, and a room's session grant)",
            native::grant_path(game_dir).display()
        ));
    }
    lines.push(match route(game_dir, how) {
        Ok(Route::Steam(install)) => format!(
            "start steam -applaunch {APP_ID} ({})",
            install.steam_root.display()
        ),
        Ok(Route::Direct) => format!("start {}", game_dir.join(EXE).display()),
        Err(e) => format!("can't start it: {e}"),
    });
    Ok(lines)
}
