"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");

function amd(file, imports) {
    const exports = {};
    new Function("define", fs.readFileSync(file, "utf8"))((deps, factory) => {
        factory(...deps.map((id) => id === "exports" ? exports : imports[id]));
    });
    return exports;
}

async function fixture(stock) {
    let ready = true;
    let unreadable = false;
    let value = 12;
    let next = 0;
    let attempts = 0;
    const active = new Map();
    const events = new Map();
    const cpp = {
        GetValue() {
            if (unreadable) throw new Error("context unavailable");
            return value;
        },
        GetPropertyListener(context, prop, callback) {
            const id = next++;
            active.set(id, callback);
            return id;
        },
        GetContextChildrenListener(context, callback) {
            attempts++;
            if (!ready) throw new Error("store not ready");
            const id = next++;
            active.set(id, callback);
            return id;
        },
        ReleaseListener(id) {
            assert.ok(active.delete(id), "listener released exactly once");
        },
    };
    let ds;
    let helper;
    if (stock) {
        ds = amd(path.join(stock, "DataStore.js"), {
            "common/core/Assert": {},
            "common/core/Engine": {
                __whenReadyForSystemInit: Promise.resolve(),
                isCoherentPlayer: () => false,
                callBoundFunction: async () => cpp,
                __onSystemInitialiseComplete() {},
                defaultCatch(error) { throw error; },
                addListener(id, callback) { events.set(id, callback); },
                removeListener(id) { assert.ok(events.delete(id)); },
            },
        });
        ds.attachToEngineReadyForSystem();
        await new Promise(setImmediate);
        helper = amd(path.join(stock, "DataStoreHelper.js"), { "common/core/DataStore": ds });
    } else {
        ds = {
            getValue: (...args) => cpp.GetValue(...args),
            getPropertyListener: (...args) => cpp.GetPropertyListener(...args),
            getContextChildrenListener: (...args) => cpp.GetContextChildrenListener(...args),
            releaseListener: (id) => cpp.ReleaseListener(id),
        };
        helper = { DataStoreHelper: class {
            listeners = [];
            addPropertyListener(context, prop, callback) {
                const id = ds.getPropertyListener(context, prop, callback);
                this.listeners.push({ id, context, prop, callback });
            }
            getAllPropertiesNow() {
                for (const listener of this.listeners)
                    listener.callback(ds.getValue(listener.context, listener.prop));
            }
            clear() {
                for (const listener of this.listeners) ds.releaseListener(listener.id);
                this.listeners = [];
            }
        } };
    }
    const data = amd(path.join(__dirname, "../core/lib/data.js"), {
        "./log": { core: { error() {} } },
    });
    data.attach(ds, helper);
    return {
        data, active,
        attempts: () => attempts,
        ready(v) { ready = v; },
        unreadable(v) { unreadable = v; },
        value(v) { value = v; },
        emit(kind, contexts) {
            for (const callback of active.values())
                (stock ? events.get(callback) : callback)(kind, contexts);
        },
    };
}

function contracts(label, stock) {
    const options = { skip: stock === null ? "set SWOFTY_F1M_UI to extracted stock DataStore.js and DataStoreHelper.js" : false };
    test(label + ": failed child subscriptions recover and retain sparse IDs", options, async () => {
        const f = await fixture(stock);
        f.ready(false);
        // Missing native data can persist for many polling ticks before engine readiness.
        for (let i = 0; i < 70; i++) assert.deepEqual(f.data.children(["RaceSim", "RaceStandings"]), []);
        f.ready(true);
        assert.deepEqual(f.data.children(["RaceSim", "RaceStandings"]), []);
        assert.equal(f.active.size, 1);
        f.emit("Complete", [["RaceSim", "RaceStandings", "217"]]);
        assert.deepEqual(f.data.children(["RaceSim", "RaceStandings"]), ["217"]);
        f.emit("Added", [["RaceSim", "RaceStandings", "83"]]);
        f.emit("Removed", [["RaceSim", "RaceStandings", "217"]]);
        assert.deepEqual(f.data.children(["RaceSim", "RaceStandings"]), ["83"]);
        assert.equal(f.attempts(), 71, "successful listener ID zero is cached");
    });

    test(label + ": failed initial reads release the helper before polling", options, async () => {
        const f = await fixture(stock);
        f.unreadable(true);
        const seen = [];
        const watch = f.data.watch(["RaceSim"], "currentLap", (v) => seen.push(v));
        assert.equal(f.active.size, 0, "failed native watch was released");
        f.unreadable(false);
        f.value(13);
        f.data.poll();
        assert.equal(seen.at(-1), 13);
        watch.remove();
        watch.remove();
        f.value(14);
        f.data.poll();
        assert.equal(seen.at(-1), 13, "removed polling watch stays stopped");
    });

    test(label + ": healthy property watches release on removal", options, async () => {
        const f = await fixture(stock);
        const seen = [];
        const watch = f.data.watch(["RaceSim"], "currentLap", (v) => seen.push(v));
        assert.deepEqual(seen, [12]);
        assert.equal(f.active.size, 1);
        watch.remove();
        watch.remove();
        assert.equal(f.active.size, 0);
    });
}

contracts("DataStore contract", undefined);
contracts("shipped Gameface modules", process.env.SWOFTY_F1M_UI || null);
