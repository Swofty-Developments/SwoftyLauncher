---
title: Playing with the launcher
description: Pick F1 Manager 2024 in the bottom-left of the launcher, install and turn on addons in the Library, and press Play. Play builds the addons into the game's ~mods folder, where they stay until Restore game files takes them out.
---

# Playing with the launcher

## Picking the game

The **Game** picker is in the bottom-left of the launcher. Select it and pick **F1 Manager 2024**. Each game shows **Found**, **Found · 2 copies** or **Not found**.

With F1 Manager 2024 picked, the launcher has these tabs: **Home** with the news, **Library** with your F1 Manager 2024 addons, **DB Editor** for career saves (see [DB Editor](/f1-manager-2024/guide/db-editor)), **Discover** with the F1 Manager 2024 Addon Browser, and **Donate**.

<!-- TODO(docs): the DB Editor tab (Tab::SaveEditor, Home, Library, DB Editor, Discover, Donate) is in the career lane's working tree, not committed yet. -->

Next to **Play**, the play bar shows the copy of F1 Manager 2024 it plays: **STEAM** or **EPIC**, and its folder. With more than one copy, select it and pick **Play this copy** on another.

## Library

**Library** lists the addons installed for F1 Manager 2024, in the order they load.

- **Install addon…**: **Choose a file…** for a zip, **Choose a folder…** for an addon folder. Dropping either on the launcher does the same. It needs a `swofty.json` whose `compat.game` is `"f1_manager_24"`. An F1 25 or Overcooked 2 addon is refused.
- **On and off**: the switch on each addon.
- **Open folder**: in the header, `$DATA/games/f1_manager_24/addons/`; in an addon's menu, that addon's folder.
- **Uninstall**, in an addon's menu: removes the addon's folder. Its data folder, `addon-data/<id>/`, stays.

The command line does the same:

```sh
swofty --game f1_manager_24 addons list
swofty --game f1_manager_24 addons install ./weekend-box.zip    # installs it and turns it on
swofty --game f1_manager_24 addons disable example.weekend-box
swofty --game f1_manager_24 addons enable example.weekend-box
swofty --game f1_manager_24 addons remove example.weekend-box
swofty --game f1_manager_24 build                                # builds the addons that are on, starts nothing
swofty --game f1_manager_24 play --dry-run                       # what Play would place and take out, and how it starts the game
swofty --game f1_manager_24 play --wait                          # waits for the game to close
swofty --game f1_manager_24 restore                              # takes every file the launcher placed back out
swofty games                                                     # every game, whether it is supported, where it was found
```

## Addon Browser

**Discover** is the Addon Browser for F1 Manager 2024: the same browser as F1 25, listing the addons published for F1 Manager 2024. **Install** puts an addon in the Library and turns it on.

## Play

**Play** builds the addons that are on, puts the build in the game folder and starts the game:

1. The build goes in `$DATA/games/f1_manager_24/build/`: one pak set, `zzzz_swofty_P`, with Swofty Std, every addon's interface files, the resolved records and the merged database, plus each pak addon's own files.
2. The files go in `F1Manager24/Content/Paks/~mods/` in the game folder. Only files that changed are written.
3. A copy Steam installed starts through Steam: `steam -applaunch 2591280`. On Linux, Steam runs it under Proton. On Windows, a copy Steam didn't install, such as the Epic Games Store's, starts `F1Manager24.exe` itself.

Play starts Steam when it's closed, unless **Start Steam automatically** is off. The play bar shows **Waiting for Steam to start F1 Manager 2024…** until the game is up. Steam runs the game's install script the first time, and Play gives up after 180 seconds with `F1 Manager 2024 didn't start within 180 s; check Steam for an update or a message waiting, then press Play again`.

While the game runs, the play bar shows **Running · 2 addons on · pid 41234**. The process it follows is the game's own `F1Manager24/Binaries/Win64/F1Manager24.exe`, which the `F1Manager24.exe` in the game folder starts.

```text [launcher log]
core 0.1.0
2 addons on: example.weekend-box 0.1.0, swofty.f1m-bahrain-reverse 0.1.0
ui: 24 files, 1 over the game's own
database: changed by swofty.f1m-bahrain-reverse
placed …/F1Manager24/Content/Paks/~mods/zzzz_swofty_P.pak (3f2a91c0d4be)
placed …/F1Manager24/Content/Paks/~mods/zzzz_swofty_P.utoc (a81c3e09f27d)
placed …/F1Manager24/Content/Paks/~mods/zzzz_swofty_P.ucas (5d07b1e2c6aa)
the game's pak folder also has files the launcher leaves alone: SepangReplaceBahrain_P.pak
asking Steam to start F1 Manager 2024 for the session …/games/f1_manager_24/sessions/20261212T214500
F1 Manager 2024 started (pid 41234) after 9.8 s
```

<!-- TODO(docs): replace the log with one from a real Play on the box once the launch lane proves it. -->

On Linux, F1 Manager 2024 only starts through Steam: `play --direct` stops with `on Linux F1 Manager 2024 starts through Steam, which runs it under Proton; press Play without --direct`.

