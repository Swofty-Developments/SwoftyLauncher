---
layout: false
title: Swofty Launcher
titleTemplate: Addons on Windows and Linux
description: Swofty Launcher runs F1 Manager 2024 with addons. In-game addons run on Swofty Core, database addons change the game's data and track addons add custom tracks. The DB Editor edits career saves.

hero:
  name: Swofty Launcher
  tagline: Bringing <em>mod support</em> to
  download:
    windows: https://cdn.swofty.net/launcher/latest/SwoftyLauncherInstaller.exe
    linux: https://cdn.swofty.net/launcher/latest/SwoftyLauncherInstaller-linux.zip
    both: https://cdn.swofty.net/launcher/latest/SwoftyLauncherInstaller.zip
    manual: /guide/installation
  docs: /f1-manager-2024/guide/

links:
  - { icon: book, text: Documentation, link: /f1-manager-2024/guide/ }
  - { icon: sliders, text: F1 Manager 2024 on Steam, link: https://store.steampowered.com/app/2591280/ }
  - { icon: github, text: Source Code, link: https://github.com/Swofty-Developments/SwoftyLauncher }
  - { icon: tag, text: Releases, link: https://github.com/Swofty-Developments/SwoftyLauncher/releases }

intro: Pick <em>F1 Manager 2024</em> in the bottom-left of the launcher and it becomes an F1 Manager 2024 launcher, with its own <em>Library</em>, <em>DB Editor</em> and <em>Addon Browser</em>. <em>Play</em> builds your addons into the game's <em>~mods</em> folder and starts the game, with a <em>SWOFTY</em> button on its main menu.

platforms:
  - { icon: windows, text: Windows, the Steam and Epic Games Store builds }
  - { icon: linux, text: Linux, the Steam build under Proton }

featuresTitle: F1 Manager 2024 in <em>the same launcher</em>
features:
  - icon: layers
    title: Library
    details: Install addons from a <em>zip</em> or a <em>folder</em>, turn them on and off and uninstall them. The game keeps them, even started from <em>Steam's library</em>.
    link: /f1-manager-2024/guide/playing#library
  - icon: data
    title: DB Editor
    details: Open a <em>career save</em> and change drivers, staff, teams, facilities, the car and the calendar. A backup is kept before every save.
    link: /f1-manager-2024/guide/db-editor
  - icon: flag
    title: Custom tracks
    details: Track addons fill the game's free <em>Sochi</em> and <em>Paul Ricard</em> slots or replace a stock track, with their own name and minimap.
    link: /f1-manager-2024/guide/tracks
  - icon: chip
    title: Swofty Core
    details: Loads with the game's UI, starts every addon and adds the <em>SWOFTY</em> menu to the main menu.
    link: /f1-manager-2024/core
  - icon: code
    title: UI addons
    details: Plain <em>JavaScript</em> and <em>CSS</em> on the game's own Preact. Mount components over the race weekend, hide stock elements, read the live race.
    link: /f1-manager-2024/addons/
  - icon: sliders
    title: Database addons
    details: SQL and JSON changes to the game's database, merged at <em>Play</em> in load order.
    link: /f1-manager-2024/addons/database

developers:
  text: An F1 Manager 2024 addon is a <em>swofty.json</em> and a folder of files. A UI addon's entry module exports <em>load(api)</em>, and Swofty Core calls it in every view of the game.
  actions:
    - { icon: book, text: Your first addon, link: /f1-manager-2024/addons/, style: solid }
    - { icon: code, text: The core API, link: /f1-manager-2024/api/, style: outline }
    - { icon: chip, text: How the core loads, link: /f1-manager-2024/core, style: outline }

cta:
  text: Read the <em>installation guide</em> to set up Swofty Launcher, then pick <em>F1 Manager 2024</em> in the bottom-left.
  actions:
    - { icon: download, text: Installation guide, link: /guide/installation }
    - { icon: book, text: Docs, link: /f1-manager-2024/guide/ }
    - { icon: github, text: Source, link: https://github.com/Swofty-Developments/SwoftyLauncher }
---

<Landing>
<template #code>

```js
define(["require", "exports"], function (require, exports) {
    "use strict";
    exports.load = function (api) {
        const h = api.h;
        api.slots.mount("weekend.top-right", () => api.ui.ticker(250, () =>
            h("div", { className: "lap-box" }, "Lap " + api.session.lap + " / " + api.session.totalLaps)));
        api.on("flag", (e) => api.log.info("flag " + e.name));
    };
});
```

</template>
</Landing>
