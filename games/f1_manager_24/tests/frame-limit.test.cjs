"use strict";
const test = require("node:test");
const assert = require("node:assert");
const fs = require("node:fs");
const path = require("node:path");

const CORE = path.join(__dirname, "..", "core");

function load(answer) {
    const calls = [];
    const sent = [];
    const log = { core: { info() {}, warn() {}, error() {} }, scoped: () => log.core };
    let filter = null;
    const trigger = { filter: (fn) => { filter = fn; return { remove() {} }; }, hooked: () => true, send: (args) => sent.push(args) };
    const lookup = {
        "../lib/log": log,
        "../lib/trigger": trigger,
        "../lib/data": { get: (at, name, other) => other, available: () => false },
        "../lib/game": { peek: () => null },
        "./native": { callFor: (addon, capability, method, args) => { calls.push({ addon, capability, method, on: args.on }); return Promise.resolve(answer || { status: "ok" }); } },
    };
    let deps = null;
    let factory = null;
    new Function("define", fs.readFileSync(path.join(CORE, "std/gate.js"), "utf8"))((d, f) => { deps = d; factory = f; });
    const exports = {};
    factory.apply(null, deps.map((d) => (d === "exports" ? exports : d === "require" ? () => ({}) : lookup[d])));
    return {
        gate: exports.forAddon("swofty.mp", ["race.control"]), drop: exports.drop, calls, sent,
        press: () => filter(["PreSessionClosed"]),
    };
}

const flush = async () => { for (let i = 0; i < 4; i++) await Promise.resolve(); };

test("a kept start asks for the frame limit and goes on asking until it is sent", async (t) => {
    t.mock.timers.enable({ apis: ["setTimeout"] });
    const w = load();
    await w.gate.hold("the room");
    assert.deepStrictEqual(w.calls, []);
    assert.ok(w.press());
    assert.deepStrictEqual(w.calls, [{ addon: "swofty.mp", capability: "race.control", method: "frame_limit", on: true }]);
    await flush();
    t.mock.timers.tick(5000);
    await flush();
    t.mock.timers.tick(5000);
    assert.deepStrictEqual(w.calls.map((c) => c.on), [true, true, true]);
    await w.gate.start();
    assert.strictEqual(w.sent.length, 1);
    assert.deepStrictEqual(w.calls.map((c) => c.on), [true, true, true, false]);
    t.mock.timers.tick(20000);
    assert.strictEqual(w.calls.length, 4);
});

test("a dropped start and a released hold let the limit go once", async (t) => {
    t.mock.timers.enable({ apis: ["setTimeout"] });
    const w = load();
    await w.gate.hold("the room");
    w.press();
    w.drop("the host's session");
    assert.deepStrictEqual(w.calls.map((c) => c.on), [true, false]);
    w.press();
    await w.gate.release();
    await w.gate.release();
    assert.deepStrictEqual(w.calls.map((c) => c.on), [true, false, true, false]);
    t.mock.timers.tick(20000);
    assert.strictEqual(w.calls.length, 4);
});

test("a native core that refuses it is asked once a wait", async (t) => {
    t.mock.timers.enable({ apis: ["setTimeout"] });
    const w = load({ status: "refused", reason: "unknown method race.control.frame_limit" });
    await w.gate.hold("the room");
    w.press();
    await flush();
    t.mock.timers.tick(20000);
    assert.strictEqual(w.calls.length, 1);
    await w.gate.start();
    assert.strictEqual(w.calls.length, 1);
});

test("one that can't take it now is asked again", async (t) => {
    t.mock.timers.enable({ apis: ["setTimeout"] });
    const w = load({ status: "unavailable", reason: "no launcher is connected" });
    await w.gate.hold("the room");
    w.press();
    await flush();
    t.mock.timers.tick(5000);
    assert.strictEqual(w.calls.length, 2);
});
