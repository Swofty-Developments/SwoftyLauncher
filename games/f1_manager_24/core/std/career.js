// std.career: which career type the player is in. The registry's `careers` list (resolved by the launcher) plus the
// built-in stock type, the active type, the `career` event, the `when.career` test and the launcher bridge's
// career/of lookup for a loaded save. The picker (lib/picker.js) sets the type while New Career runs; a loaded career
// gets its type from the slot the player loaded. The active type returns to stock at the main menu.
define(["require", "exports", "../lib/log", "../lib/http"], function (require, exports, log, http) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const STOCK = Object.freeze({ id: "stock", addon: null, addonName: null, key: "stock", name: "F1 Manager 2024", year: 2024, stock: true });
    const LOOKUP_TIMEOUT_MS = 4000;

    let bus = null;
    let types = [];
    let bridge = null;
    let current = { type: STOCK, pending: false };
    let generation = 0;

    function setup(registry, eventBus) {
        bus = eventBus;
        bridge = registry && registry.bridge && typeof registry.bridge.career === "string" ? registry.bridge.career.replace(/\/+$/, "") : null;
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

    function matches(entry, addon) {
        if (typeof entry !== "string")
            return false;
        const t = current.type;
        if (t.stock)
            return entry === "stock";
        if (entry === t.id)
            return true;
        return entry.indexOf("/") < 0 && entry === t.key && addon === t.addon;
    }

    function holds(when, addon) {
        if (!when || when.career === undefined || when.career === null)
            return true;
        const wanted = Array.isArray(when.career) ? when.career : [when.career];
        return wanted.some((entry) => matches(entry, addon));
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

    function start(slot) {
        if (!bridge)
            return Promise.reject(new Error("the launcher's career bridge is not available"));
        return http.request("POST", bridge + "/start", JSON.stringify({ career: current.type.id, slot: slot === undefined ? null : slot }), 60000).then((reply) => {
            if (reply.status !== 200)
                throw http.failure(reply);
            return reply.json;
        });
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
            get types() { return list().map((t) => ({ id: t.id, addon: t.addon, key: t.key, name: t.name, year: t.year, stock: !!t.stock })); },
        };
        const out = Object.defineProperties({}, Object.getOwnPropertyDescriptors(view));
        if (native)
            Object.defineProperties(out, Object.getOwnPropertyDescriptors(native));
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
    exports.current = () => current.type;
    exports.isPending = () => current.pending;
});
