// std.career: which career type the player is in. The registry's `careers` list (resolved by the launcher) plus the
// built-in stock type, the active type, the `career` event, the `when.career` test and the launcher bridge's
// career/of lookup for a loaded save. The picker (lib/picker.js) sets the type while New Career runs; a loaded career
// gets its type from the slot the player loaded. The active type returns to stock at the main menu.
define(["require", "exports", "../lib/log", "../lib/http", "../lib/game", "../lib/data"], function (require, exports, log, http, game, data) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const STOCK = Object.freeze({ id: "stock", addon: null, addonName: null, key: "stock", name: "F1 Manager 2024", year: 2024, stock: true });
    const LOOKUP_TIMEOUT_MS = 4000;

    let bus = null;
    let types = [];
    let bridge = null;
    let looks = [];
    let nativeApi = null;
    let current = { type: STOCK, pending: false };
    let generation = 0;

    function setup(registry, eventBus) {
        bus = eventBus;
        bridge = registry && registry.bridge && typeof registry.bridge.career === "string" ? registry.bridge.career.replace(/\/+$/, "") : null;
        const lr = registry && registry.records && registry.records["car.look"];
        looks = Array.isArray(lr) ? lr : [];
        types = Array.isArray(registry && registry.careers) ? registry.careers.filter((c) => c && typeof c.id === "string" && typeof c.name === "string") : [];
    }

    function list() {
        return [STOCK].concat(types);
    }

    function find(id) {
        if (id === undefined || id === null || id === "stock")
            return STOCK;
        return types.find((t) => t.id === id) || null;
    }

    function hasTypes() {
        return types.length > 0;
    }

    function snapshot() {
        const t = current.type;
        return { id: t.id, addon: t.addon, key: t.key, name: t.name, year: t.year, stock: !!t.stock, pending: current.pending };
    }

    function set(id, pending) {
        const type = find(id) || STOCK;
        const next = { type, pending: !!pending && !type.stock };
        if (next.type === current.type && next.pending === current.pending)
            return;
        current = next;
        generation++;
        log.core.info("career: " + type.id + (next.pending ? " (pending)" : ""));
        if (bus)
            bus.emit("career", snapshot());
    }

    function reset() {
        set("stock", false);
    }

    function matches(entry, addon, type) {
        if (typeof entry !== "string")
            return false;
        const t = type || current.type;
        if (t.stock)
            return entry === "stock";
        if (entry === t.id)
            return true;
        return entry.indexOf("/") < 0 && entry === t.key && addon === t.addon;
    }

    function holds(when, addon, type) {
        if (!when || when.career === undefined || when.career === null)
            return true;
        const wanted = Array.isArray(when.career) ? when.career : [when.career];
        return wanted.some((entry) => matches(entry, addon, type));
    }

    function usesCareer(when) {
        return !!when && typeof when === "object" && when.career !== undefined && when.career !== null;
    }

    function ask(path) {
        if (!bridge)
            return Promise.resolve(null);
        return http.request("GET", bridge + path, undefined, LOOKUP_TIMEOUT_MS).then((reply) => {
            if (reply.status !== 200 || !reply.json) {
                log.core.warn("career bridge " + path + " answered " + reply.status);
                return null;
            }
            return reply.json;
        }, (err) => {
            log.core.warn("career bridge " + path + " failed: " + (err && err.message));
            return null;
        });
    }

    function resolveLoaded(slot) {
        if (!hasTypes())
            return Promise.resolve();
        const started = generation;
        const path = slot === undefined || slot === null ? "/of" : "/of?slot=" + encodeURIComponent(String(slot));
        return ask(path).then((answer) => {
            if (started !== generation && current.pending)
                return;
            const id = answer && typeof answer.career === "string" ? answer.career : "stock";
            set(find(id) ? id : "stock", false);
        });
    }

    const slots = new Map();

    function lookup(slot) {
        const key = String(slot);
        if (slots.has(key))
            return Promise.resolve(slots.get(key));
        return ask("/of?slot=" + encodeURIComponent(key)).then((answer) => {
            const info = answer ? { career: String(answer.career || "stock"), year: Number(answer.year) || 0, stock: !answer.career || answer.career === "stock" } : null;
            if (info)
                slots.set(key, info);
            return info;
        });
    }

    function cached(slot) {
        return slots.get(String(slot)) || null;
    }

    function forget(slot) {
        if (slot === undefined)
            slots.clear();
        else
            slots.delete(String(slot));
    }

    function start(slot, type) {
        if (!bridge)
            return Promise.reject(new Error("the launcher's career bridge is not available"));
        return http.request("POST", bridge + "/start", JSON.stringify({ career: (type || current.type).id, slot: slot === undefined ? null : slot }), 60000).then((reply) => {
            if (reply.status !== 200)
                throw http.failure(reply);
            return reply.json;
        });
    }

    function pendingGet() {
        return ask("/pending").then((p) => (p && typeof p === "object" ? p : null));
    }

    function pendingPut(state) {
        if (!bridge)
            return Promise.resolve(null);
        const body = JSON.stringify(Object.assign({ career: null, team: null, slot: null, stage: null }, state || {}));
        return http.request("POST", bridge + "/pending", body, LOOKUP_TIMEOUT_MS).then((reply) => {
            if (reply.status !== 200)
                log.core.warn("career bridge /pending answered " + reply.status);
            return reply.json;
        }, (err) => {
            log.core.warn("career bridge /pending failed: " + (err && err.message));
            return null;
        });
    }

    function setNative(handle) {
        nativeApi = handle;
    }

    function applyLooks(type) {
        if (!looks.length || !nativeApi || !type || type.stock)
            return Promise.resolve(false);
        return Promise.resolve(nativeApi.ready).then(() => {
            const mine = looks.filter((r) => r.data && Array.isArray(r.data.writes) && holds(r.data.when || r.when, r.addon, type));
            if (!mine.length)
                return false;
            const writes = [];
            for (const r of mine)
                for (const w of r.data.writes)
                    writes.push(w);
            return nativeApi.call("career.looks", "set", { set: String(mine[0].data.set || type.key), writes }).then((reply) => {
                if (reply.status !== "ok")
                    log.core.info("career.looks.set: " + reply.status + (reply.reason ? " (" + reply.reason + ")" : "") + ", stock cars");
                return reply.status === "ok";
            });
        }).catch((e) => {
            log.core.info("career.looks.set failed: " + (e && e.message));
            return false;
        });
    }

    let stuck = false;
    const RESTORE_RETRY_MS = 500;

    function restoreOnce() {
        return Promise.resolve(nativeApi.ready).then(() => nativeApi.call("career.looks", "restore", null)).then(
            (reply) => ({ status: String((reply && reply.status) || "failed"), reason: reply && reply.reason }),
            (e) => ({ status: "failed", reason: e && e.message }));
    }

    function restoreLooks() {
        if (!looks.length || !nativeApi)
            return Promise.resolve("unavailable");
        return restoreOnce().then((first) => {
            if (first.status !== "failed")
                return first;
            log.core.warn("career.looks.restore failed" + (first.reason ? " (" + first.reason + ")" : "") + ", trying once more");
            return new Promise((resolve) => setTimeout(resolve, RESTORE_RETRY_MS)).then(restoreOnce);
        }).then((last) => {
            stuck = last.status === "failed";
            if (stuck)
                log.core.error("career.looks.restore still failing: " + (last.reason || "failed"));
            return last.status;
        });
    }

    function looksStuck() {
        return stuck;
    }

    function prepareLoad(slot) {
        if (!hasTypes())
            return Promise.resolve(true);
        const wait = current.pending ? Promise.resolve() : resolveLoaded(slot);
        return wait.then(() => (current.type.stock ? restoreLooks() : applyLooks(current.type))).then(() => !(current.type.stock && stuck));
    }


    const SAVE_SETTLE_MS = 2000;
    const SLOT_WAIT_MS = 6000;
    const MENU_WAIT_MS = 20000;
    const LOAD_WAIT_MS = 5000;
    const STUCK_TITLE = "Season cars";
    const STUCK_MESSAGE = "Season cars couldn't be switched back. Restart the game to play a stock career.";
    const DIFFICULTY = { veryeasy: 0, easy: 1, medium: 2, hard: 3, veryhard: 4 };
    const STEPS = ["save", "quit", "start", "load"];

    let ui = null;
    let calls = {};
    let flowing = false;
    let bypass = false;
    let mods = null;

    function setCalls(overrides) {
        calls = Object.assign({}, calls, overrides || {});
    }

    function registerUi(hooks) {
        ui = hooks || null;
    }

    function isFlowing() {
        return flowing;
    }

    function isBypassing() {
        return bypass;
    }

    function modules() {
        if (!mods)
            mods = game.loadAll(["common/core/Engine", "project/utils/FrontendNavigation", "project/data/FrontendScreens"]).then((loaded) => {
                const out = { Engine: loaded["common/core/Engine"], Nav: loaded["project/utils/FrontendNavigation"], Screens: loaded["project/data/FrontendScreens"] };
                if (!out.Engine || !out.Nav || !out.Screens)
                    throw new Error("the game's frontend modules are not loaded");
                return out;
            });
        return mods;
    }

    function pause(ms) {
        return new Promise((resolve) => setTimeout(resolve, ms));
    }

    function slotKeys() {
        const out = {};
        for (const key of data.children(["Save", "Saves"], { prop: "slotName", limit: 64 })) {
            const slot = data.get(["Save", "Saves", key], "slotName", null);
            if (slot)
                out[String(slot)] = data.get(["Save", "Saves", key], "modificationTime", null);
        }
        return out;
    }

    function slotNames() {
        return Object.keys(slotKeys());
    }

    function waitFreshSlot(before) {
        const until = Date.now() + SLOT_WAIT_MS;
        const look = () => {
            const now = slotKeys();
            const fresh = Object.keys(now).filter((n) => !(n in before));
            if (fresh.length)
                return Promise.resolve(fresh[0]);
            const changed = Object.keys(now).filter((n) => JSON.stringify(now[n]) !== JSON.stringify(before[n]));
            if (changed.length)
                return Promise.resolve(changed[0]);
            if (Date.now() > until)
                return Promise.resolve(null);
            return pause(250).then(look);
        };
        return look();
    }

    function quitToMenu(M) {
        return new Promise((resolve, reject) => {
            const timer = setTimeout(() => { M.Nav.onChange.remove(watch); reject(new Error("the game did not return to the main menu")); }, MENU_WAIT_MS);
            const watch = (change) => {
                if (change.screenID === M.Screens.ScreenID.MainMenu) {
                    clearTimeout(timer);
                    M.Nav.onChange.remove(watch);
                    resolve();
                }
            };
            M.Nav.onChange.add(watch);
            M.Engine.sendEvent("QuitGame");
        });
    }

    function sendRaw(M, name, arg) {
        bypass = true;
        try {
            if (arg === undefined)
                M.Engine.sendEvent(name);
            else
                M.Engine.sendEvent(name, arg);
        }
        finally {
            bypass = false;
        }
    }

    function difficulty(value) {
        if (typeof value === "number")
            return value;
        return DIFFICULTY[String(value || "").toLowerCase().replace(/[^a-z]/g, "")];
    }

    function applySettings(M, settings) {
        const s = settings || {};
        if (typeof s.firstName === "string" && s.firstName)
            sendRaw(M, "PlayerFirstNameChange", s.firstName);
        if (typeof s.lastName === "string" && s.lastName)
            sendRaw(M, "PlayerLastNameChange", s.lastName);
        if (s.guidance !== undefined)
            sendRaw(M, "ChangeFirstTimeGuidance", !!s.guidance);
        const design = difficulty(s.carDevelopment);
        if (design !== undefined)
            sendRaw(M, "ChangeCarDevDesignExpertiseGainDifficulty", design);
        const race = difficulty(s.raceAI);
        if (race !== undefined)
            sendRaw(M, "ChangeRaceSimAIDifficulty", race);
    }

    function overlay(show, state) {
        if (show && ui && ui.overlay)
            ui.overlay(state);
    }

    function runStart(type, opts) {
        const o = opts || {};
        const show = o.show !== false;
        const steps = [
            ["Saving your career", (M) => {
                const before = slotKeys();
                sendRaw(M, "NewSave");
                return pause(SAVE_SETTLE_MS).then(() => waitFreshSlot(before)).then((slot) => { flow.slot = slot; });
            }],
            ["Returning to the main menu", (M) => (calls.quitToMenu ? calls.quitToMenu(type) : quitToMenu(M))],
            ["Building the " + type.year + " season", () => (calls.start ? calls.start(type) : start(flow.slot, type))],
            ["Loading your career", (M) => {
                set(type.id, true);
                return applyLooks(type).then(() => sendRaw(M, flow.slot ? "LoadGame" : "ContinueGame", flow.slot || undefined));
            }],
        ];
        const flow = { slot: o.slot === undefined ? null : o.slot };
        const first = o.from || 0;
        flowing = true;
        set(type.id, true);
        overlay(show, { year: type.year, step: steps[first][0], error: null });
        let chain = modules();
        steps.forEach((s, i) => {
            if (i < first)
                return;
            chain = chain.then((M) => {
                overlay(show, { step: s[0] });
                log.core.info("career start: " + s[0]);
                return pendingPut({ career: type.id, team: o.team === undefined ? null : o.team, slot: flow.slot, stage: STEPS[i] }).then(() => s[1](M)).then(() => M);
            });
        });
        return chain.then(() => {
            set(type.id, false);
            flowing = false;
            overlay(show, null);
            return pendingPut(null).then(() => ({ slot: flow.slot }));
        }, (e) => {
            log.core.error("career start failed", e);
            flowing = false;
            overlay(show, { error: String((e && e.message) || e) });
            return pendingPut(null).then(() => { throw e; });
        });
    }

    function newCareer(opts) {
        const o = opts || {};
        const type = o.type ? (typeof o.type === "string" ? find(o.type) : o.type) : null;
        if (o.type && !type)
            return Promise.reject(new Error("unknown career type " + o.type));
        if (flowing)
            return Promise.reject(new Error("a career is already being started"));
        const season = type && !type.stock ? type : null;
        const show = o.show !== false;
        if (o.setup === false) {
            if (!season)
                return Promise.resolve({ slot: null });
            return runStart(season, { team: o.team, show, from: o.from });
        }
        return modules().then((M) => {
            const team = Number(o.team);
            if (!(team >= 1))
                throw new Error("newCareer needs the stock TeamID of the team to play");
            if (!season && stuck) {
                log.core.error("a stock career was blocked: career.looks.restore failed");
                if (show && ui && ui.blocked)
                    ui.blocked(STUCK_TITLE, STUCK_MESSAGE);
                throw new Error(STUCK_MESSAGE);
            }
            if (season)
                set(season.id, true);
            sendRaw(M, "SkipCinematics");
            sendRaw(M, "ChangeTeam", team);
            applySettings(M, o.settings);
            sendRaw(M, "NewCareer");
            if (season)
                return runStart(season, { team, show });
            const before = slotKeys();
            sendRaw(M, "NewSave");
            return pause(SAVE_SETTLE_MS).then(() => waitFreshSlot(before)).then((slot) => ({ slot }));
        });
    }

    function load(slot, opts) {
        const show = !opts || opts.show !== false;
        const named = slot === undefined || slot === null ? null : String(slot);
        return modules().then((M) => {
            const wait = new Promise((resolve) => setTimeout(() => resolve(true), LOAD_WAIT_MS));
            return Promise.race([prepareLoad(named), wait]).then((ok) => {
                if (ok === false) {
                    log.core.error("a stock career was blocked: career.looks.restore failed");
                    if (show && ui && ui.blocked)
                        ui.blocked(STUCK_TITLE, STUCK_MESSAGE);
                    throw new Error(STUCK_MESSAGE);
                }
                sendRaw(M, named === null ? "ContinueGame" : "LoadGame", named === null ? undefined : named);
            });
        });
    }

    function blocksStock() {
        return !current.pending && stuck;
    }

    function api(native) {
        const view = {
            get id() { return current.type.id; },
            get addon() { return current.type.addon; },
            get key() { return current.type.key; },
            get name() { return current.type.name; },
            get year() { return current.type.year; },
            get stock() { return !!current.type.stock; },
            get pending() { return current.pending; },
            newCareer,
            loadGame: load,
            get types() { return list().map((t) => ({ id: t.id, addon: t.addon, key: t.key, name: t.name, year: t.year, stock: !!t.stock })); },
        };
        const out = {};
        const configurable = (descriptors) => {
            for (const key of Object.keys(descriptors))
                descriptors[key].configurable = true;
            return descriptors;
        };
        if (native)
            Object.defineProperties(out, configurable(Object.getOwnPropertyDescriptors(native)));
        Object.defineProperties(out, configurable(Object.getOwnPropertyDescriptors(view)));
        return Object.freeze(out);
    }

    exports.STOCK = STOCK;
    exports.setup = setup;
    exports.list = list;
    exports.find = find;
    exports.hasTypes = hasTypes;
    exports.snapshot = snapshot;
    exports.set = set;
    exports.reset = reset;
    exports.holds = holds;
    exports.usesCareer = usesCareer;
    exports.resolveLoaded = resolveLoaded;
    exports.start = start;
    exports.api = api;
    exports.registerUi = registerUi;
    exports.setCalls = setCalls;
    exports.isFlowing = isFlowing;
    exports.isBypassing = isBypassing;
    exports.runStart = runStart;
    exports.newCareer = newCareer;
    exports.load = load;
    exports.slotNames = slotNames;
    exports.blocksStock = blocksStock;
    exports.STUCK_TITLE = STUCK_TITLE;
    exports.STUCK_MESSAGE = STUCK_MESSAGE;
    exports.lookup = lookup;
    exports.cached = cached;
    exports.forget = forget;
    exports.pendingGet = pendingGet;
    exports.pendingPut = pendingPut;
    exports.setNative = setNative;
    exports.applyLooks = applyLooks;
    exports.restoreLooks = restoreLooks;
    exports.looksStuck = looksStuck;
    exports.prepareLoad = prepareLoad;
    exports.hasBridge = () => !!bridge;
    exports.current = () => current.type;
    exports.isPending = () => current.pending;
});