## The files stay

The game has no mods folder of its own, so the launcher keeps its files in `~mods/` between sessions. Starting the game from Steam's library, or with Steam's **Play**, loads the same addons.

```text
F1Manager24/Content/Paks/
├── pakchunk0-Windows.pak                     the game's own files
├── …
├── SepangReplaceBahrain_P.pak                a mod you put there: the launcher leaves it alone
└── ~mods/                                    only the launcher writes here
    ├── zzzz_swofty_P.pak                     Swofty Std, the addons' interface files, swofty/registry.json
    ├── zzzz_swofty_P.utoc                    the merged database, when an addon changes it
    ├── zzzz_swofty_P.ucas
    └── zzzz_swofty_3_yourname-livery-pack_P.pak   a pak addon's own files
```

The launcher applies the addons again after you turn one on or off, install or uninstall one, or change an option, within 20 seconds while the game isn't running. The `addons` commands apply right away.

- It never writes, moves or deletes a file of the game's own, or a file it didn't place.
- It writes each file under a temporary name ending in `.swofty-part`, then renames it.
- It writes down what it is about to place and take out first. An apply cut short by a crash is finished at the next launcher start.
- A file in `~mods/` it didn't place stops Play: `… is in the game folder and isn't a file the launcher placed; move it out of ~mods and press Play again`.
- A file it placed that changed since stays: `left … in the game folder: it changed since the launcher placed it`.

## Restore game files

**Restore game files** takes every file the launcher placed back out, then the empty `~mods/` folder. The game folder then holds the game's own files and yours.

Open **Settings → Game**. Under **F1 Manager 2024**, **Addon files in the game folder** says how many files the launcher keeps there. Press **Restore game files**:

```text
Restore game files?
Takes every file Swofty Launcher placed back out of F1 Manager 2024's folder, so it holds only the game's own files and yours. Play or an addon change puts your addons back.
                                                                  [RESTORE]  [CANCEL]
```

The command line does the same:

```sh
swofty --game f1_manager_24 restore
```

```text
restored: took …/F1Manager24/Content/Paks/~mods/zzzz_swofty_P.pak out
restored: took …/F1Manager24/Content/Paks/~mods/zzzz_swofty_P.utoc out
restored: took …/F1Manager24/Content/Paks/~mods/zzzz_swofty_P.ucas out
restored: removed the empty …/F1Manager24/Content/Paks/~mods
```

Turning every addon off does the same at the next apply. Restoring while the game runs stops with `F1 Manager 2024 is running (pid 41234); close it, then restore its files`.

<!-- TODO(docs): the contract also restores when the game is removed from the launcher; not in the launch lane's code yet. -->

## The SWOFTY menu

With Swofty Std in the build, the game's main menu has a **SWOFTY** button next to **Options** and **Credits**. It opens the **SWOFTY** menu:

- **Addons**: every addon that is on, with its version and author. An addon that failed shows its error.
- **Tracks**: every custom track and the slot it takes.
- **About**: Swofty Std's version and the launcher that built the session.
- **Log**: Swofty Std's log.
- A page for each addon that adds one.

**LB** and **RB**, or **Q** and **E**, switch pages. **B** or **Esc** closes it.

<!-- TODO(docs): add the in-game screenshot from /mnt/work/F1/f1m/proof/uicore/ once it exists. -->

## Send Logs

[Send Logs to Developers](/using/send-logs) adds an `f1_manager_24/` folder to the zip:

```text
f1_manager_24/
├── addons.json            the addons installed and on, with their kinds, missing files and option values
├── applied.json           the files the launcher keeps in the game folder
├── applying.json          when a Play or restore stopped halfway
├── sessions/<stamp>/      the launcher's newest sessions
├── logs/                  the game's two newest Unreal logs
└── crash/<report>/        the newest crash report, without its minidump
```

`summary.txt` gets an **F1 Manager 2024** section: the copy Play uses, the newest session, the files kept in `~mods`, the addons on and the errors in the newest Unreal log.

The game writes its Unreal logs to `%LOCALAPPDATA%\F1Manager24\Saved\Logs` on Windows and to `steamapps/compatdata/2591280/pfx/drive_c/users/steamuser/AppData/Local/F1Manager24/Saved/Logs` in the Steam library on Linux.

<!-- TODO(docs): Send Logs for F1 Manager 2024 is in the launch lane's working tree, not committed yet; check the folder names and the summary section against it. -->

## Where the files are

```text
$DATA/games/f1_manager_24/
├── addons/<id>/           installed addons
├── enabled.json           {"enabled": ["example.weekend-box"]}
├── addon-data/<id>/       each addon's own folder; options.json holds its option values
├── build/                 the last build: zzzz_swofty_P.*, built.json
├── applied.json           the files the launcher keeps in the game folder
├── sessions/<stamp>/      session.json: the copy, the addons on and the files applied
├── career-backups/        the DB Editor's backups
├── catalog.json           the Addon Browser's cache
└── downloads/
```

`$DATA` is the launcher's data folder: see [Where your files are stored](/guide/installation#where-your-files-are-stored).
