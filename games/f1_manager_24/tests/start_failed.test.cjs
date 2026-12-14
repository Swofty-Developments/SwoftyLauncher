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

function load(opts) {
    const lines = [];
    const requests = [];
    const sent = [];
    const log = {
        core: { info: (m) => lines.push(m), warn: (...a) => lines.push("WARN " + a.join(" ")), error: (...a) => lines.push("ERROR " + a.join(" ")), debug() {} },
        flush: () => Promise.resolve(),
    };
    const answers = Object.assign({ start: { status: 200, json: { ok: true } }, discard: { status: 200, json: { ok: true, slot: "save1", backup: "/b/1-save1.sav" } } }, opts && opts.answers);
    let pending = null;
    const http = {
        stats: () => ({ waiting: 0, active: 0 }),
        failure: (r) => Object.assign(new Error("HTTP " + r.status + (r.json && r.json.error ? ": " + r.json.error : "")), { status: r.status }),
        request: (method, url, body) => {
            const route = url.replace(/^.*\//, "");
            requests.push({ method, route, body: body ? JSON.parse(body) : null });
            if (route === "pending" && method === "POST") {
                pending = JSON.parse(body);
                return Promise.resolve({ status: 200, json: pending });
            }
            if (route === "pending")
                return Promise.resolve({ status: 200, json: pending && pending.career ? pending : null });
            const a = answers[route];
            return Promise.resolve(typeof a === "function" ? a() : a);
        },
    };
    const M = { Engine: { sendEvent: (n, a) => sent.push(a === undefined ? n : n + ":" + a) } };
    const game = { loadAll: () => Promise.resolve({ "common/core/Engine": M.Engine }) };
    const quiet = define(QUIET, { "./log": log });
    const career = define(CAREER, { "../lib/log": log, "../lib/quiet": quiet, "../lib/http": http, "../lib/game": game, "../lib/data": { get: () => undefined, getMany: () => ({}), children: () => [] } });
    career.setup({ bridge: { career: "http://127.0.0.1:1/career" }, careers: [{ id: "a/2023", addon: "a", key: "a/2023", name: "2023", year: 2023 }], records: {} }, { emit() {} });
    const ui = { overlays: [], notices: [], blocked: [] };
    const hooks = { overlay: (s) => ui.overlays.push(s), notice: (n) => ui.notices.push(n), blocked: (...a) => ui.blocked.push(a) };
    career.registerUi(hooks);
    career.setCalls({ quitToMenu: () => Promise.resolve() });
    return { career, ui, lines, requests, sent, getPending: () => pending };
}

const FAIL = { status: 500, json: { ok: false, error: "F1 Manager 2024 isn't installed here" } };

test("a failed /start shows a notice with the reason, no modal, and keeps the saved stage", async () => {
    const t = load({ answers: { start: FAIL } });
    const type = t.career.find("a/2023");
    await assert.rejects(t.career.runStart(type, { team: 3, slot: null, from: 1 }), /isn't installed here/);
    assert.strictEqual(t.ui.notices.length, 1);
    assert.match(t.ui.notices[0].reason, /isn't installed here/);
    assert.strictEqual(t.ui.notices[0].year, 2023);
    assert.deepStrictEqual(t.ui.blocked, [], "no modal");
    assert.ok(!t.ui.overlays.some((o) => o && o.error), "the blocking build overlay never shows the error");
    assert.strictEqual(t.getPending().stage, "start", "the stage stays saved");
    assert.strictEqual(t.getPending().career, "a/2023");
    assert.deepStrictEqual(t.sent, [], "nothing is sent to the game");
    assert.ok(!t.requests.some((r) => r.route === "discard"), "nothing is removed by itself");
});

test("Retry runs /start again and finishes the career start when it works", async () => {
    let n = 0;
    const t = load({ answers: { start: () => (++n === 1 ? FAIL : { status: 200, json: { ok: true } }) } });
    const type = t.career.find("a/2023");
    await assert.rejects(t.career.runStart(type, { team: 3, slot: null, from: 1 }));
    await t.career.retryStart();
    assert.strictEqual(t.requests.filter((r) => r.route === "start").length, 2);
    assert.deepStrictEqual(t.ui.notices[t.ui.notices.length - 1], null, "the notice is cleared");
    assert.deepStrictEqual(t.sent, ["ContinueGame"], "then the career loads");
    assert.deepStrictEqual(t.getPending(), { career: null, team: null, slot: null, stage: null });
});

test("Resume the stage continues from the stage the bridge holds", async () => {
    let n = 0;
    const t = load({ answers: { start: () => (++n === 1 ? FAIL : { status: 200, json: { ok: true } }) } });
    const type = t.career.find("a/2023");
    await assert.rejects(t.career.runStart(type, { team: 3, slot: null, from: 1 }));
    await t.career.resumeStage();
    assert.strictEqual(t.requests.filter((r) => r.route === "start").length, 2);
    assert.deepStrictEqual(t.sent, ["ContinueGame"]);
    const body = t.requests.filter((r) => r.route === "start")[1].body;
    assert.deepStrictEqual(body, { career: "a/2023", slot: null });
});

test("Remove asks the launcher to discard the stock slot, which backs it up, and says what it did", async () => {
    const t = load({ answers: { start: FAIL } });
    const type = t.career.find("a/2023");
    await assert.rejects(t.career.runStart(type, { team: 3, slot: "save1", from: 1 }));
    const r = await t.career.discardStock();
    assert.deepStrictEqual(r, { ok: true, slot: "save1", backup: "/b/1-save1.sav" });
    const d = t.requests.find((q) => q.route === "discard");
    assert.deepStrictEqual(d.body, { slot: "save1" });
    assert.strictEqual(t.getPending().career, null, "the saved stage is cleared once the slot is gone");
    assert.match(t.lines.join("\n"), /removed the stock save save1 after a backup at \/b\/1-save1.sav/);
});

test("a failed removal throws and leaves the saved stage so the player can still retry", async () => {
    const t = load({ answers: { start: FAIL, discard: { status: 500, json: { ok: false, error: "no save save1" } } } });
    const type = t.career.find("a/2023");
    await assert.rejects(t.career.runStart(type, { team: 3, slot: "save1", from: 1 }));
    await assert.rejects(t.career.discardStock(), /no save save1/);
    assert.strictEqual(t.getPending().stage, "start");
});

test("a failure in another step still uses the blocking overlay, unchanged", async () => {
    const t = load();
    t.career.setCalls({ quitToMenu: () => Promise.reject(new Error("menu never came back")) });
    const type = t.career.find("a/2023");
    await assert.rejects(t.career.runStart(type, { team: 3, slot: null }), /menu never came back/);
    assert.strictEqual(t.ui.notices.length, 0);
    assert.ok(t.ui.overlays.some((o) => o && o.error === "menu never came back"));
});
