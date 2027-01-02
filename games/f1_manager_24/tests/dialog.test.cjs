"use strict";
const test = require("node:test");
const assert = require("node:assert");
const fs = require("node:fs");
const path = require("node:path");

const CORE = path.join(__dirname, "..", "core");
const log = { core: { info() {}, warn() {}, error() {}, debug() {} } };

function define(file, lookup) {
    let deps = null;
    let factory = null;
    new Function("define", fs.readFileSync(path.join(CORE, file), "utf8"))((d, f) => { deps = d; factory = f; });
    const exports = {};
    factory.apply(null, deps.map((d) => (d === "exports" ? exports : d === "require" ? () => ({}) : d === "../lib/dialog" || d === "./dialog" ? define("lib/dialog.js", {}) : lookup[d])));
    return exports;
}

// Preact 8's render(vnode, parent, merge): without merge it appends, and null is an empty text node.
function page() {
    const roots = [];
    const element = () => ({
        childNodes: [],
        appendChild(node) { node.parentNode = this; this.childNodes.push(node); },
    });
    global.document = { createElement: element, body: { appendChild: (root) => roots.push(root) } };
    const preact = {
        h: (type, props) => ({ type, props: props || {} }),
        render(vnode, parent, merge) {
            const node = { vnode };
            if (merge && merge.parentNode === parent) {
                node.parentNode = parent;
                parent.childNodes[parent.childNodes.indexOf(merge)] = node;
            }
            else
                parent.appendChild(node);
            return node;
        },
    };
    const open = () => roots.flatMap((r) => r.childNodes).filter((n) => n.vnode && n.vnode.type === "dialog").map((n) => n.vnode.props);
    return { preact, open };
}

const game = {
    loadAll: (names) => Promise.resolve(Object.fromEntries(names.map((n) => [n, {
        ModalHorizontalDialogBox: "dialog", DefaultDialogButtons: {}, EDialogStatus: {}, VoltaLayerPriority: {}, VoltaModuleFocusPriority: {},
    }]))),
};

function close(t) {
    t.open()[0].onDefaultOK();
    assert.strictEqual(t.open().length, 0);
}

test("the notice for a room that was left closes, and shows again as one dialog", async () => {
    const t = page();
    const left = define("std/left.js", { "../lib/log": log, "../lib/game": game });
    let feed = null;
    await left.install({ modules: { preact: t.preact }, native: { listen: (event, fn) => { feed = fn; } } });
    feed({ left: true });
    close(t);
    feed({ left: false });
    feed({ left: true });
    assert.strictEqual(t.open().length, 1);
    close(t);
});

test("the notice for a career that did not load is one dialog, and closes", async () => {
    const t = page();
    const unloaded = define("std/unloaded.js", { "../lib/log": log, "../lib/game": game });
    const feeds = {};
    unloaded.listen({ listen: (event, fn) => { feeds[event] = fn; } });
    await unloaded.install({ modules: { preact: t.preact } });
    feeds["career.load_failed"]({ restored: false });
    feeds["career.load_failed"]({ restored: true });
    assert.deepStrictEqual(t.open().map((p) => p.richDescription), [unloaded.RESTORED]);
    close(t);
    feeds["career.load_failed"]({ restored: false });
    assert.strictEqual(t.open().length, 1);
    close(t);
});

test("the weekend stop closes, and stops the next press with one dialog", async () => {
    const t = page();
    const stop = define("lib/stop.js", { "./log": log, "./game": game });
    const values = { nextRaceID: 1, trackID: 29, advanceType: 42 };
    const Engine = { sendEvent() {} };
    await stop.install({
        modules: { preact: t.preact, Engine, DataStore: { getValue: (keys, prop) => values[prop] } },
        registry: { off_tracks: [{ id: 29, name: "Imola", addon_name: "Tracks" }], records: { track: [] }, addons: [] },
        tracks: { available: () => false, slotStatus: () => "ok" },
    });
    Engine.sendEvent("AdvanceToNextEvent");
    close(t);
    Engine.sendEvent("AdvanceToNextEvent");
    assert.strictEqual(t.open().length, 1);
    close(t);
});

test("the progressive new season notice closes", async (context) => {
    context.mock.timers.enable({ apis: ["setInterval"] });
    const t = page();
    const progressive = define("std/progressive.js", { "../lib/log": log, "../lib/game": game, "./career": { progressive: () => ({ start: 2022, year: 2022 }) } });
    const DataStore = { getValue: (keys, prop) => (prop === "nextRaceID" ? 1 : 2023) };
    await progressive.install({ modules: { preact: t.preact, DataStore } });
    progressive.check();
    assert.strictEqual(t.open().length, 1);
    close(t);
});
