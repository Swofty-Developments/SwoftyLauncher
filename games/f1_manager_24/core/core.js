// Swofty Core: the loader behind Swofty Std for F1 Manager 2024. Every Gameface view loads it through the pak's
// js/config/RequireConfig.js. It reads swofty/registry.json, applies the runtime registries (strings, images, fonts,
// ui elements, menu pages and entries), loads each addon's entry module and hands it its std object.
define(["require", "exports", "./lib/log", "./lib/game", "./lib/data", "./lib/events", "./lib/style", "./lib/screens", "./lib/slots", "./lib/menu", "./lib/entry", "./lib/input", "./lib/guard", "./std/race", "./std/strings", "./std/images", "./std/fonts", "./std/elements"], function (require, exports, log, game, data, events, style, screens, slots, menu, entry, input, guard, race, strings, images, fonts, elements) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const VERSION = "0.2.0";
    const STD_VERSION = "1.0.0";
    const POLL_MS = 250;
    const ADDON_TIMEOUT_MS = 15000;
    const ENGINE_TIMEOUT_MS = 60000;
    const RENDER_TIMEOUT_MS = 120000;
    const EARLY_MODULES = {
        preact: "common/lib/preact",
        Engine: "common/core/Engine",
        Localisation: "common/core/Localisation",
        System: "common/core/System",
        TrackUtil: "project/utils/TrackUtil",
        TeamLogoConfig: "project/utils/TeamLogoConfig",
    };
    const LATE_MODULES = {
        DataStore: "common/core/DataStore",
        DataStoreHelper: "common/util/DataStoreHelper",
        Input: "common/core/Input",
        InputTypes: "common/core/InputTypes",
        Focus: "common/core/Focus",
        GameTypes: "project/data/GameTypes",
    };
    const RUNTIME_REGISTRIES = ["string", "image", "font", "ui.element", "menu.page", "menu.entry", "track"];

    const bus = events.bus;
    const status = { core: VERSION, std: STD_VERSION, view: null, loaded: [], failed: [], booted: false };
    const addons = [];
    const owned = new Map();
    const stds = new Map();
    const entryModules = new Map();
    const liveTypes = new WeakMap();
    let registry = { schema: 1, addons: [], tracks: [], records: {} };
    let modules = {};
    let screen = null;
    let pollTimer = 0;
    let frameRequested = false;
    let lastFrame = 0;

    function viewName() {
        try {
            const file = String(location.pathname || "").split(/[\\/]/).pop() || "";
            return file.replace(/\.html?$/i, "") || "unknown";
        }
        catch (e) {
            return "unknown";
        }
    }

    function absolute(url) {
        if (typeof url !== "string" || /^[a-z][a-z0-9+.-]*:/i.test(url))
            return url;
        let href = "";
        try {
            href = String(location.href).split("#")[0].split("?")[0];
        }
        catch (e) {
            return url;
        }
        const m = href.match(/^([a-z][a-z0-9+.-]*:\/\/[^/]*)(\/.*)?$/i);
        if (!m)
            return url;
        const dir = url.charAt(0) === "/" ? [] : (m[2] || "/").split("/").slice(1, -1);
        for (const part of url.split("/")) {
            if (part === "" || part === ".")
                continue;
            if (part === "..")
                dir.pop();
            else
                dir.push(part);
        }
        return m[1] + "/" + dir.join("/") + (/\/$/.test(url) ? "/" : "");
    }

    let base = null;

    function baseUrl() {
        if (base)
            return base;
        let rel = "swofty/";
        try {
            const url = require.toUrl("./registry.json");
            if (url)
                rel = url.replace(/registry\.json(\?.*)?$/, "");
        }
        catch (e) { }
        base = absolute(rel);
        return base;
    }

    function uiRoot() {
        return baseUrl().replace(/swofty\/$/, "");
    }

    function fileUrl(addonId, file) {
        if (typeof file !== "string" || !file || file.indexOf("..") >= 0)
            return null;
        if (/^[a-z][a-z0-9+.-]*:/i.test(file))
            return file;
        const p = file.replace(/\\/g, "/").replace(/^\/+/, "");
        if (/^swofty\//.test(p))
            return uiRoot() + p;
        return baseUrl() + "addons/" + addonId + "/" + p.replace(/^\.\//, "");
    }

    function own(owner, handle) {
        if (!handle)
            return handle;
        if (!owned.has(owner))
            owned.set(owner, []);
        owned.get(owner).push(handle);
        return handle;
    }

    function release(owner) {
        const handles = owned.get(owner) || [];
        owned.delete(owner);
        for (const handle of handles) {
            try {
                handle.remove();
            }
            catch (e) { }
        }
        bus.removeOwner(owner);
        slots.removeOwner(owner);
        style.removeOwner(owner);
        menu.removeOwner(owner);
        entry.removeOwner(owner);
        elements.removeOwner(owner);
    }

    function readText(url) {
        return new Promise((resolve, reject) => {
            try {
                const xhr = new XMLHttpRequest();
                xhr.onreadystatechange = () => {
                    if (xhr.readyState !== 4)
                        return;
                    if ((xhr.status === 0 || (xhr.status >= 200 && xhr.status < 300)) && xhr.responseText)
                        resolve(xhr.responseText);
                    else
                        reject(new Error("status " + xhr.status));
                };
                xhr.open("GET", url, true);
                xhr.send();
            }
            catch (e) {
                reject(e);
            }
        });
    }

    function normalise(r) {
        if (!r || typeof r !== "object")
            r = {};
        r.addons = Array.isArray(r.addons) ? r.addons.filter((a) => a && typeof a.id === "string") : [];
        r.tracks = Array.isArray(r.tracks) ? r.tracks : [];
        const records = r.records && typeof r.records === "object" ? r.records : {};
        const out = {};
        for (const name of RUNTIME_REGISTRIES) {
            const list = Array.isArray(records[name]) ? records[name] : [];
            out[name] = list.filter((x) => x && typeof x.addon === "string" && typeof x.key === "string" && x.data && typeof x.data === "object");
        }
        if (!out.track.length && r.tracks.length) {
            out.track = r.tracks.filter((t) => t && typeof t.addon === "string").map((t) => ({ id: t.addon + "/" + (t.slot || t.name), addon: t.addon, key: String(t.slot || t.name || ""), data: t }));
        }
        r.records = out;
        return r;
    }

    function loadRegistry() {
        const url = baseUrl() + "registry.json";
        return readText(url).then((text) => JSON.parse(text)).catch((error) => {
            log.core.warn("no registry at " + url + " (" + (error && error.message || error) + "): no addons are loaded");
            return null;
        }).then(normalise);
    }

    function entryModule(path) {
        if (typeof path !== "string" || !path)
            return null;
        let p = path.replace(/\\/g, "/").replace(/^\/+/, "");
        if (p.indexOf("..") >= 0)
            return null;
        p = p.replace(/^swofty\//, "").replace(/\.js$/i, "");
        return "./" + p;
    }

    function requireModule(id, timeoutMs) {
        return new Promise((resolve, reject) => {
            let done = false;
            const timer = setTimeout(() => { if (!done) { done = true; reject(new Error("timed out loading " + id)); } }, timeoutMs);
            try {
                require([id], (m) => { if (!done) { done = true; clearTimeout(timer); resolve(m); } }, (e) => { if (!done) { done = true; clearTimeout(timer); reject(e); } });
            }
            catch (e) {
                done = true;
                clearTimeout(timer);
                reject(e);
            }
        });
    }

    function timers(owner) {
        return {
            every(ms, callback) {
                const id = setInterval(() => {
                    try {
                        callback();
                    }
                    catch (e) {
                        log.scoped(owner).error("timer failed", e);
                    }
                }, Math.max(16, ms | 0));
                return own(owner, { remove() { clearInterval(id); } });
            },
            after(ms, callback) {
                const id = setTimeout(() => {
                    try {
                        callback();
                    }
                    catch (e) {
                        log.scoped(owner).error("timer failed", e);
                    }
                }, Math.max(0, ms | 0));
                return own(owner, { remove() { clearTimeout(id); } });
            },
        };
    }

    function engineApi(owner) {
        const Engine = modules.Engine;
        return {
            on(name, callback) {
                const wrapped = function () {
                    try {
                        return callback.apply(null, arguments);
                    }
                    catch (e) {
                        log.scoped(owner).error("engine listener " + name + " failed", e);
                    }
                };
                try {
                    if (Engine && Engine.addListener)
                        Engine.addListener(name, wrapped);
                    else if (window.engine && window.engine.on)
                        window.engine.on(name, wrapped);
                }
                catch (e) {
                    log.scoped(owner).error("cannot listen to " + name, e);
                }
                return own(owner, {
                    remove() {
                        try {
                            if (Engine && Engine.removeListener)
                                Engine.removeListener(name, wrapped);
                            else if (window.engine && window.engine.off)
                                window.engine.off(name, wrapped);
                        }
                        catch (e) { }
                    },
                });
            },
            send(name) {
                const args = Array.prototype.slice.call(arguments);
                try {
                    if (Engine && Engine.sendEvent)
                        return Engine.sendEvent.apply(Engine, args);
                    if (window.engine && window.engine.trigger)
                        return window.engine.trigger.apply(window.engine, args);
                }
                catch (e) {
                    log.scoped(owner).error("cannot send " + name, e);
                }
                return undefined;
            },
        };
    }

    function engineApi(owner) {
        return {
            on(name, callback) {
                const Engine = modules.Engine;
                const wrapped = function () {
                    try {
                        return callback.apply(null, arguments);
                    }
                    catch (e) {
                        log.scoped(owner).error("engine listener " + name + " failed", e);
                    }
                };
                try {
                    if (Engine && Engine.addListener)
                        Engine.addListener(name, wrapped);
                    else if (window.engine && window.engine.on)
                        window.engine.on(name, wrapped);
                }
                catch (e) {
                    log.scoped(owner).error("cannot listen to " + name, e);
                }
                return own(owner, {
                    remove() {
                        try {
                            if (Engine && Engine.removeListener)
                                Engine.removeListener(name, wrapped);
                            else if (window.engine && window.engine.off)
                                window.engine.off(name, wrapped);
                        }
                        catch (e) { }
                    },
                });
            },
            send(name) {
                const Engine = modules.Engine;
                const args = Array.prototype.slice.call(arguments);
                try {
                    if (Engine && Engine.sendEvent)
                        return Engine.sendEvent.apply(Engine, args);
                    if (window.engine && window.engine.trigger)
                        return window.engine.trigger.apply(window.engine, args);
                }
                catch (e) {
                    log.scoped(owner).error("cannot send " + name, e);
                }
                return undefined;
            },
        };
    }

    function live(Component, owner, every) {
        const preact = modules.preact;
        if (!preact || typeof Component !== "function")
            return Component;
        const cache = liveTypes.get(Component) || {};
        const key = owner + "|" + (every || 0);
        if (cache[key])
            return cache[key];
        const Guarded = guard.guardType(preact, Component, owner);
        const ms = every && every > 0 ? Math.max(16, every | 0) : 0;
        const Live = class SwoftyLive extends preact.Component {
            componentDidMount() {
                if (ms)
                    this.timer = setInterval(() => this.forceUpdate(), ms);
                else
                    this.sub = bus.on("poll", () => this.forceUpdate(), owner);
            }
            componentWillUnmount() {
                clearInterval(this.timer);
                if (this.sub)
                    this.sub.remove();
            }
            render(props) {
                return preact.h(Guarded, props);
            }
        };
        cache[key] = Live;
        liveTypes.set(Component, cache);
        return Live;
    }

    function pageId(owner, page) {
        const p = String(page || "");
        if (!p || p === "swofty")
            return null;
        if (p.indexOf("/") > 0)
            return p.replace("/", ":");
        if (p.indexOf(":") > 0 || owner === "core")
            return p;
        return owner + ":" + p;
    }

    function addonInfo(id) {
        return registry.addons.find((a) => a.id === id) || { id, name: id, version: "", author: "", options: {} };
    }

    function stdFor(owner) {
        if (stds.has(owner))
            return stds.get(owner);
        const std = createStd(addonInfo(owner));
        stds.set(owner, std);
        return std;
    }

    function createStd(addon) {
        const owner = addon.id;
        const base = baseUrl() + "addons/" + owner + "/";
        const options = Object.freeze(Object.assign({}, addon.options || {}));
        const resolve = (relative) => {
            const text = String(relative || "");
            return /^[a-z][a-z0-9+.-]*:/i.test(text) ? text : base + text.replace(/^\.?\//, "");
        };
        const t = timers(owner);
        let guardedPreact = null;
        const preactFor = () => {
            if (!modules.preact)
                return null;
            if (!guardedPreact)
                guardedPreact = guard.guardedPreact(modules.preact, owner);
            return guardedPreact;
        };
        let std = null;
        std = Object.freeze({
            version: STD_VERSION,
            addon: Object.freeze({ id: owner, name: addon.name || owner, version: addon.version || "", author: addon.author || "", base }),
            options,
            option(key, fallback) {
                return Object.prototype.hasOwnProperty.call(options, key) && options[key] !== null && options[key] !== undefined ? options[key] : fallback;
            },
            log: log.scoped(owner),
            get preact() { return preactFor(); },
            get h() { const p = preactFor(); return p ? p.h : null; },
            url: resolve,
            css(path) {
                return own(owner, style.link(resolve(path), owner));
            },
            race: race.view,
            events: Object.freeze({
                on(name, callback) {
                    return own(owner, bus.on(name, callback, owner));
                },
                once(name, callback) {
                    const handle = bus.on(name, function () {
                        handle.remove();
                        return callback.apply(null, arguments);
                    }, owner);
                    return own(owner, handle);
                },
            }),
            ui: Object.freeze({
                mount(area, Component, props, opts) {
                    const o = opts || {};
                    const type = o.live === false ? Component : live(Component, owner, o.every);
                    return own(owner, slots.mount(area, type, Object.assign({ std }, props || {}), { keep: !!o.keep }, owner));
                },
                get areas() { return slots.names(); },
            }),
            screen: Object.freeze({
                get current() { return screen || "other"; },
                get view() { return status.view; },
                is(id) { return screen === id; },
            }),
            menu: Object.freeze({
                open(page) { menu.open(pageId(owner, page)); },
                close() { menu.close(); },
                get isOpen() { return menu.isOpen(); },
            }),
            every: t.every,
            after: t.after,
            game: Object.freeze({
                require: game.load,
                peek: game.peek,
                modules: () => Object.assign({}, modules),
                engine: Object.freeze(engineApi(owner)),
                data: Object.freeze({
                    get: data.get,
                    getMany: data.getMany,
                    children: data.children,
                    watch(context, prop, callback, opts) {
                        return own(owner, data.watch(context, prop, callback, opts));
                    },
                    watchChildren(context, callback, opts) {
                        return own(owner, data.watchChildren(context, callback, opts));
                    },
                }),
                hide(selector, opts) {
                    return own(owner, style.hide(selector, opts, owner));
                },
                cssText(text) {
                    return own(owner, style.text(String(text), owner));
                },
                elements: () => elements.state(),
                registry: () => JSON.parse(JSON.stringify(registry)),
            }),
        });
        return std;
    }

    function addonsForMenu() {
        return addons.map((a) => ({
            id: a.id,
            name: a.name || a.id,
            version: a.version || "?",
            author: a.author || "",
            status: a.status,
            error: a.error || "",
            kind: a.kind || [],
        }));
    }

    function tracksForMenu() {
        return registry.records.track.map((r) => {
            const owner = registry.addons.find((a) => a.id === r.addon);
            const d = r.data;
            return {
                addon: r.addon,
                name: d.name || r.key,
                slot: d.slot || "?",
                country: d.country || "",
                version: owner ? owner.version : "",
            };
        });
    }

    function failAddon(id, error) {
        const record = addons.find((a) => a.id === id);
        const message = error && error.message ? error.message : String(error);
        if (record) {
            if (record.status === "failed")
                return;
            record.status = "failed";
            record.error = message;
        }
        status.failed.push({ id, error: message });
        log.core.error(id + " failed", error);
        release(id);
    }

    function exported(id, name) {
        const m = entryModules.get(id);
        if (!m || typeof name !== "string")
            return null;
        const target = m.default && typeof m.default === "object" ? m.default : m;
        const value = target[name] !== undefined ? target[name] : m[name];
        return typeof value === "function" ? value : null;
    }

    function requireEntries() {
        const list = registry.addons;
        for (const a of list) {
            const errors = Array.isArray(a.errors) ? a.errors.filter((e) => typeof e === "string") : [];
            addons.push({ id: a.id, name: a.name, version: a.version, author: a.author, kind: a.kind, status: "loading", error: errors.join("; ") });
        }
        return Promise.all(list.map((a) => {
            if (!a.entry)
                return null;
            const id = entryModule(a.entry);
            if (!id) {
                failAddon(a.id, new Error("entry " + a.entry + " is not a path under swofty/"));
                return null;
            }
            return requireModule(id, ADDON_TIMEOUT_MS).then((m) => { entryModules.set(a.id, m || {}); }, (e) => failAddon(a.id, e));
        }));
    }

    function applyEarlyRecords() {
        const r = registry.records;
        strings.install(modules.Localisation, modules.System);
        strings.set("SWOFTY_MENU", { en: "SWOFTY" }, "core");
        for (const rec of r.string)
            own(rec.addon + "#records", strings.set(rec.key, rec.data, rec.addon));
        images.installTracks(modules.TrackUtil);
        images.installTeams(modules.TeamLogoConfig);
        for (const rec of r.image)
            own(rec.addon + "#records", images.set(rec.key, fileUrl(rec.addon, rec.data.file), rec.addon));
        race.setTeamImage((id) => teamLogos(id));
        for (const rec of r.font) {
            const d = rec.data;
            const files = (Array.isArray(d.files) ? d.files : [d]).map((f) => ({ url: fileUrl(rec.addon, f.file), weight: f.weight, style: f.style }));
            own(rec.addon + "#records", fonts.register(rec.key, files, rec.addon));
        }
    }

    function teamLogos(id) {
        const out = {};
        const TL = modules.TeamLogoConfig;
        const pick = (fn) => {
            try {
                const v = TL && typeof TL[fn] === "function" ? TL[fn](id) : null;
                if (typeof v !== "string" || !v)
                    return null;
                if (v.indexOf("'") >= 0)
                    return v;
                const file = v.substring(v.lastIndexOf("/") + 1);
                const path = v.substring(0, v.lastIndexOf("/") + 1);
                return "Texture2D'/Game/UITextures/" + path + file + "." + file + "'";
            }
            catch (e) {
                return null;
            }
        };
        out.small = pick("getSmallIconURLForFTeam");
        out.medium = pick("getIconURLForFTeam");
        out.large = pick("getLargeIconURLForFTeam");
        return out;
    }

    function applyElementRecords() {
        const list = registry.records["ui.element"];
        if (!list.length)
            return Promise.resolve();
        if (!elements.install(modules.preact)) {
            log.core.error("the game's Preact is not available: ui.element records are off");
            return Promise.resolve();
        }
        elements.setStd(stdFor);
        return elements.prepare(status.view, list.map((rec) => rec.key)).then(() => {
            for (const rec of list) {
                if (!elements.CATALOGUE[rec.key]) {
                    log.scoped(rec.addon).warn("there is no stock element " + rec.key + " (the catalogue is in std/README.md)");
                    continue;
                }
                if (elements.CATALOGUE[rec.key].view !== status.view)
                    continue;
                if (rec.data.mode === "hide") {
                    own(rec.addon, elements.hide(rec.key, rec.addon));
                    continue;
                }
                const component = exported(rec.addon, rec.data.component);
                if (!component) {
                    if (entryModules.has(rec.addon))
                        failAddon(rec.addon, new Error("ui.element " + rec.key + ": the entry module exports no " + rec.data.component));
                    continue;
                }
                own(rec.addon, elements.replace(rec.key, component, rec.data.props, rec.data.live, rec.addon));
            }
        });
    }

    function applyMenuRecords() {
        for (const rec of registry.records["menu.page"]) {
            const component = exported(rec.addon, rec.data.component);
            if (!component) {
                if (entryModules.has(rec.addon))
                    failAddon(rec.addon, new Error("menu.page " + rec.key + ": the entry module exports no " + rec.data.component));
                continue;
            }
            const Live = live(component, rec.addon);
            const std = stdFor(rec.addon);
            own(rec.addon, menu.addPage({
                id: rec.key,
                title: String(rec.data.title || rec.key),
                order: Number(rec.data.order) || 0,
                render: (props) => modules.preact.h(Live, Object.assign({ std }, props)),
            }, rec.addon));
        }
        let n = 0;
        for (const rec of registry.records["menu.entry"]) {
            const d = rec.data;
            let label = String(d.label || rec.key);
            if (!(label.charAt(0) === "[" && label.charAt(label.length - 1) === "]")) {
                const key = "SWOFTY_ENTRY_" + (n++);
                strings.set(key, { en: label }, rec.addon);
                label = "[" + key + "]";
            }
            const target = d.opens === "swofty" ? null : pageId(rec.addon, d.opens);
            own(rec.addon, entry.addEntry({ label, icon: d.icon ? fileUrl(rec.addon, d.icon) : null, onSelect: () => menu.open(target) }, rec.addon));
        }
    }

    function callLoads() {
        return registry.addons.reduce((chain, a) => chain.then(() => {
            const record = addons.find((x) => x.id === a.id);
            if (!record || record.status === "failed")
                return null;
            const m = entryModules.get(a.id);
            if (!m) {
                record.status = "loaded";
                return null;
            }
            const load = typeof m === "function" ? m
                : typeof m.load === "function" ? m.load
                    : m.default && typeof m.default.load === "function" ? m.default.load
                        : null;
            const started = Date.now();
            return Promise.resolve().then(() => load ? load(stdFor(a.id)) : null).then(() => {
                if (record.status === "failed")
                    return;
                record.status = "loaded";
                status.loaded.push(a.id);
                log.core.info("loaded " + a.id + " " + (a.version || "") + " in " + (Date.now() - started) + " ms");
            }).catch((e) => failAddon(a.id, e));
        }), Promise.resolve());
    }

    function listenToGame() {
        const Engine = modules.Engine;
        if (!Engine || !Engine.addListener)
            return;
        const emit = (name, payload) => bus.emit(name, payload);
        try {
            Engine.addListener("UpdateFlag", (context) => {
                try {
                    race.flagFrom(Array.isArray(context) ? context : ["RaceSim", "FlagState"], emit);
                }
                catch (e) {
                    log.core.error("flag update failed", e);
                }
            });
            Engine.addListener("ShowTeamComms", (context, paused) => {
                try {
                    const v = Array.isArray(context) ? data.getMany(context, ["staffID", "type", "dilemma", "duration", "isVoiced"]) : {};
                    emit("team-radio", { staffId: v.staffID === undefined ? null : v.staffID, type: v.type === undefined ? null : v.type, dilemma: !!v.dilemma, duration: v.duration === undefined ? null : v.duration, voiced: !!v.isVoiced, paused: !!paused });
                }
                catch (e) {
                    log.core.error("team radio event failed", e);
                }
            });
        }
        catch (e) {
            log.core.warn("cannot listen to the game's race events", e);
        }
    }

    function detectScreen() {
        const next = screens.detect();
        if (next === screen)
            return;
        const previous = screen;
        screen = next;
        style.setScreen(next);
        slots.setScreen(next);
        entry.setScreen(next);
        bus.emit("screen", { id: next, previous, view: status.view });
    }

    function poll() {
        try {
            detectScreen();
            data.poll();
            race.poll((name, payload) => bus.emit(name, payload));
            bus.emit("poll", { time: Date.now() });
        }
        catch (e) {
            log.core.error("poll failed", e);
        }
    }

    function frame(now) {
        frameRequested = false;
        if (!bus.count("frame"))
            return;
        const dt = lastFrame ? (now - lastFrame) / 1000 : 0;
        lastFrame = now;
        bus.emit("frame", { time: now, dt });
        requestFrame();
    }

    function requestFrame() {
        if (frameRequested || !bus.count("frame"))
            return;
        frameRequested = true;
        try {
            requestAnimationFrame(frame);
        }
        catch (e) {
            frameRequested = false;
        }
    }

    function coreInfo() {
        return {
            version: VERSION,
            std: STD_VERSION,
            addons: addonsForMenu,
            tracks: tracksForMenu,
            launcher: () => registry.launcher || "",
            view: () => status.view,
            screen: () => screen || "other",
        };
    }

    function wait(test, timeoutMs, what) {
        return new Promise((resolve) => {
            const started = Date.now();
            const check = () => {
                let ok = false;
                try {
                    ok = !!test();
                }
                catch (e) { }
                if (ok)
                    return resolve(true);
                if (Date.now() - started > timeoutMs) {
                    log.core.warn("gave up waiting for " + what + " after " + timeoutMs + " ms");
                    return resolve(false);
                }
                setTimeout(check, 100);
            };
            check();
        });
    }

    function withTimeout(promise, timeoutMs, what) {
        return Promise.race([
            Promise.resolve(promise).then(() => true),
            new Promise((resolve) => setTimeout(() => { log.core.warn("gave up waiting for " + what); resolve(false); }, timeoutMs)),
        ]);
    }

    function appRendered() {
        const body = document.body;
        if (!body)
            return false;
        for (let node = body.firstElementChild; node; node = node.nextElementSibling) {
            if (!node.hasAttribute("data-swofty") && node.tagName !== "SCRIPT")
                return true;
        }
        return false;
    }

    function loadModules(map) {
        const ids = Object.keys(map);
        return game.loadAll(ids.map((k) => map[k])).then((loaded) => {
            for (const k of ids)
                modules[k] = loaded[map[k]];
        });
    }

    function boot() {
        status.view = viewName();
        log.core.info("Swofty Std " + STD_VERSION + " (core " + VERSION + ") starting in " + status.view + " (" + baseUrl() + ")");
        try {
            style.link(baseUrl() + "css/core.css", "core-css");
        }
        catch (e) {
            log.core.error("cannot load the core's stylesheet", e);
        }
        bus.onListen = (name) => { if (name === "frame") requestFrame(); };
        return Promise.all([loadRegistry(), loadModules(EARLY_MODULES)]).then((results) => {
            registry = results[0];
            if (registry.log && registry.log.url)
                log.setSink(registry.log.url);
            if (registry.core && registry.core !== VERSION)
                log.core.warn("the registry was built for core " + registry.core + " but core " + VERSION + " is running");
            try {
                applyEarlyRecords();
            }
            catch (e) {
                log.core.error("applying strings, images and fonts failed", e);
            }
            return requireEntries();
        }).then(() => applyElementRecords().catch((e) => log.core.error("applying ui.element records failed", e))).then(() => {
            const Engine = modules.Engine;
            return Engine && Engine.whenReady ? withTimeout(Engine.whenReady, ENGINE_TIMEOUT_MS, "Engine.whenReady") : true;
        }).then(() => loadModules(LATE_MODULES)).then(() => {
            data.attach(modules.DataStore, modules.DataStoreHelper);
            race.setStageNames(modules.GameTypes);
            listenToGame();
            if (!modules.preact) {
                log.core.error("the game's Preact is not available: areas and the SWOFTY menu are off");
                return null;
            }
            slots.attach(modules.preact);
            menu.setup(modules.preact, coreInfo());
            menu.install();
            try {
                applyMenuRecords();
            }
            catch (e) {
                log.core.error("applying menu records failed", e);
            }
            if (status.view === "Frontend")
                return entry.prepare(modules, menu, baseUrl()).catch((e) => log.core.error("cannot prepare the SWOFTY button", e));
            return null;
        }).then(() => {
            pollTimer = setInterval(poll, POLL_MS);
            log.core.info(registry.addons.length + " addon(s) in the registry, " + registry.records.track.length + " custom track(s)");
            const loading = callLoads();
            const rendered = wait(appRendered, RENDER_TIMEOUT_MS, "the view's first render").then(() => {
                if (!modules.preact)
                    return null;
                slots.setReady();
                input.install(modules, menu);
                poll();
                return entry.install(modules, menu, slots, status.view, baseUrl());
            });
            return Promise.all([loading, rendered]);
        }).then(() => {
            for (const a of addons) {
                if (a.status === "loading")
                    a.status = "loaded";
            }
            status.booted = true;
            log.core.info("ready: " + status.loaded.length + " loaded, " + status.failed.length + " failed");
            bus.emit("ready", { loaded: status.loaded.slice(), failed: status.failed.slice() });
        }).catch((error) => {
            log.core.error("boot failed", error);
        });
    }

    exports.VERSION = VERSION;
    exports.STD_VERSION = STD_VERSION;
    exports.status = status;
    exports.stdFor = stdFor;
    exports.ready = new Promise((resolve) => setTimeout(() => boot().then(resolve, resolve), 0));
    try {
        window.swofty = { version: VERSION, std: STD_VERSION, status, stdFor, open: (page) => menu.open(page), close: () => menu.close(), log: log.lines };
    }
    catch (e) { }
});
