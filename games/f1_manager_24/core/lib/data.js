// DataStore helpers that never throw: reads return a fallback, watches are DataStore listeners where the game's
// DataStoreHelper exists and polled values otherwise.
define(["require", "exports", "./log"], function (require, exports, log) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    let DS = null;
    let Helper = null;
    const polled = new Set();

    function attach(dataStore, dataStoreHelper) {
        DS = dataStore || null;
        Helper = dataStoreHelper && dataStoreHelper.DataStoreHelper ? dataStoreHelper.DataStoreHelper : null;
    }

    function path(context) {
        if (Array.isArray(context))
            return context.map(String);
        if (typeof context === "string")
            return context.split(".").filter(Boolean);
        return [];
    }

    function get(context, prop, fallback) {
        if (!DS)
            return fallback;
        try {
            const value = DS.getValue(path(context), prop);
            return value === undefined || value === null ? fallback : value;
        }
        catch (e) {
            return fallback;
        }
    }

    function getMany(context, props) {
        const out = {};
        if (!DS)
            return out;
        const p = path(context);
        try {
            const values = DS.getValues ? DS.getValues(p, props) : null;
            if (values && typeof values === "object") {
                for (const prop of props)
                    out[prop] = values[prop];
                return out;
            }
        }
        catch (e) { }
        for (const prop of props)
            out[prop] = get(p, prop, undefined);
        return out;
    }

    function children(context, probe) {
        const parent = path(context);
        if (DS) {
            for (const name of ["__getChildrenOfContext", "getChildrenOfContext", "getChildren"]) {
                if (typeof DS[name] !== "function")
                    continue;
                try {
                    const list = DS[name](parent);
                    if (Array.isArray(list))
                        return list.map((c) => Array.isArray(c) ? String(c[c.length - 1]) : String(c));
                }
                catch (e) { }
            }
        }
        const out = [];
        const limit = probe && probe.limit || 32;
        const prop = probe && probe.prop;
        if (!prop)
            return out;
        for (let i = 0; i < limit; ++i) {
            if (get(parent.concat(String(i)), prop, undefined) !== undefined)
                out.push(String(i));
        }
        return out;
    }

    function same(a, b) {
        return a === b || (a !== a && b !== b);
    }

    function watch(context, prop, callback, options) {
        const p = path(context);
        const immediate = !options || options.immediate !== false;
        let removed = false;
        let helper = null;
        if (Helper && !(options && options.poll)) {
            try {
                helper = new Helper();
                helper.addPropertyListener(p, prop, (value) => {
                    if (!removed)
                        safe(callback, value);
                });
                if (immediate)
                    helper.getAllPropertiesNow();
            }
            catch (e) {
                helper = null;
            }
        }
        if (helper) {
            return { remove() { removed = true; try { helper.clear(); } catch (e) { } } };
        }
        const entry = { context: p, prop, callback, last: undefined, first: true, immediate };
        polled.add(entry);
        pollEntry(entry);
        return { remove() { removed = true; polled.delete(entry); } };
    }

    function pollEntry(entry) {
        const value = get(entry.context, entry.prop, undefined);
        if (entry.first) {
            entry.first = false;
            entry.last = value;
            if (entry.immediate)
                safe(entry.callback, value);
            return;
        }
        if (!same(value, entry.last)) {
            entry.last = value;
            safe(entry.callback, value);
        }
    }

    function poll() {
        for (const entry of Array.from(polled))
            pollEntry(entry);
    }

    function safe(callback, value) {
        try {
            callback(value);
        }
        catch (e) {
            log.core.error("data watch callback failed", e);
        }
    }

    exports.attach = attach;
    exports.available = () => !!DS;
    exports.raw = () => DS;
    exports.get = get;
    exports.getMany = getMany;
    exports.children = children;
    exports.watch = watch;
    exports.poll = poll;
    exports.path = path;
});
