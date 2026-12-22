import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import test from "node:test";
import vm from "node:vm";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const dir = path.join(here, "../ui/swofty/addons/swofty.f1m-multiplayer/mp");
const source = fs.readFileSync(path.join(dir, "waiting.js"), "utf8");
const css = fs.readFileSync(path.join(dir, "waiting.css"), "utf8");
const plain = (x) => JSON.parse(JSON.stringify(x));

function world() {
    const w = { time: 0, timers: [], moved: [], listeners: [], factory: null };
    w.globals = {
        define: (_deps, f) => { w.factory = f; },
        Promise,
        Date: { now: () => w.time },
        setTimeout: (fn, ms) => { const t = { fn, at: w.time + ms }; w.timers.push(t); return t; },
        clearTimeout: (t) => { w.timers = w.timers.filter((x) => x !== t); },
        window: {
            addEventListener: (name, fn) => w.listeners.push([name, fn]),
            removeEventListener: (name, fn) => { w.listeners = w.listeners.filter((l) => l[0] !== name || l[1] !== fn); },
        },
    };
    w.pass = (ms) => {
        const end = w.time + ms;
        for (;;) {
            const next = w.timers.filter((t) => t.at <= end).sort((a, b) => a.at - b.at)[0];
            if (!next)
                break;
            w.time = next.at;
            w.timers = w.timers.filter((t) => t !== next);
            next.fn();
        }
        w.time = end;
    };
    const part = (name) => Object.assign(() => null, { part: name });
    w.kit = {
        h: (type, props, ...kids) => ({ type, props: props || {}, kids: kids.flat(9).filter((k) => k !== null && k !== undefined && k !== false) }),
        cls: (...a) => a.filter(Boolean).join(" "),
        names: (all) => { const n = all.length > 3 ? [...all.slice(0, 2), all.length - 2 + " more"] : all; return n.length < 2 ? n.join("") : n.slice(0, -1).join(", ") + " and " + n.at(-1); },
        use: () => { w.kitUsers = (w.kitUsers || 0) + 1; return () => { w.kitUsers -= 1; }; },
    };
    for (const name of ["Title", "Text", "Row", "PlayerName", "Rule", "Button"])
        w.kit[name] = part(name);
    w.motion = { enter: (el, kind) => w.moved.push(kind), stop: () => {}, reduced: () => !!w.reduced };
    vm.runInNewContext(source, w.globals);
    w.lane = w.factory(w.kit, w.motion);
    return w;
}

const { model } = world().lane;

const JO = { id: "h", name: "Jo", team: 1, host: true, connected: true };
const ARI = { id: "a", name: "Ari", team: 2, connected: true };
const BO = { id: "b", name: "Bo", team: 3, connected: true };
const RACE = { session: null, gate: null };

function state(me, live, extra) {
    return Object.assign({ room: { code: "ABC" }, link: { state: "live" }, live: Object.assign({ me, members: [JO, ARI, BO], race: RACE }, live) }, extra);
}

function gate(waiting, extra) {
    return { race: { session: null, gate: Object.assign({ session: { session_type: 1 }, waiting_for: waiting, parts: [], ready: true, can_start_without: [] }, extra) } };
}

const AT = { view: "RaceWeekend", screen: "PreSession", stage: 1, order: null, kept: false, silent: false, up: true };
const see = (s, ctx) => plain(model.view(s, Object.assign({}, AT, ctx)));
const words = (v) => [v.title, v.reason, v.next, v.help].join(" ");
const row = (v, id) => v.players.find((p) => p.id === id).text;

test("nothing is shown without a room, on the race screen, or when the host is alone", () => {
    assert.equal(see(null), null);
    assert.equal(see({ room: null, live: null }), null);
    assert.equal(see(state("h", {}), { screen: "Race" }), null);
    assert.equal(see(state("h", {}), { view: "Frontend" }), null);
    assert.equal(see(state("h", { members: [JO, { ...ARI, connected: false }] })), null);
    assert.equal(model.button(state("h", { members: [JO] }), AT), null);
});

