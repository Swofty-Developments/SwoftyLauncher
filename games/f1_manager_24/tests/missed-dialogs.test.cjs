"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");

const CORE = path.join(__dirname, "../core");
const QUESTION = ["RaceSim", "TeamComms", "7"];

function load(file, lookup) {
    const api = {};
    new Function("define", "setInterval", "clearInterval", "Date", fs.readFileSync(path.join(CORE, file), "utf8"))(
        (deps, factory) => factory(...deps.map((d) => (d === "exports" ? api : d === "require" ? null : lookup[d]))),
        lookup.setInterval, lookup.clearInterval, lookup.Date);
    return api;
}

// The game's race weekend as far as it matters here: one screen at a time, the race screen the only listener, and a
// pause that a red flag or a question sets and only its answer clears.
function weekend(opts) {
    const o = Object.assign({ relay: true, reports: true, broken: false }, opts);
    let now = 0;
    let timer = null;
    let id = 0;
    const handlers = new Map();
    const engine = {
        trigger(name, ...args) {
            sent.push([name, ...args]);
            for (const h of (handlers.get(name) || []).slice())
                h(...args);
        },
    };
    const sent = [];
    const reported = [];
    const lines = [];
    const g = { screen: null, dialog: false, question: null, redFlag: false, count: 0, open: new Map(), saved: null };
    const add = (name, fn) => handlers.set(name, (handlers.get(name) || []).concat(fn));
    const off = (name, fn) => handlers.set(name, (handlers.get(name) || []).filter((h) => h !== fn));
    const Engine = { addListener: add, removeListener: off, triggerListener: (n, ...a) => engine.trigger(n, ...a), sendEvent: (n, ...a) => engine.trigger(n, ...a) };
    add("HideRedFlagDialog", () => { g.redFlag = false; });
    // The game's count of open questions: one for each car, a yes ends them all and a no ends one.
    add("CommsResponse", (car, yes) => { g.open.delete(car); g.count = yes ? 0 : g.count - 1; });

    const onRedFlag = () => { g.dialog = !o.broken; };
    const onRadio = (context, paused) => { g.question = !o.broken && paused ? g.open.get(2) || g.open.get(1) || null : null; };
    const goTo = (screen) => {
        if (g.screen === "Race" || g.screen === "Practice") {
            off("ShowRedFlagModal", onRedFlag);
            off("ShowTeamComms", onRadio);
            g.saved = g.question;
            g.dialog = false;
            g.question = null;
        }
        g.screen = screen;
        if (screen === "Race" || screen === "Practice") {
            add("ShowRedFlagModal", onRedFlag);
            add("ShowTeamComms", onRadio);
            g.question = g.saved;
        }
    };
    g.redFlag = !!o.openRedFlag;
    goTo("Race");

    global.window = { engine };
    global.document = {
        querySelector: (s) => (s === ".RaceView_root" ? g.screen === "Race" || g.screen === "Practice" : s === ".PitOptionsRedFlagModal_content" ? g.dialog : g.question) ? {} : null,
    };
    const log = { core: { info: (m) => lines.push(m), warn: (m) => lines.push(m), error: (m, e) => { throw e; } } };
    const shared = {
        "./log": log, "../lib/log": log, Date: { now: () => now },
        setInterval: (fn) => { timer = { fn, id: ++id }; return id; },
        clearInterval: (which) => { if (timer && timer.id === which) timer = null; },
    };
    shared["../lib/trigger"] = load("lib/trigger.js", shared);
    const missed = load("std/missed.js", shared);
    const bus = new Map();
    let connection = null;
    const native = {
        reports: () => o.reports, available: () => true, onConnection: (fn) => { connection = fn; },
        report: (method, args) => { reported.push([method, args]); return Promise.resolve({ status: "ok", result: { red_flag: g.redFlag } }); },
    };
    const data = { get: (c, p, f) => (o.gone ? f : 0), getMany: () => ({ commReceiverCarID: o.car === undefined ? 2 : o.car, dilemma: 3 }) };
    const heard = [];
    add("ShowTeamComms", () => { if (!missed.showing()) heard.push("radio"); });
    if (o.relay)
        missed.install({ engine: Engine, native, data, bus: { on: (n, f) => bus.set(n, f) }, screen: () => g.screen, cars: () => (g.screen === "Race" || !o.lateCars ? [1, 2] : []) });
    return {
        g, sent, reported, lines, goTo, heard,
        connection: (available) => connection({ available }),
        stage: (stage) => bus.get("stage")({ stage }),
        redFlag() { g.redFlag = true; engine.trigger("ShowRedFlagModal"); },
        ask(car, paused = true) { if (paused) { g.open.set(car, { car }); g.count += o.car === -1 ? 2 : 1; } engine.trigger("ShowTeamComms", QUESTION, paused); },
        pressContinue() { g.dialog = false; Engine.sendEvent("HideRedFlagDialog"); },
        answer(car, yes = true) { Engine.sendEvent("CommsResponse", car, yes, 3); g.question = null; },
        wait(ms) { for (let t = 0; t < ms; t += 250) { now += 250; if (timer) timer.fn(); } },
        looking: () => timer !== null,
        count: (name) => sent.filter((s) => s[0] === name).length,
    };
}

