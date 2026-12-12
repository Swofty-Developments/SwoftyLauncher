// Swofty Core for F1 Manager 2024. One patched line in the game's bootstrap requires this module in every Gameface
// view; it reads swofty/registry.json, loads the game modules it builds on, installs the SWOFTY menu and loads each
// enabled addon's entry module in load order, giving each its own scoped API.
define(["require", "exports", "./lib/log", "./lib/game", "./lib/data", "./lib/events", "./lib/style", "./lib/screens", "./lib/session", "./lib/slots", "./lib/menu", "./lib/entry", "./lib/input", "./lib/guard"], function (require, exports, log, game, data, events, style, screens, session, slots, menu, entry, input, guard) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const VERSION = "0.1.0";
    const POLL_MS = 250;
    const ADDON_TIMEOUT_MS = 15000;
    const ENGINE_TIMEOUT_MS = 60000;
    const RENDER_TIMEOUT_MS = 120000;
    const GAME_MODULES = {
        preact: "common/lib/preact",
        DataStore: "common/core/DataStore",
        DataStoreHelper: "common/util/DataStoreHelper",
        Engine: "common/core/Engine",
        Input: "common/core/Input",
        InputTypes: "common/core/InputTypes",
        Focus: "common/core/Focus",
        GameTypes: "project/data/GameTypes",
        Localisation: "common/core/Localisation",
    };

    const bus = events.bus;
    const status = { core: VERSION, view: null, loaded: [], failed: [], booted: false };
    const addons = [];
    const owned = new Map();
    let registry = { schema: 1, addons: [], tracks: [] };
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

    function cssToken(value, fallback) {
        const text = String(value === undefined || value === null ? fallback : value);
        return /^[A-Za-z0-9 _-]+$/.test(text) ? text : fallback;
    }

    function fontFace(family, url, opts, owner) {
        if (typeof family !== "string" || !/^[A-Za-z0-9 _-]+$/.test(family))
            throw new TypeError("fonts.register(): the family must be letters, digits, spaces, '-' or '_'");
        const name = /\s/.test(family) ? "'" + family + "'" : family;
        const weight = cssToken(opts && opts.weight, "normal");
        const fontStyle = cssToken(opts && opts.style, "normal");
        const css = "@font-face { font-family: " + name + "; src: url(\"" + String(url).replace(/"/g, "%22") + "\"); font-weight: " + weight + "; font-style: " + fontStyle + "; }";
        if (["F1Font", "DisplayFont", "ParagraphFont"].indexOf(family) >= 0)
            log.scoped(owner).warn("fonts.register() replaces the game's own " + family + " in this view");
        return style.text(css, owner);
    }

    function own(owner, handle) {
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

    function loadRegistry() {
        const url = baseUrl() + "registry.json";
        return readText(url).then((text) => JSON.parse(text)).catch((error) => {
            log.core.warn("no registry at " + url + " (" + (error && error.message || error) + "); trying the registry module");
            return new Promise((resolve) => {
                try {
                    require(["./registry"], (r) => resolve(r), () => resolve(null));
                }
                catch (e) {
                    resolve(null);
                }
            });
        }).then((r) => {
            if (!r || typeof r !== "object") {
                log.core.warn("no registry: no addons are loaded");
                return { schema: 1, addons: [], tracks: [] };
            }
            r.addons = Array.isArray(r.addons) ? r.addons : [];
            r.tracks = Array.isArray(r.tracks) ? r.tracks : [];
            return r;
        });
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

    function sessionView() {
        const s = session.state;
        return {
            get stage() { return s.stage; },
            get stageName() { return s.stageName; },
            get kind() { return s.kind || null; },
            get inWeekend() { return s.inWeekend; },
            get inSession() { return s.inSession; },
            get isRace() { return s.kind === "race" || s.kind === "sprint"; },
            get isQualifying() { return s.kind === "qualifying" || s.kind === "sprint-qualifying"; },
            get isPractice() { return s.kind === "practice"; },
            get flag() { return s.flag; },
            get flagName() { return s.flagName; },
            get flagSector() { return s.flagSector; },
            get lap() { return s.lap; },
            get totalLaps() { return s.totalLaps; },
            get timeRemaining() { return s.timeRemaining; },
            get paused() { return s.paused; },
            get safetyCar() { return s.safetyCar; },
            get virtualSafetyCar() { return s.virtualSafetyCar; },
            get cars() { return s.cars.slice(); },
        };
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

    let TickerClass = null;

    function tickerClass() {
        const preact = modules.preact;
        if (!preact)
            return null;
        if (TickerClass)
            return TickerClass;
        TickerClass = class Ticker extends preact.Component {
            componentDidMount() {
                const ms = Math.max(16, this.props.every | 0 || POLL_MS);
                this.timer = setInterval(() => this.setState({ t: Date.now() }), ms);
            }
            componentWillUnmount() {
                clearInterval(this.timer);
            }
            render(props) {
                try {
                    return props.render ? props.render() : null;
                }
                catch (e) {
                    log.scoped(props.owner || "core").error("ticker render failed", e);
                    return null;
                }
            }
        };
        return TickerClass;
    }

    function createApi(addon) {
        const owner = addon.id;
        const base = baseUrl() + "addons/" + addon.id + "/";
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
        return Object.freeze({
            version: VERSION,
            addon: Object.freeze({ id: addon.id, name: addon.name, version: addon.version, author: addon.author || "", base }),
            options,
            option(key, fallback) {
                return Object.prototype.hasOwnProperty.call(options, key) && options[key] !== null && options[key] !== undefined ? options[key] : fallback;
            },
            log: log.scoped(owner),
            get preact() { return preactFor(); },
            get h() { const p = preactFor(); return p ? p.h : null; },
            url: resolve,
            fonts: Object.freeze({
                register(family, relative, opts) {
                    return own(owner, fontFace(family, resolve(relative), opts, owner));
                },
            }),
            css(relative) {
                return own(owner, style.link(resolve(relative), owner));
            },
            cssText(text) {
                return own(owner, style.text(String(text), owner));
            },
            hide(selector, opts) {
                return own(owner, style.hide(selector, opts, owner));
            },
            slots: Object.freeze({
                mount(slot, component, props, opts) {
                    return own(owner, slots.mount(slot, component, props, opts, owner));
                },
                names: slots.names,
            }),
            data: Object.freeze({
                get: data.get,
                getMany: data.getMany,
                children: data.children,
                available: data.available,
                raw: data.raw,
                watch(context, prop, callback, opts) {
                    return own(owner, data.watch(context, prop, callback, opts));
                },
                watchChildren(context, callback, opts) {
                    return own(owner, data.watchChildren(context, callback, opts));
                },
            }),
            on(name, callback) {
                return own(owner, bus.on(name, callback, owner));
            },
            session: sessionView(),
            screen: Object.freeze({
                get current() { return screen; },
                get view() { return status.view; },
                is(id) { return screen === id; },
            }),
            menu: Object.freeze({
                addPage(page) {
                    return own(owner, menu.addPage(page, owner));
                },
                open: menu.open,
                close: menu.close,
                get isOpen() { return menu.isOpen(); },
            }),
            game: Object.freeze({
                require: game.load,
                peek: game.peek,
                modules: () => Object.assign({}, modules),
            }),
            engine: Object.freeze(engineApi(owner)),
            every: t.every,
            after: t.after,
            ui: Object.freeze({
                get Ticker() { return tickerClass(); },
                ticker(every, render) {
                    const Ticker = tickerClass();
                    return Ticker ? modules.preact.h(Ticker, { every, render, owner }) : null;
                },
            }),
            registry: () => JSON.parse(JSON.stringify(registry)),
        });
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
        return registry.tracks.map((t) => {
            const owner = registry.addons.find((a) => a.id === t.addon);
            return {
                addon: t.addon || "",
                name: t.name || t.addon || "?",
                slot: t.slot || "?",
                country: t.country || "",
                version: owner ? owner.version : "",
            };
        });
    }

    function loadAddon(addon) {
        const record = { id: addon.id, name: addon.name, version: addon.version, author: addon.author, kind: addon.kind, status: "loading", error: "" };
        addons.push(record);
        const id = entryModule(addon.entry);
        if (!addon.entry) {
            record.status = "loaded";
            return Promise.resolve();
        }
        if (!id) {
            record.status = "failed";
            record.error = "entry " + addon.entry + " is not a path under swofty/";
            status.failed.push({ id: addon.id, error: record.error });
            log.core.error(addon.id + ": " + record.error);
            return Promise.resolve();
        }
        const started = Date.now();
        return requireModule(id, ADDON_TIMEOUT_MS).then((module) => {
            const load = typeof module === "function" ? module
                : module && typeof module.load === "function" ? module.load
                    : module && module.default && typeof module.default.load === "function" ? module.default.load
                        : null;
            if (!load)
                throw new Error(addon.entry + " exports no load(api) function");
            return load(createApi(addon));
        }).then(() => {
            record.status = "loaded";
            status.loaded.push(addon.id);
            log.core.info("loaded " + addon.id + " " + addon.version + " in " + (Date.now() - started) + " ms");
        }).catch((error) => {
            record.status = "failed";
            record.error = error && error.message ? error.message : String(error);
            status.failed.push({ id: addon.id, error: record.error });
            log.core.error(addon.id + " failed to load", error);
            release(addon.id);
        });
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
            session.poll((name, payload) => bus.emit(name, payload));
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

    function boot() {
        status.view = viewName();
        log.core.info("Swofty Core " + VERSION + " starting in " + status.view + " (" + baseUrl() + ")");
        try {
            style.link(baseUrl() + "css/core.css", "core-css");
        }
        catch (e) {
            log.core.error("cannot load the core's stylesheet", e);
        }
        bus.onListen = (name) => { if (name === "frame") requestFrame(); };
        const ids = Object.keys(GAME_MODULES);
        return Promise.all([loadRegistry(), game.load(GAME_MODULES.Engine)]).then((results) => {
            registry = results[0];
            const Engine = results[1];
            if (registry.log && registry.log.url)
                log.setSink(registry.log.url);
            if (registry.core && registry.core !== VERSION)
                log.core.warn("the registry was built for core " + registry.core + " but core " + VERSION + " is running");
            return Engine && Engine.whenReady ? withTimeout(Engine.whenReady, ENGINE_TIMEOUT_MS, "Engine.whenReady") : true;
        }).then(() => game.loadAll(ids.map((k) => GAME_MODULES[k]))).then((loaded) => {
            modules = {};
            for (const k of ids)
                modules[k] = loaded[GAME_MODULES[k]];
            data.attach(modules.DataStore, modules.DataStoreHelper);
            session.setStageNames(modules.GameTypes);
            try {
                if (modules.Engine && modules.Engine.addListener)
                    modules.Engine.addListener("UpdateFlag", (context) => {
                        try {
                            session.flagFrom(Array.isArray(context) ? context : ["RaceSim", "FlagState"], (name, payload) => bus.emit(name, payload));
                        }
                        catch (e) {
                            log.core.error("flag update failed", e);
                        }
                    });
            }
            catch (e) {
                log.core.warn("cannot listen to flag updates", e);
            }
            if (modules.preact) {
                slots.attach(modules.preact);
                menu.setup(modules.preact, coreInfo());
                menu.install();
                if (status.view === "Frontend")
                    return entry.prepare(modules, menu, baseUrl()).catch((e) => log.core.error("cannot prepare the SWOFTY button", e));
            }
            else {
                log.core.error("the game's Preact is not available: slots and the SWOFTY menu are off");
            }
            return null;
        }).then(() => {
            pollTimer = setInterval(poll, POLL_MS);
            const list = registry.addons.filter((a) => a && typeof a.id === "string");
            log.core.info(list.length + " addon(s) in the registry, " + registry.tracks.length + " custom track(s)");
            const loading = list.reduce((chain, addon) => chain.then(() => loadAddon(addon)), Promise.resolve());
            const rendered = wait(appRendered, RENDER_TIMEOUT_MS, "the view's first render").then(() => {
                if (!modules.preact)
                    return;
                slots.setReady();
                input.install(modules, menu);
                poll();
                return entry.install(modules, menu, slots, status.view, baseUrl());
            });
            return Promise.all([loading, rendered]);
        }).then(() => {
            status.booted = true;
            log.core.info("ready: " + status.loaded.length + " loaded, " + status.failed.length + " failed");
            bus.emit("ready", { loaded: status.loaded.slice(), failed: status.failed.slice() });
        }).catch((error) => {
            log.core.error("boot failed", error);
        });
    }

    const coreApi = createApi({ id: "core", name: "Swofty Core", version: VERSION, author: "Swofty", options: {} });

    exports.VERSION = VERSION;
    exports.status = status;
    exports.api = coreApi;
    exports.ready = new Promise((resolve) => setTimeout(() => boot().then(resolve, resolve), 0));
    try {
        window.swofty = { version: VERSION, status, api: coreApi, open: (page) => menu.open(page), close: () => menu.close(), log: log.lines };
    }
    catch (e) { }
});