test("before the start: the host is told they start it, the guest that the host has not started", () => {
    const host = see(state("h", {}));
    assert.equal(host.title, "You start Practice 1");
    assert.match(host.reason, /waits until Ari and Bo are ready/);
    assert.match(host.next, /press the start button/);
    const guest = see(state("a", {}));
    assert.equal(guest.title, "Set up for Practice 1");
    assert.equal(guest.reason, "Jo hasn't started it yet.");
    assert.match(see(state("a", {}), { screen: "SessionOverview" }).next, /open your set-up/);
});

test("a guest who pressed start waits for the host and is told so, with help for a long wait", () => {
    const v = see(state("a", {}), { kept: true });
    assert.equal(v.title, "Waiting for Jo");
    assert.match(v.reason, /You're ready\. Jo hasn't started Practice 1/);
    assert.match(v.next, /starts by itself/);
    assert.match(v.help, /only they can start/);
    assert.equal(row(v, "a"), "Ready");
    assert.deepEqual(plain(model.button(state("a", {}), { ...AT, kept: true })), { label: "Ready", subLabel: "Waiting for Jo" });
});

test("a player whose readiness the room doesn't say has no state, and the room's answer is used when it comes", () => {
    assert.equal(row(see(state("h", {})), "a"), "");
    const told = state("h", { race: { session: null, gate: null, setup: { a: "ready", b: "working" } } });
    assert.equal(row(see(told), "a"), "Ready");
    assert.equal(row(see(told), "b"), "Setting up");
});

test("the host waits at the start: who, why, the countdown and going on without them", () => {
    const v = see(state("h", gate(["a"], { can_start_without: ["a"] })));
    assert.equal(v.title, "Waiting for Ari");
    assert.equal(v.reason, "", "the title and the row already say it");
    assert.equal(v.countdown, "them");
    assert.deepEqual(v.actions, [{ id: "without", ids: ["a"], label: "Start without Ari" }]);
    assert.equal(row(v, "a"), "Setting up");
    assert.equal(row(v, "b"), "Ready");
    assert.equal(v.fill, 2 / 3);
    assert.equal(v.players[0].id, "a", "who is waited for comes first");
});

