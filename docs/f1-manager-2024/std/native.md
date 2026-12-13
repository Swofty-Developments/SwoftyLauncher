---
title: Native capabilities
description: Swofty Std native is the native half of Swofty Std in F1 Manager 2024. An addon lists the capabilities it needs in swofty.json's native; track.slots gives tracks ids past the game's own.
---

# Native capabilities

Some changes need native code in the game, not records or JavaScript. **Swofty Std native** makes them as **capabilities**, one shared implementation for every addon. An addon never patches the game itself, and most addons need no capability.

An addon lists the capabilities it uses in `swofty.json`:

```json [swofty.json]
{
  "id": "yourname.autopolis",
  "native": ["track.slots"]
}
```

| Capability | What it does |
|---|---|
| [`track.slots`](#track-slots) | Adds track ids past the game's own, for tracks with an id of their own |

A name this launcher doesn't know is left out: `yourname.autopolis asks for the native capability "race.read", which this launcher doesn't know; it is left out`.

An addon with `native` shows **Native game access** on its row in the Library: `Native game access (track.slots): places files in the game folder`.

<!-- TODO(docs): STD-native.md (std 1.1, accepted 2026-12-12) has seven more capabilities in the core's list (packages/core/src/games/f1_manager_24/native.rs CAPABILITIES): game, career.live, career.humans, career.flow, race.read, race.control, race.puppet, and std.native in the JS std. None has run in the game yet and std.native isn't in feat: one section each once proven. -->

## At Play

With an addon on that lists a capability, **Play** puts three files in the game's own folder, next to its exe in `F1Manager24/Binaries/Win64/`. They are the only files the launcher ever puts in the game folder:

```text
version.dll                     the loader
swofty/native/swofty_std.dll    Swofty Std native
swofty/native/arm.json          the capabilities the addons on ask for, and the exe they are for
```

```text
native: track.slots armed for the exe 1198feb7b1f3 (yourname.autopolis: track.slots)
native: track.slots adds Swofty31=31
```

The launcher ships them in `native/f1_manager_24/` in its [install folder](/guide/installation#the-install-folder), next to `bin/`, on Linux and Windows. An update brings the new ones. `SWOFTY_F1M_NATIVE_DIR` points the launcher at another copy, and a source checkout has them in `native/dist-f1m/` after `native/f1m/build.sh`. Without them, Play warns `addons on ask for native capabilities, but Swofty Std native for F1 Manager 2024 is not installed with this launcher (native/f1_manager_24 is missing; set SWOFTY_F1M_NATIVE_DIR to its folder); they will answer unavailable`.

With no addon asking, Play takes them out again, and so does [**Remove addon files**](/f1-manager-2024/guide/playing#remove-addon-files). The loader loads nothing unless `arm.json` names the exe it runs in, so the files stay harmless between sessions, and the game started from Steam's library has the same capabilities.

- **Steam only.** Swofty Std native knows Steam's F1 Manager 2024, version 1.11.0. On any other exe every capability is unavailable, and Play warns: `the game's exe (…) is not Steam 1.11.0, the one build Swofty Std native knows; every native capability will be unavailable: build`.
- **Linux.** Proton loads its own `version.dll` unless told otherwise. Play first sets the game's Steam launch option `WINEDLLOVERRIDES="version=n,b" %command%`. Steam restarts once if it is running.
- **Another mod's `version.dll`.** The launcher never replaces it: `warning: native capabilities are off: … in the game's exe folder belongs to another mod, and the launcher never replaces another mod's files`.
- **The community multiplayer mod.** While it is installed, every capability is unavailable.

The loader writes its log in the game's `Saved/Swofty/` folder. Swofty Std native writes `native.log` in the launcher's session folder for a start from Play, and in `Saved/Swofty/` otherwise. [Send Logs](/f1-manager-2024/guide/playing#send-logs) takes them.

<!-- TODO(docs): from the core's games/f1_manager_24/native.rs (arm, arm_of, with_override, is_native; 35270b5b4), play.rs (needs_override, setup, the foreign version.dll line), the launcher's addons/row.rs (Native game access, 00c6b27b9) and send_logs/f1_manager_24.rs (c19efb534). The Linux prompt reuses F1 25's text ("so Steam's overlay and invites work"). Packaging from mp's f1m/native-release (9969a4af7, 0def3c49f, check_dist.py in 18088c7ad): CI builds native/f1m, checks both DLLs and their exports, and packs them in native/f1_manager_24/ of the Linux and Windows archives; the self-updater copies every file of the release. Lookup order from native.rs find_dist_for: SWOFTY_F1M_NATIVE_DIR, BUNDLED, CHECKOUT. -->

## track.slots

The game's track ids end at 28: the 26 stock tracks, then 27 and 28. A track with `"slot": "new"` and an id from 29 to 127 exists in the game only through `track.slots`: the loader adds each one to the game's track list before the game starts, as `Swofty<id>`. See [Slots](/f1-manager-2024/registries/track#slots).

```json [registry/track.json]
{
  "records": [
    { "registry": "track", "key": "autopolis", "data": { "slot": "new", "id": 31, "base": "suzuka", "name": "Autopolis" } }
  ]
}
```

In game, Swofty Std uses a track at id 27 or from 29 up only while `track.slots` is on, and one from 29 up only when `track.slots` added it. The log says which:

```text
INFO core: track.slots: ok; tracks 31 on
```

Otherwise the tracks stay out, and the **SWOFTY** menu's **Tracks** page says `new track, id 31 (off: needs Swofty Std native's track.slots)`.

At Play, without an addon on that lists `track.slots`: `tracks past the game's stock ids (Swofty31) need the native capability track.slots, which no addon on asks for; the game won't know them`. Two tracks with one id, or one name, leave the game's list stock: `track.slots is left stock: two tracks have the id 31`.

<!-- TODO(docs): track.slots is the re/mp lanes' loader (native/f1m, d83f73de5, the 29..=127 cap 3f7b9f48c) and the core's arm (Built.track_slots, track_slots_problem); the in-game gate is the uicore lane's std/tracks.js and core.js readTrackSlots (d5f1102c7). Proven in re's run 20261213-040524-re: id 29 raced 33 laps live at 16x with pit stops and a safety car (proof/re/armed-20261213-040524/). Id 27 has no proof of its own. The record example is made up in the port lanes' form (PORT.md ids 31-42). -->
