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

function load(lookupMs) {
    const lines = [];
    const order = [];
    const say = (level) => (line) => lines.push(level + " " + line);
    const log = { core: { info: say("info"), warn: say("warn"), error: say("error"), debug() {} }, flush: () => Promise.resolve() };
    const quiet = define("lib/quiet.js", { "./log": log });
    const http = {
        stats: () => ({}),
        failure: (r) => new Error("HTTP " + r.status),
        request: (method, url) => {
            if (!url.includes("/of"))
                return Promise.resolve({ status: 200, json: null });
            return (lookupMs === null ? never() : pass(lookupMs)).then(() => ({ status: 200, json: { career: "s/2008", year: 2008 } }));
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

test("a lookup answered after more than five seconds still gets the season's rules before the load", async () => {
    const t = load(6000);
    await t.career.load("save2");
    assert.deepStrictEqual(t.order, ["race.rules.set", "LoadGame save2"]);
    assert.ok(t.lines.includes("info career: race rules set for s/2008, DRS off, ERS off"));
    assert.ok(!t.lines.some((l) => l.includes("before its season was applied")));
});

test("a load that goes ahead on timeout says so", async () => {
    const t = load(null);
    const started = Date.now();
    await t.career.load("save2");
    assert.ok(Date.now() - started >= 19900);
    assert.deepStrictEqual(t.order, ["LoadGame save2"]);
    assert.ok(t.lines.includes("warn career: LoadGame save2 goes to the game after 20 s before its season was applied, the launcher had not said which career it is"));
});

test("a second load takes the place of one still waiting for the launcher", async () => {
    const t = load(100);
    const first = assert.rejects(t.career.load("save2"), /given up/);
    await pass(20);
    await t.career.load("save3");
    await first;
    assert.deepStrictEqual(t.order.filter((o) => o.startsWith("LoadGame")), ["LoadGame save3"]);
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
