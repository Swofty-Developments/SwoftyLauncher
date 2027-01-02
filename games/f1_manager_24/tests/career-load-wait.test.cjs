"use strict";
const test = require("node:test");
const assert = require("node:assert");
const fs = require("node:fs");
const path = require("node:path");

const CORE = path.join(__dirname, "..", "core");

function define(file, lookup) {
    let deps = null;
    let factory = null;
    new Function("define", fs.readFileSync(path.join(CORE, file), "utf8"))((d, f) => { deps = d; factory = f; });
    const exports = {};
    factory.apply(null, deps.map((d) => (d === "exports" ? exports : d === "require" ? () => ({}) : lookup[d])));
    return exports;
}

const pass = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const never = () => new Promise(() => {});

function load(lookupMs, opts = {}) {
    const lines = [];
    const order = [];
    let asked = 0;
    const say = (level) => (line) => lines.push(level + " " + line);
    const log = { core: { info: say("info"), warn: say("warn"), error: say("error"), debug() {} }, flush: () => Promise.resolve() };
    const quiet = define("lib/quiet.js", { "./log": log });
    const http = {
        stats: () => ({}),
        failure: (r) => new Error("HTTP " + r.status),
        request: (method, url) => {
            if (!url.includes("/of"))
                return Promise.resolve({ status: 200, json: null });
            const ms = asked++ < (opts.quick || 0) ? 0 : lookupMs;
            if (ms === "refused")
                return Promise.reject(new Error("connection refused"));
            return (ms === null ? never() : pass(ms)).then(() => ({ status: 200, json: { career: "s/2008", year: 2008 } }));
        },
    };
    const engine = { sendEvent: (...a) => order.push(a.join(" ")) };
    const game = { loadAll: () => Promise.resolve({ "common/core/Engine": engine, "project/utils/FrontendNavigation": {}, "project/data/FrontendScreens": {} }) };
    const career = define("std/career.js", { "../lib/log": log, "../lib/quiet": quiet, "../lib/http": http, "../lib/game": game, "../lib/data": { get: () => undefined, getMany: () => ({}), children: () => [] } });
    const rules = [{ addon: "s", key: "2008", when: { career: "s/2008" }, data: { drs: false, ers: false } }];
    career.setup({ bridge: { career: "http://127.0.0.1:1/career" }, careers: [{ id: "s/2008", addon: "s", key: "2008", name: "2008", year: 2008 }], records: { "car.look": [], "race.rules": rules } }, { emit() {} });
    career.setNative({ ready: Promise.resolve(true), call: (cap, method) => { order.push(cap + "." + method); return Promise.resolve({ status: "ok", reason: null, result: null }); } });
    return { career, order, lines };
}

const loaded = (t) => t.order.filter((o) => o.startsWith("LoadGame"));

const timed = async (promise) => {
    const started = Date.now();
    await promise;
    return Date.now() - started;
};

test("a save the launcher already identified waits past five seconds for its rules", async () => {
    const t = load(6000, { quick: 1 });
    await t.career.lookup("save2");
    await t.career.load("save2");
    assert.deepStrictEqual(t.order, ["race.rules.set", "LoadGame save2"]);
    assert.ok(t.lines.includes("info career: race rules set for s/2008, DRS off, ERS off"));
    assert.ok(!t.lines.some((l) => l.includes("before its season was applied")));
});

test("a launcher that never answers holds the load for five seconds and it says so", async () => {
    const t = load(null);
    const took = await timed(t.career.load("save2"));
    assert.ok(took >= 4900 && took < 7000, took + " ms");
    assert.deepStrictEqual(t.order, ["LoadGame save2"]);
    assert.ok(t.lines.includes("warn career: LoadGame save2 goes to the game after 5 s before its season was applied, the launcher had not answered which career it is"));
});

test("a launcher that refuses the connection holds the load no longer than five seconds", async () => {
    const t = load("refused");
    const took = await timed(t.career.load("save2"));
    assert.ok(took < 7000, took + " ms");
    assert.deepStrictEqual(loaded(t), ["LoadGame save2"]);
});

test("pressing load again returns the load on its way and does not restart its wait", async () => {
    const t = load(null);
    const started = Date.now();
    const first = t.career.load("save2");
    await pass(3000);
    const second = t.career.load("save2");
    assert.strictEqual(second, first);
    await second;
    assert.ok(Date.now() - started < 7000);
    assert.deepStrictEqual(loaded(t), ["LoadGame save2"]);
});

test("a second load takes the place of one still waiting for the launcher, which is told it was not sent", async () => {
    const t = load(100);
    const first = assert.rejects(t.career.load("save2"), (e) => e.notSent === true);
    await pass(20);
    await t.career.load("save3");
    await first;
    assert.deepStrictEqual(loaded(t), ["LoadGame save3"]);
});

test("going back to a save after asking for another one opens the one asked for last", async () => {
    const t = load(100);
    const first = t.career.load("save2");
    const other = assert.rejects(t.career.load("save3"), (e) => e.notSent === true);
    const again = t.career.load("save2");
    await Promise.all([first, other, again]);
    assert.deepStrictEqual(loaded(t), ["LoadGame save2"]);
});

test("a newer load that is not wanted leaves the older one to load", async () => {
    const t = load(100);
    const first = t.career.load("save2");
    const room = assert.rejects(t.career.load("save3", { show: false, wanted: () => false }), /given up/);
    await Promise.all([first, room]);
    assert.deepStrictEqual(loaded(t), ["LoadGame save2"]);
});

test("the player's press on a save a room is opening sends it once, even if the room gives it up", async () => {
    const t = load(100);
    let wanted = true;
    const room = t.career.load("save2", { show: false, wanted: () => wanted });
    const player = t.career.load("save2");
    wanted = false;
    await Promise.all([room, player]);
    assert.deepStrictEqual(loaded(t), ["LoadGame save2"]);
});

test("a load's request goes ahead of the ones waiting in the loopback queue", async () => {
    const http = define("lib/http.js", {});
    const ran = [];
    const job = (name) => () => pass(5).then(() => ran.push(name));
    await Promise.all([
        http.exclusive(job("active")),
        http.exclusive(job("waiting")),
        http.exclusive(job("load"), null, undefined, false, true),
    ]);
    assert.deepStrictEqual(ran, ["active", "load", "waiting"]);
});
