"use strict";
const test = require("node:test");
const assert = require("node:assert");
const fs = require("node:fs");
const path = require("node:path");

const CAREER = path.join(__dirname, "..", "core", "std", "career.js");
const QUIET = path.join(__dirname, "..", "core", "lib", "quiet.js");

function define(file, lookup) {
    let deps = null;
    let factory = null;
    new Function("define", fs.readFileSync(file, "utf8"))((d, f) => { deps = d; factory = f; });
    const exports = {};
    factory.apply(null, deps.map((d) => (d === "exports" ? exports : d === "require" ? () => ({}) : lookup[d])));
    return exports;
}

function load() {
    const log = { core: { info() {}, warn() {}, error() {}, debug() {} }, flush: () => Promise.resolve() };
    const calls = [];
    const http = {
        stats: () => ({ waiting: 0, active: 0 }),
        failure: (r) => Object.assign(new Error("HTTP " + r.status), { status: r.status }),
        request: () => Promise.resolve({ status: 200, json: { career: "a/2023", year: 2023 } }),
    };
    const quiet = define(QUIET, { "./log": log });
    const career = define(CAREER, { "../lib/log": log, "../lib/quiet": quiet, "../lib/http": http, "../lib/game": { loadAll: () => Promise.resolve({}) }, "../lib/data": { get: () => undefined, getMany: () => ({}), children: () => [] } });
    const looks = [{ addon: "a", key: "2023", when: { career: "a/2023" }, data: { set: "s2023", writes: [{ class: "CarActor", property: "CarDataAsset", asset: "/Game/Swofty/Seasons/2023/Cars/DA.DA" }] } }];
    career.setup({ bridge: { career: "http://127.0.0.1:1/career" }, careers: [{ id: "a/2023", addon: "a", key: "2023", name: "2023", year: 2023 }], records: { "car.look": looks } }, { emit() {} });
    career.setNative({ ready: Promise.resolve(true), call: (cap, method, args) => { calls.push({ cap, method, args }); return Promise.resolve({ status: "ok", reason: null, result: null }); } });
    return { career, calls };
}

test("a season's look set follows the game so a reload of the car classes after the menu write keeps it", async () => {
    const t = load();
    const applied = await t.career.applyLooks(t.career.find("a/2023"));
    assert.strictEqual(applied, true);
    assert.strictEqual(t.calls.length, 1);
    assert.strictEqual(t.calls[0].cap, "career.looks");
    assert.strictEqual(t.calls[0].method, "set");
    assert.strictEqual(t.calls[0].args.follow, true);
    assert.strictEqual(t.calls[0].args.set, "s2023");
    assert.strictEqual(t.calls[0].args.writes.length, 1);
});

test("the stock career gets no look set", async () => {
    const t = load();
    assert.strictEqual(await t.career.applyLooks(t.career.find("stock")), false);
    assert.strictEqual(t.calls.length, 0);
});

const TYPES = ["2020", "2022", "2025", "2026"].map((y) => ({ id: "s/" + y, addon: "s", key: y, name: y + " season", year: Number(y) }));

function loadMounted(mounted, scoped) {
    const t = load();
    const sets = scoped.map((y) => ({ addon: "s", set: "cars" + y, career: y }));
    t.career.setup({ look: mounted, look_sets: sets, bridge: { career: "http://127.0.0.1:1/career" }, careers: TYPES, records: { "car.look": [] } }, { emit() {} });
    return t.career;
}

function warns(mounted, scoped, career) {
    const c = loadMounted(mounted, scoped);
    return c.lookMismatch(c.find(career));
}

test("2025 mounted and a 2022 career warns, naming both", () => {
    const text = warns("s/2025", ["2025", "2026"], "s/2022");
    assert.ok(text.includes("2022 season cars") && text.includes("2025 season cars were loaded when you pressed Play"), text);
    assert.ok(text.includes("press Play again"), text);
});

test("2025 mounted and a stock career warns", () => {
    assert.ok(warns("s/2025", ["2025", "2026"], "stock").includes("F1 Manager 2024 cars"));
});

test("nothing scoped mounted and a 2020 career with 2022 newest does not warn", () => {
    assert.strictEqual(warns("s/2022", ["2025", "2026"], "s/2020"), null);
});

test("2026 mounted and a 2025 career warns", () => {
    assert.ok(warns("s/2026", ["2025", "2026"], "s/2025").includes("2025 season cars, but the 2026 season cars"));
});

test("nothing scoped mounted and a 2025 career warns, saying stock cars were loaded", () => {
    assert.ok(warns("s/2022", ["2025", "2026"], "s/2025").includes("the F1 Manager 2024 cars were loaded"));
    assert.ok(warns("stock", ["2025", "2026"], "s/2025").includes("the F1 Manager 2024 cars were loaded"));
});

test("the look Play mounted, no scoped sets, or no look at all raises nothing", () => {
    assert.strictEqual(warns("s/2025", ["2025", "2026"], "s/2025"), null);
    assert.strictEqual(warns("stock", ["2025", "2026"], "stock"), null);
    assert.strictEqual(warns("s/2025", [], "s/2022"), null);
    assert.strictEqual(warns(undefined, ["2025"], "s/2022"), null);
});
