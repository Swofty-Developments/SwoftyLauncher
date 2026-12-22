"use strict";
const test = require("node:test");
const assert = require("node:assert");
const fs = require("node:fs");
const path = require("node:path");

function load() {
    const file = path.join(__dirname, "..", "core", "std", "native.js");
    const log = { core: { info() {}, warn() {}, error() {}, debug() {} }, scoped: () => log.core };
    const sent = [];
    const socket = { send: (text) => sent.push(JSON.parse(text)), close() {}, bufferedAmount: 0 };
    const lookup = {
        "../lib/native": { connect: () => Promise.resolve({ socket, port: 1, hello: {} }), hello: () => Promise.resolve(null) },
        "../lib/log": log,
        "../lib/trigger": { watch: () => ({}), hooked: () => false },
    };
    let deps = null;
    let factory = null;
    new Function("define", fs.readFileSync(file, "utf8"))((d, f) => { deps = d; factory = f; });
    const native = {};
    factory.apply(null, deps.map((d) => (d === "exports" ? native : d === "require" ? () => ({}) : lookup[d])));
    return { native, sent };
}

test("the page's screen goes to the native side once there is a connection, and waits for none", async () => {
    const t = load();
    t.native.onConnection((c) => { if (c.state === "open") t.native.tell("screen", { id: "hub" }); });
    t.native.tell("screen", { id: "mainmenu" });
    assert.deepStrictEqual(t.sent.filter((m) => m.method === "screen"), []);
    await t.native.start({ keep: true });
    const calls = t.sent.filter((m) => m.method === "screen");
    assert.ok(calls.length >= 1);
    const last = calls[calls.length - 1];
    assert.deepStrictEqual({ addon: last.addon, capability: last.capability, args: last.args },
        { addon: "swofty.core", capability: "", args: { id: "hub" } });
    t.native.tell("screen", { id: "other" });
    assert.deepStrictEqual(t.sent[t.sent.length - 1].args, { id: "other" });
});