test("missing parts are named, hold the start, and give no countdown", () => {
    const parts = [{ member: "a", car: 7, player_car: 2, part: "front_wing", why: "missing" }];
    const host = see(state("h", gate(["a"], { parts })));
    assert.match(host.reason, /Ari's set-up still needs: front wing on car 2\./);
    assert.equal(host.countdown, null);
    assert.deepEqual(host.actions, []);
    assert.match(host.next, /3 minutes after/);
    const own = see(state("a", gate(["a"], { parts, ready: false })), { kept: true });
    assert.match(own.next, /Your set-up still needs: front wing/);
});

test("the late guest is told it's their turn; a ready one can take it back and be ready again", () => {
    const late = see(state("a", gate(["a", "b"], { ready: false })));
    assert.equal(late.title, "Your turn");
    assert.match(late.reason, /Jo is ready to start Practice 1\. Bo is still setting up/);
    assert.deepEqual(late.actions, []);
    assert.equal(see(state("a", gate(["b"]))).actions[0].id, "unready");
    const back = see(state("a", gate(["a"], { ready: false })), { kept: true });
    assert.equal(back.actions[0].id, "ready", "the game already holds the press, so only the room can hear it again");
    const inside = see(state("a", gate(["a"], { ready: false })), { screen: "CarSetup" });
    assert.equal(inside.slim, true);
    assert.equal(inside.title, "Jo waits for you");
    assert.equal(see(state("a", gate(["b"])), { screen: "CarSetup" }), null);
});

test("a guest who comes in the middle of a session can go in; one behind is told how to catch up", () => {
    const running = state("a", { race: { session: { session_type: 1 }, gate: null } });
    assert.equal(see(running).title, "Practice 1 is running");
    assert.match(see(running).next, /join it now/);
    assert.equal(see(running, { kept: true }).title, "You're going into Practice 1");
    const later = state("a", { race: { session: { session_type: 5 }, gate: null } });
    const v = see(later);
    assert.equal(v.title, "Jo is in Qualifying 1");
    assert.match(v.reason, /past Practice 1, Practice 2, Practice 3/);
    assert.match(v.next, /Simulate them in your game/);
    assert.equal(see(running, { stage: 2 }).title, "Set up for Practice 2", "the host's last session says nothing about the next one");
    assert.equal(see(state("a", { race: { session: { session_type: 1 }, gate: null, in_session: false } })).title, "Set up for Practice 1");
});

test("a session is understood as the game's number, its short code or its name", () => {
    assert.equal(model.stageOf({ session_type: 9 }), 9);
    assert.equal(model.stageOf("P3"), 4);
    assert.equal(model.stageOf("Practice 1"), 1);
    assert.equal(model.stageOf("Race"), 9);
    assert.equal(model.stageOf("warm-up"), null);
    assert.equal(model.stageOf(null), null);
});

test("sprint stages are compared by the weekend's order, not by number", () => {
    const order = [0, 1, 17, 14, 15, 16, 13, 12, 5, 6, 7, 8, 9, 10];
    assert.ok(model.compare(order, 12, 5) < 0);
    assert.deepEqual(plain(model.between(order, 14, 5)), [14, 15, 16, 12]);
    assert.equal(model.compare(order, 4, 5), null);
});

test("a skipped session keeps the room's own words and adds no second instruction", () => {
    const v = see(state("a", { not_live: "the host is through with practice 1. Simulate it in your game to go on" }));
    assert.equal(v.title, "Jo is further on");
    assert.match(v.reason, /^The host is through with practice 1/);
    assert.equal(v.next, "");
    assert.match(see(state("h", {}), { screen: "SessionOptions" }).next, /skipped for everyone/);
    assert.match(see(state("a", {}), { screen: "SessionOptions" }).next, /If you simulate it, you miss it/);
});

test("a game that can't show live sessions is named before the start, with where the results come from", () => {
    const old = { ...ARI, live: { missing: [], capabilities: { game: "ok", "race.read": "ok", "race.control": "ok" } } };
    const v = see(state("h", { race: null, members: [JO, old, BO] }));
    assert.match(words(v), /Ari's game can't show live sessions.*Your game runs the weekend.*Steam version 1\.11\.0/);
    assert.match(see(state("a", { race: null, members: [JO, old, BO] })).reason, /^Your game can't/);
    const ok = { missing: [], capabilities: { "race.read": "ok", "race.control": "ok", "race.puppet": "ok" } };
    assert.equal(model.cannotRace({ live: ok }), false);
    assert.equal(model.cannotRace({ live: { missing: ["race.puppet"] } }), true);
    assert.equal(model.button(state("h", { members: [JO, old] }), AT), null);
    assert.match(see(state("a", { not_live: "your version of F1 Manager 2024 can't show live sessions yet" })).next, /results open by themselves/);
});

test("what the room link explains never opens the band, but a band that is up says it", () => {
    const old = { ...ARI, live: { missing: ["race.puppet"], capabilities: {} } };
    const told = [state("a", { host_left: true }), state("a", { paused: { member: "b", name: "Bo" } }), state("a", { not_live: "the host's game hasn't started" }),
        state("a", { not_live: "the host is through with practice 1. Simulate it" }), state("a", { members: [JO, old, BO] })];
    for (const s of told) {
        assert.equal(see(s, { up: false }), null);
        assert.ok(see(s));
        assert.equal(see(s, { view: "TeamManagement", screen: null }), null, "nothing in the hub");
    }
    const w = run(state("a", { host_left: true }));
    assert.equal(w.mounted.length, 0);
    w.set(state("a", {}));
    assert.equal(w.mounted.length, 1);
    w.set(state("a", { host_left: true }));
    assert.equal(w.mounted[0].props.view.title, "Jo left");
    w.stop();
});

test("while a session start is open it is shown, and a pause is named with it", () => {
    const p = { ...gate(["b"], { can_start_without: ["b"] }), paused: { member: "a", name: "Ari" } };
    const v = see(state("h", p), { up: false });
    assert.equal(v.kind, "gate");
    assert.match(v.reason, /Ari's game can't do something/);
    assert.equal(v.explains, true);
    assert.deepEqual(plain(v.actions.map((a) => a.label)), ["Start without Bo"]);
    const turn = see(state("b", p));
    assert.equal(turn.kind, "yourturn", "a guest still hears that the host waits for them");
    assert.equal(turn.explains, true);
    assert.match(see(state("a", p)).next, /press Play/);
});

test("the flag for the room link is up only while the drawn band explains one of its events", () => {
    const w = run(state("a", {}));
    const flag = w.lane.band;
    const heard = [];
    const undo = flag.watch((on) => heard.push(on));
    flag.watch(() => { throw new Error("someone else's fault"); });
    const { c } = w.draw();
    c.base = {};
    c.componentDidMount();
    assert.equal(flag.up, false, "a plain wait is not an explanation");
    const turn = () => { const before = c.props; c.props = w.mounted[0].props; c.componentDidUpdate(before); };
    w.set(state("a", { host_left: true }));
    turn();
    assert.equal(flag.up, true);
    assert.equal(c.render({ view: null }), null);
    assert.equal(flag.up, false, "a drawing fault gives the room link its voice back");
    turn();
    w.set(state("a", {}));
    turn();
    assert.equal(flag.up, false);
    w.set(state("a", { host_left: true }));
    turn();
    w.go("Race");
    assert.equal(flag.up, false, "the band is gone");
    c.componentDidMount();
    w.stop();
    assert.equal(flag.up, false);
    assert.deepEqual(heard, [true, false, true, false, true, false, true, false]);
    undo();
});

test("a silent launcher, a closed room and a blocked game are the room link's to say, so the band goes", () => {
    assert.equal(see(state("a", {}), { silent: true }), null);
    assert.equal(see(state("a", {}, { link: { state: "closed", why: "the host closed it" } })), null);
    assert.equal(see(state("a", { members: [JO, { ...ARI, blocked: "x" }, BO] })), null);
    assert.ok(see(state("a", {}, { link: { state: "connecting" } })), "a short reconnect doesn't blink the band");
});

test("a host who left and a paused room name the next step", () => {
    assert.match(words(see(state("a", { host_left: true }))), /Jo left.*goes on when they are back/);
    const p = { paused: { member: "a", name: "Ari", capability: "race.control" } };
    assert.deepEqual(plain(see(state("h", p)).actions), [], "without.js asks that");
    assert.match(see(state("a", p)).next, /press Play/);
});

test("from three players on the title counts them, since the rows name them", () => {
    const cy = { ...BO, id: "c", name: "Cy" };
    const v = see(state("h", { members: [JO, ARI, BO, cy], ...gate(["a", "b", "c"]) }));
    assert.equal(v.title, "Waiting for 3 players");
    assert.equal(see(state("h", gate(["a", "b"]))).title, "Waiting for Ari and Bo");
});

test("nobody is told that the room can go on without its host", () => {
    const v = see(state("a", { paused: { member: "h", name: "Jo", capability: "race.read" } }));
    assert.equal(v.title, "Waiting for Jo");
    assert.doesNotMatch(words(v), /without/);
    assert.match(v.next, /goes on when they are back/);
    assert.match(see(state("a", { paused: { member: "b", name: "Bo" } })).next, /Jo can go on without Bo/);
});

test("someone who only watches is never told to press, set up or simulate", () => {
    const members = [JO, { ...ARI, spectator: true }, BO];
    const running = (type) => ({ members, race: { session: { session_type: type }, gate: null } });
    for (const live of [{ members }, { members, ...gate(["b"]) }, running(1), running(5)])
        for (const screen of ["PreSession", "SessionOverview"]) {
            const v = see(state("a", live), { screen });
            assert.match(v.next, /^You're watching/);
            assert.doesNotMatch(words(v), /press|simulate|set up/i);
            assert.deepEqual(plain(v.actions), []);
        }
});

test("every wait says why, says what to do, and says what helps when it takes long", () => {
    const waits = [
        see(state("a", {}), { kept: true }), see(state("h", gate(["a"]))), see(state("a", gate(["b"]))), see(state("a", { host_left: true })),
        see(state("a", { not_live: "the host's game hasn't started" })), see(state("a", gate(["a"], { ready: false }))),
    ];
    for (const v of waits) {
        assert.ok(v.reason || /^Waiting for /.test(v.title), v.kind + " has a reason");
        assert.ok(v.next, v.kind + " has a next step");
        assert.ok(v.help, v.kind + " has help");
        assert.doesNotMatch(words(v), /undefined|null|versus|\.\./);
    }
});

test("the lights go on once: when the last player is ready or the held session begins, never for a dropped start", () => {
    const mark = (live) => model.startMark(state("a", live));
    const waits = mark(gate(["a"]));
    const clear = mark(gate([]));
    const runs = mark({ race: { session: { session_type: 1 }, gate: null } });
    assert.equal(model.lightsFor(waits, clear), 1);
    assert.equal(model.lightsFor(waits, runs), 1);
    assert.equal(model.lightsFor(clear, runs), null);
    assert.equal(model.lightsFor(waits, mark({})), null);
    assert.equal(model.lightsFor(null, clear), null, "not for a page that opens in the middle");
});

test("the start button gets our words only while there are some, and is the game's own again afterwards", () => {
    class Button { render(props) { return [props.label, props.subLabel]; } forceUpdate() { this.drawn = (this.drawn || 0) + 1; } }
    const own = Button.prototype.render;
    let texts = { subLabel: "Waiting for Ari" };
    const patch = model.patchButton({ _ContinueButton: Button }, () => { if (texts === "broken") throw new Error("x"); return texts; });
    const b = new Button();
    b.base = {};
    const props = { label: "Start", subLabel: "Bahrain" };
    assert.deepEqual(b.render(props), ["Start", "Waiting for Ari"]);
    assert.equal(props.subLabel, "Bahrain");
    texts = "broken";
    assert.deepEqual(b.render(props), ["Start", "Bahrain"]);
    texts = null;
    assert.deepEqual(b.render(props), ["Start", "Bahrain"]);
    patch.redraw();
    assert.equal(b.drawn, 1);
    patch.remove();
    assert.equal(Button.prototype.render, own);
    assert.equal(model.patchButton({}, () => null), null);
});

function run(first, opts) {
    const w = world();
    const o = Object.assign({ view: "RaceWeekend", screen: "PreSession" }, opts);
    w.reduced = o.reduced;
    let now = first;
    let watcher = null;
    let onScreen = null;
    w.mounted = [];
    w.sent = [];
    w.handles = 0;
    w.updates = 0;
    const handle = () => { w.handles += 1; return { remove() { w.handles -= 1; } }; };
    class Button { render(props) { return props; } forceUpdate() {} }
    w.Button = Button;
    w.stockRender = Button.prototype.render;
    const std = {
        preact: { Component: class { constructor(props) { this.props = props; } } },
        screen: { view: o.view, weekend: o.screen },
        gate: { kept: false, onStartPressed: (fn) => { w.pressed = fn; return handle(); } },
        events: { on: (_n, fn) => { onScreen = fn; return handle(); } },
        game: { data: { get: (_c, p) => (p === "currentStage" ? 1 : null), watch: handle }, require: (id) => Promise.resolve(/Navigation/.test(id) ? { onChange: { add: (fn) => { w.nav = fn; }, remove: (fn) => { if (w.nav === fn) w.nav = null; } } }
            : /Screens/.test(id) ? { ScreenID: { 0: "PreSession", 1: "Practice", 2: "Race" } } : { _ContinueButton: Button }) },
        ui: {
            mount: (place, type, props, options) => {
                const m = { place, type, props, options };
                w.mounted.push(m);
                return { update: (p) => { w.updates += 1; m.props = Object.assign({}, m.props, p); }, remove: () => { w.mounted = w.mounted.filter((x) => x !== m); } };
            },
        },
    };
    const store = { get: () => now, watch: (sel, fn) => { watcher = () => fn(sel(now)); return () => { watcher = null; }; }, gateLeft: () => 30 };
    const act = { ready: (a) => { w.sent.push(["ready", a]); return Promise.resolve(w.answer || { ok: true }); }, advance: (a) => { w.sent.push(["advance", a]); return Promise.resolve({ ok: true }); } };
    w.std = std;
    w.store = store;
    w.set = (s) => { now = s; if (watcher) watcher(); };
    w.go = (screen) => { std.screen.weekend = screen; onScreen(); };
    w.stop = w.lane.mount(std, store, act);
    w.watching = () => !!watcher;
    w.draw = () => {
        const m = w.mounted.find((x) => x.props.view);
        const c = new m.type(m.props);
        return { tree: c.render(m.props), c };
    };
    return w;
}

function find(tree, test_, out = []) {
    if (tree && tree.kids) {
        if (test_(tree))
            out.push(tree);
        tree.kids.forEach((k) => find(k, test_, out));
    }
    return out;
}

test("while nothing changes the band has no timer but the one for help, and is not drawn again", async () => {
    const w = run(state("a", {}));
    w.std.gate.kept = true;
    w.pressed();
    await Promise.resolve();
    assert.equal(w.mounted.length, 1);
    assert.equal(w.mounted[0].options.live, false, "the core doesn't redraw it on a clock");
    assert.equal(w.timers.length, 1);
    const before = w.updates;
    for (let i = 0; i < 50; i++)
        w.set(state("a", {}));
    assert.equal(w.updates, before);
    w.pass(59000);
    assert.equal(w.mounted[0].props.long, false);
    w.pass(2000);
    assert.equal(w.mounted[0].props.long, true);
    assert.equal(w.timers.length, 0, "after the help came nothing runs any more");
    w.pass(3600000);
    assert.equal(w.updates, before + 1);
    const { tree } = w.draw();
    assert.ok(find(tree, (n) => n.type.part === "Text" && /only they can start/.test(n.kids[0])).length);
    w.stop();
});

test("only the start lights have an animation of our own, and it ends", () => {
    assert.doesNotMatch(css, /infinite|transition|display: grid|var\([^)]*,/);
    assert.ok(css.split("\n").filter((l) => /border-radius/.test(l)).every((l) => l.startsWith(".f1m-lights-")), "only the lamps are round");
    const animated = css.split("\n").filter((l) => /animation/.test(l));
    assert.ok(animated.length && animated.every((l) => l.startsWith(".f1m-lights")));
});

test("the lights are taken away after 1.5 s, or at once by any key, and never catch the mouse", () => {
    const w = run(state("a", gate(["a"])));
    w.set(state("a", gate([])));
    const lights = () => w.mounted.filter((m) => m.props.stage);
    assert.equal(lights().length, 1);
    assert.equal(lights()[0].props.stage, 1);
    assert.equal(w.mounted.length, 1, "no waiting text under the lights");
    w.set(state("a", gate(["b"])));
    assert.equal(lights().length, 0, "somebody is not ready after all");
    assert.equal(w.mounted[0].props.view.title, "Waiting for Bo");
    w.set(state("a", gate([])));
    assert.equal(w.mounted.length, 1);
    w.pass(1500);
    assert.equal(lights().length, 0);
    assert.equal(w.listeners.length, 0);
    w.set(state("a", gate(["b"])));
    w.set(state("a", gate([])));
    w.listeners.find((l) => l[0] === "keydown")[1]();
    assert.equal(lights().length, 0);
    assert.match(css, /\.f1m-lights \{[^}]*pointer-events: none/);
    w.stop();
});

test("a launcher that misses a single answer keeps the band, one that stays silent takes it away", () => {
    const quiet = state("a", {}, { error: "The launcher isn't answering. Keep it open while you play in a room." });
    const w = run(state("a", {}));
    const title = () => w.mounted[0].props.view.title;
    w.set(quiet);
    w.pass(3000);
    w.set(state("a", {}));
    w.pass(10000);
    assert.equal(title(), "Set up for Practice 1");
    w.set(quiet);
    w.pass(6000);
    assert.equal(w.mounted.length, 0);
    w.set(state("a", {}));
    assert.equal(title(), "Set up for Practice 1");
    w.stop();
});

test("buttons send the room's action, and a refusal is shown", async () => {
    const w = run(state("h", gate(["a"], { can_start_without: ["a"] })));
    const press = (n) => find(w.draw().tree, (x) => x.type.part === "Button")[n].props.onSelect();
    press(0);
    assert.deepEqual(plain(w.sent), [["advance", { without: ["a"] }]]);
    await new Promise((r) => setTimeout(r, 0));
    w.set(state("a", gate(["b"])));
    w.answer = { ok: false, reason: "the room is not connected" };
    press(0);
    assert.deepEqual(plain(w.sent[1]), ["ready", { ready: false }]);
    await new Promise((r) => setTimeout(r, 0));
    assert.equal(w.mounted[0].props.error, "The room is not connected.");
    w.stop();
});

test("leaving takes everything away: the band, the lights, timers, listeners and the button patch", async () => {
    const w = run(state("a", gate(["a"])));
    await new Promise((r) => setTimeout(r, 0));
    assert.notEqual(w.Button.prototype.render, w.stockRender);
    w.set(state("a", gate([])));
    w.stop();
    assert.equal(w.mounted.length, 0);
    assert.equal(w.timers.length, 0);
    assert.equal(w.listeners.length, 0);
    assert.equal(w.handles, 0);
    assert.equal(w.kitUsers, 0);
    assert.equal(w.watching(), false);
    assert.equal(w.Button.prototype.render, w.stockRender);
    w.stop();
    assert.equal(w.kitUsers, 0);
});

test("the band is gone on the race screen and in a view without a place for it", () => {
    const w = run(state("a", {}));
    assert.equal(w.mounted.length, 1);
    w.go("Practice");
    assert.equal(w.mounted.length, 0);
    assert.equal(w.timers.length, 0);
    w.go("PreSession");
    assert.equal(w.mounted.length, 1);
    w.stop();
    const menu = run(state("a", {}), { view: "Frontend" });
    assert.equal(menu.handles + menu.mounted.length + (menu.kitUsers || 0), 0);
    menu.stop();
});

test("nothing of the band is left once the session runs, whatever the room says", async () => {
    const running = { race: { session: { session_type: 1 }, gate: null } };
    const bad = [running, { ...running, host_left: true }, { ...running, not_live: "the session stands still" }, { ...running, paused: { member: "b", name: "Bo" } },
        { ...running, members: [{ ...JO }, { ...ARI, blocked: "x" }, BO] }];
    for (const live of bad) {
        for (const screen of ["Race", "Practice", "CarSetup", "PitOptions", "StrategyViewEditor", "DataView", "Replay", "SessionOverviewCircuitInfo", "RaceIntroLightsOut"]) {
            for (const more of [{}, { silent: true }])
                assert.equal(see(state("a", live), { screen, ...more }), null, screen);
        }
        assert.equal(see(state("a", live), { raceView: true }), null);
    }
    const w = run(state("a", {}));
    await new Promise((r) => setTimeout(r, 0));
    assert.equal(w.mounted.length, 1);
    w.nav({ screenID: 1 });
    assert.equal(w.mounted.length, 0, "gone with the game's own screen change, before the core notices it");
    w.nav({ screenID: 0 });
    assert.equal(w.mounted.length, 1);
    w.stop();
    assert.equal(w.nav, null);
});

test("a full room keeps the band short: the waited for are listed, the rest is a number", () => {
    const many = Array.from({ length: 10 }, (_, i) => ({ id: "p" + i, name: "Player " + i, team: i + 1, host: i === 0, connected: true }));
    const w = run(state("p0", Object.assign({ members: many }, gate(["p8", "p9"]))));
    const { tree } = w.draw();
    const rows = find(tree, (n) => n.type.part === "Row");
    assert.equal(rows.length, 5);
    assert.deepEqual(rows.slice(0, 2).map((r) => r.props.title.props.name), ["Player 8", "Player 9"]);
    assert.ok(find(tree, (n) => n.kids[0] === "and 5 more").length);
    const [title] = find(tree, (n) => n.type.part === "Title");
    assert.equal(typeof title.kids[0], "string");
    assert.ok(title.props.width >= 30 && title.props.width <= 100, "the title knows what the players leave it");
    assert.equal(model.names(many.slice(0, 5)), "Player 0, Player 1 and 3 more");
    w.stop();
});