for (const screen of ["PitOptions", "StrategySelection", "StrategyEditor"]) {
    test("a red flag behind " + screen + " leaves the race standing without the relay, and is shown with it", () => {
        const plain = weekend({ relay: false });
        plain.goTo(screen);
        plain.redFlag();
        plain.goTo("Race");
        plain.wait(60000);
        assert.equal(plain.g.dialog, false);
        assert.equal(plain.g.redFlag, true);

        const t = weekend();
        t.goTo(screen);
        t.redFlag();
        t.wait(60000);
        assert.equal(t.count("ShowRedFlagModal"), 1);
        assert.equal(t.count("HideRedFlagDialog"), 0);
        t.goTo("Race");
        t.wait(500);
        assert.equal(t.g.dialog, true);
        t.wait(60000);
        assert.equal(t.count("ShowRedFlagModal"), 2);
        assert.equal(t.g.redFlag, true);
        t.pressContinue();
        assert.equal(t.g.redFlag, false);
        assert.equal(t.looking(), false);
        assert.equal(t.count("HideRedFlagDialog"), 1);
    });
}

test("a red flag the race screen shows itself is left alone", () => {
    const t = weekend();
    t.redFlag();
    t.wait(30000);
    t.pressContinue();
    t.wait(30000);
    assert.equal(t.count("ShowRedFlagModal"), 1);
    assert.equal(t.count("HideRedFlagDialog"), 1);
});

test("a dialog that was up when the race screen went is shown again", () => {
    const t = weekend();
    t.redFlag();
    t.goTo("PitOptions");
    t.wait(5000);
    t.goTo("Race");
    t.wait(500);
    assert.equal(t.g.dialog, true);
});

test("a dialog that never shows is answered once, 3 seconds after the race screen is back", () => {
    const t = weekend({ broken: true });
    t.goTo("PitOptions");
    t.redFlag();
    t.wait(10000);
    t.goTo("Race");
    t.wait(3000);
    assert.equal(t.count("HideRedFlagDialog"), 0);
    t.wait(500);
    assert.equal(t.count("HideRedFlagDialog"), 1);
    assert.equal(t.g.redFlag, false);
    t.wait(30000);
    assert.equal(t.count("HideRedFlagDialog"), 1);
    assert.equal(t.count("ShowRedFlagModal"), 2);
});

test("leaving the race screen starts the 3 seconds again", () => {
    const t = weekend({ broken: true });
    t.goTo("PitOptions");
    t.redFlag();
    t.goTo("Race");
    t.wait(2000);
    t.goTo("PitOptions");
    t.wait(5000);
    t.goTo("Race");
    t.wait(2000);
    assert.equal(t.count("HideRedFlagDialog"), 0);
});

test("without a red flag its button is never pressed", () => {
    const t = weekend();
    t.goTo("PitOptions");
    t.wait(10000);
    t.goTo("Race");
    t.wait(10000);
    assert.equal(t.count("HideRedFlagDialog"), 0);
    assert.equal(t.looking(), false);
});

test("a second red flag of the session is kept too, and a new session forgets the last one", () => {
    const t = weekend();
    for (let i = 0; i < 2; i++) {
        t.goTo("PitOptions");
        t.redFlag();
        t.goTo("Race");
        t.wait(500);
        assert.equal(t.g.dialog, true);
        t.pressContinue();
    }
    t.goTo("PitOptions");
    t.stage(5);
    t.redFlag();
    t.stage(null);
    t.stage(5);
    t.wait(1000);
    assert.equal(t.looking(), true);
    t.stage(6);
    t.goTo("Race");
    t.wait(10000);
    assert.equal(t.g.dialog, false);
    assert.equal(t.count("HideRedFlagDialog"), 2);
});

test("a radio question behind another screen is lost without the relay, and is asked once with it", () => {
    const plain = weekend({ relay: false });
    plain.goTo("PitOptions");
    plain.ask(2);
    plain.goTo("Race");
    plain.wait(60000);
    assert.equal(plain.g.question, null);
    assert.equal(plain.g.open.size, 1);

    const t = weekend();
    t.goTo("PitOptions");
    t.ask(2);
    t.wait(5000);
    t.goTo("Race");
    t.wait(500);
    assert.ok(t.g.question);
    assert.deepEqual(t.heard, ["radio"]);
    t.wait(30000);
    assert.equal(t.count("ShowTeamComms"), 2);
    t.answer(2);
    t.wait(30000);
    assert.equal(t.g.open.size, 0);
    assert.equal(t.count("ShowTeamComms"), 2);
    assert.equal(t.count("CommsResponse"), 1);
});

test("two questions are asked one after the other", () => {
    const t = weekend();
    t.goTo("StrategyEditor");
    t.ask(2);
    t.ask(2);
    t.goTo("Race");
    t.wait(5000);
    assert.equal(t.count("ShowTeamComms"), 3);
    t.answer(2, false);
    t.g.open.set(2, { car: 2 });
    t.wait(1000);
    assert.equal(t.count("ShowTeamComms"), 4);
    assert.ok(t.g.question);
    t.answer(2, false);
    t.wait(1000);
    assert.equal(t.g.count, 0);
    assert.equal(t.looking(), false);
});

test("a question that never shows is answered no, once and for its own car", () => {
    const t = weekend({ broken: true });
    t.goTo("PitOptions");
    t.ask(2);
    t.goTo("Race");
    t.wait(30000);
    assert.deepEqual(t.sent.filter((s) => s[0] === "CommsResponse"), [["CommsResponse", 2, false, 3]]);
    assert.equal(t.looking(), false);
});

test("a question an addon answered and a plain message are not asked again", () => {
    const t = weekend();
    t.goTo("PitOptions");
    t.ask(2);
    t.answer(2);
    t.ask(2, false);
    t.goTo("Race");
    t.wait(10000);
    assert.equal(t.count("ShowTeamComms"), 2);
    assert.equal(t.looking(), false);
});

test("it reports itself on every connection, and is off without an addon that has race.control", () => {
    const t = weekend();
    t.connection(true);
    assert.deepEqual(t.reported, [["missed_dialogs", { on: true }], ["missed_dialogs", { on: true }]]);

    const off = weekend({ reports: false });
    off.goTo("PitOptions");
    off.redFlag();
    off.goTo("Race");
    off.wait(10000);
    assert.deepEqual(off.reported, []);
    assert.equal(off.count("ShowRedFlagModal"), 1);
    assert.equal(off.count("HideRedFlagDialog"), 0);
});

test("a broken connection to the native core doesn't stop it", () => {
    const t = weekend();
    t.goTo("PitOptions");
    t.connection(false);
    t.redFlag();
    t.goTo("Race");
    t.wait(500);
    assert.equal(t.g.dialog, true);
    assert.equal(t.reported.length, 1);
});

test("a page that loads while a red flag is open shows its dialog", async () => {
    const t = weekend({ openRedFlag: true });
    await null;
    t.stage(5);
    t.wait(500);
    assert.equal(t.g.dialog, true);
    assert.equal(t.count("ShowRedFlagModal"), 1);
    t.pressContinue();
    assert.equal(t.g.redFlag, false);
    assert.equal(t.looking(), false);
});

test("a page that loads without one shows nothing, and a later connection doesn't bring an answered one back", async () => {
    const t = weekend();
    await null;
    t.wait(5000);
    assert.equal(t.count("ShowRedFlagModal"), 0);
    t.redFlag();
    t.pressContinue();
    t.g.redFlag = true;
    t.connection(true);
    await null;
    t.wait(10000);
    assert.equal(t.count("ShowRedFlagModal"), 1);
    assert.equal(t.count("HideRedFlagDialog"), 1);
});

test("a yes ends every kept question", () => {
    const t = weekend();
    t.goTo("PitOptions");
    t.ask(2);
    t.ask(2);
    t.goTo("Race");
    t.wait(5000);
    t.answer(2, true);
    t.wait(30000);
    assert.equal(t.g.count, 0);
    assert.equal(t.count("ShowTeamComms"), 3);
    assert.equal(t.looking(), false);
});

test("every question that can't be asked is answered no, so the game has none open", () => {
    for (const [opts, questions, answers] of [
        [{ broken: true }, 2, 2], [{ gone: true }, 2, 2], [{ broken: true, car: -1 }, 1, 2], [{ gone: true, car: -1 }, 1, 2],
        [{ broken: true, car: -1, lateCars: true }, 1, 2],
    ]) {
        const t = weekend(opts);
        t.goTo("PitOptions");
        for (let i = 0; i < questions; i++)
            t.ask(2);
        t.goTo("Race");
        t.wait(30000);
        assert.equal(t.count("CommsResponse"), answers, JSON.stringify(opts));
        assert.equal(t.g.count, 0, JSON.stringify(opts));
        assert.equal(t.looking(), false);
    }
});

test("a question for both cars that an addon answered for one is not asked again for both", () => {
    const t = weekend({ car: -1 });
    t.goTo("PitOptions");
    t.ask(2);
    t.answer(1, false);
    t.goTo("Race");
    t.wait(10000);
    assert.equal(t.count("ShowTeamComms"), 1);
    assert.equal(t.g.count, 0);
});

test("the practice screen is a race screen too", () => {
    const t = weekend();
    t.goTo("PitOptions");
    t.redFlag();
    t.goTo("Practice");
    t.wait(500);
    assert.equal(t.g.dialog, true);
});
