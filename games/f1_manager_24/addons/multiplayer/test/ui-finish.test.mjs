import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import test from "node:test";
import vm from "node:vm";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, "../ui/swofty/addons/swofty.f1m-multiplayer");
const source = fs.readFileSync(path.join(root, "mp/finish.js"), "utf8");
const plain = (v) => JSON.parse(JSON.stringify(v));
const tick = () => new Promise((r) => setImmediate(r));

const h = (type, props, ...children) => ({ type, props: { ...(props || {}), children } });
const part = (name) => Object.assign((p) => h("div", { kit: name }, p.over, p.name, p.label, p.text, p.children), { kit: name });
const text = (node) => {
    if (node === null || node === undefined || typeof node === "boolean") return "";
    if (Array.isArray(node)) return node.map(text).filter(Boolean).join(" ");
    if (typeof node !== "object") return String(node);
    if (typeof node.type === "function") return node.type.prototype?.render ? text(new node.type(node.props).render(node.props)) : text(node.type(node.props));
    return text(node.props.children);
};
const find = (node, want) => {
    if (Array.isArray(node)) return node.map((n) => find(n, want)).find(Boolean) || null;
    if (!node || typeof node !== "object") return null;
    return want(node) ? node : find(node.props.children, want);
};

function setup(globals = {}) {
    const motion = [];
    const kit = {
        h, uses: 0, cls: (...a) => a.filter(Boolean).join(" "), teamVar: (t) => `var(--team${t})`,
        teamColour: (t) => ({ fill: `#00000${t}`, text: "#fff", ink: "#000" }),
        use() { kit.uses++; return () => { kit.uses--; }; },
    };
    for (const n of ["Title", "Text", "State", "PlayerName", "Button", "Icon"]) kit[n] = part(n);
    const Motion = {
        enter: (el, kind, o) => motion.push(["enter", kind, o]), stop: () => motion.push(["stop"]),
        count: (el, to) => motion.push(["count", to]), leave: () => Promise.resolve(true),
    };
    const Native = { create: (std) => {
        const undo = [];
        let gone = false;
        return {
            dialogOpen: () => !!std.dialog,
            wrap: (id, name, spec) => {
                std.game.require(id).then((m) => {
                    if (gone) return;
                    const proto = m[name].prototype, stock = proto.render;
                    proto.render = function (props, state) {
                        const vnode = stock.call(this, props, state);
                        return spec.when(props) ? spec.render(vnode, { props, state, h }) : vnode;
                    };
                    undo.push(() => { proto.render = stock; });
                });
                return { redraw() { std.redraws = (std.redraws || 0) + 1; } };
            },
            remove: () => { gone = true; undo.forEach((f) => f()); },
        };
    } };
    let factory;
    vm.runInNewContext(source, { define: (_d, f) => { factory = f; }, Promise, setTimeout, clearTimeout, ...globals });
    return { mod: factory(kit, Motion, Native), kit, motion };
}

const { model } = setup().mod;
const people = [
    { id: "h", name: "Alex", team: 1, host: true, connected: true },
    { id: "g", name: "Sam", team: 2, connected: true },
    { id: "k", name: "Kim", team: 3, connected: true },
];
const room = (me, extra = {}, members = people) => ({ room: { code: "X" }, live: { me, members, ...extra } });
const car = (driverId, teamId, order, more = {}) => ({ driverId, teamId, order, code: "D" + driverId, driver: "Driver" + driverId, start: null, lap: 80 + order, laps: 50, points: 0, out: null, part: 0, eliminated: null, ...more });

test("lap times round to the millisecond and carry into the minute", () => {
    assert.equal(model.lapText(81.234), "1:21.234");
    assert.equal(model.lapText(59.9996), "1:00.000");
    assert.equal(model.lapText(0), "No time");
    assert.equal(model.lapText(null), "No time");
});

test("places come from the order, whether the game counts from 0 or 1", () => {
    for (const base of [0, 1]) {
        const p = model.placed([car(7, 1, base + 1, { start: base }), car(8, 2, base, { start: base + 1 })]);
        assert.deepEqual(plain(p.map((c) => [c.driverId, c.place, c.change])), [[8, 1, 1], [7, 2, -1]]);
    }
    assert.equal(model.placed([car(1, 1, 0, { start: 5 })])[0].change, null, "a start list without its first place says nothing");
});

test("race: points decide, then the better finish, and a retired car has no change", () => {
    const r = model.result("race", [
        car(1, 1, 1, { points: 18, start: 3 }), car(2, 1, 4, { points: 0, out: "retired", start: 1 }),
        car(3, 2, 2, { points: 10, start: 2 }), car(4, 2, 3, { points: 8, start: 4 }), car(5, 9, 0, { points: 25, start: 0 }),
    ], room("g"));
    assert.deepEqual(plain(r.players.map((p) => [p.name, p.rank, p.points, p.best])), [["Alex", 1, 18, 2], ["Sam", 2, 18, 3]]);
    assert.equal(r.level, true);
    assert.equal(r.players[0].cars[1].change, null);
    assert.equal(model.outText(r.players[0].cars[1]), "Retired, lap 50");
    assert.deepEqual(plain(r.absent), [{ id: "k", name: "Kim", why: "no car in this race" }]);
});

test("race: two players whose cars all retired share the rank", () => {
    const r = model.result("race", [car(1, 1, 0, { out: "retired" }), car(2, 2, 1, { out: "disqualified" })], room("h"));
    assert.deepEqual(plain(r.players.map((p) => p.rank)), [1, 1]);
    assert.equal(r.level, false);
});

test("practice and qualifying: the best placed lap leads, no time comes last and unranked, gaps stay within one part", () => {
    const r = model.result("qualifying", [
        car(1, 1, 0, { lap: null, part: 2 }), car(2, 2, 1, { lap: 80, part: 2 }), car(3, 2, 2, { lap: 79.5, part: 1, eliminated: 1 }), car(4, 3, 3, { lap: 80.25, part: 2 }),
    ], room("h"));
    assert.deepEqual(plain(r.players.map((p) => [p.name, p.rank])), [["Sam", 1], ["Kim", 2], ["Alex", null]]);
    assert.equal(r.players[0].cars[1].gap, null);
    assert.equal(r.players[1].cars[0].gap, 0.25);
});

test("a spectator is named and not ranked", () => {
    const r = model.result("race", [car(1, 1, 0)], room("h", {}, [people[0], { id: "s", name: "Lou", team: 1, spectator: true }]));
    assert.deepEqual(plain(r.absent), [{ id: "s", name: "Lou", why: "spectating" }]);
});

test("a guest's result is final only with the host's order for that very stage", () => {
    const g = room("g");
    assert.equal(model.verdict(room("h"), 9, null), "final");
    assert.equal(model.verdict(g, 9, null), "waiting");
    let o = model.follow(null, { state: "showing", quiet: true }, 9);
    assert.equal(model.verdict(g, 9, o), "paused");
    o = model.follow(o, { state: "finished" }, 9);
    assert.equal(model.verdict(g, 9, o), "waiting", "the last picture is not the order");
    assert.equal(model.verdict(g, 9, model.follow(o, { state: "failed" }, 9)), "missing");
    o = model.follow(o, { state: "ended" }, 9);
    assert.equal(model.verdict(g, 9, o), "final");
    assert.equal(model.verdict(g, 9, model.follow(o, { state: "dropped" }, 9)), "final");
    assert.equal(model.verdict(g, 7, o), "waiting");
    assert.equal(model.verdict(g, null, { final: null }), "waiting");
    assert.equal(model.verdict(room("g", { final: { stage: 9, state: "none" } }), 9, o), "missing", "the room's word goes first");
});

test("on the track: the host who pauses after the flag is told who waits, a guest why there is no order", () => {
    const s = { kind: "race", state: "chequered", paused: true };
    assert.match(model.trackLine(room("h"), s, 9, null).text, /Sam and Kim wait for the final order/);
    assert.equal(model.trackLine(room("h"), { ...s, paused: false }, 9, null), null);
    assert.match(model.trackLine(room("g"), s, 9, { quiet: true }).text, /host's game stands still/);
    assert.match(model.trackLine(room("g"), { ...s, state: "finished" }, 9, {}).text, /Waiting for the host's final order/);
    assert.equal(model.trackLine(room("g"), { ...s, state: "active" }, 9, {}), null);
    assert.equal(model.trackLine(room("g"), s, 9, { final: 9 }), null);
});

test("crossing the line: once per car, players only, never for a retired car or a race already over", () => {
    const c = (carId, teamId, finished, more) => ({ carId, driverId: carId, teamId, finished, status: finished ? "finished" : "running", position: carId, startPosition: 4 - carId, driver: { lastName: "L" + carId }, ...more });
    const first = model.crossings(null, [c(1, 2, false), c(2, 9, false), c(3, 1, false)], room("g"), false);
    const second = model.crossings(first.seen, [c(1, 2, true), c(2, 9, true), c(3, 1, true, { status: "dnf" })], room("g"), true);
    assert.deepEqual(plain(second.fresh.map((x) => [x.name, x.me, x.place, x.change])), [["Sam", true, 1, 2]]);
    assert.equal(model.crossings(second.seen, [c(1, 2, true)], room("g"), true).fresh.length, 0);
    assert.equal(model.crossings(null, [c(1, 2, true)], room("g"), true).fresh.length, 0);
});

test("the queue keeps your own cars and drops the others past six", () => {
    const other = (k) => ({ key: k, me: false });
    const q = model.enqueue(["a", "b", "c", "d", "e", "f"].map(other), [other("g"), { key: "me", me: true }]);
    assert.deepEqual(plain(q.map((x) => x.key)), ["me", "a", "b", "c", "d", "e"]);
});

test("what comes next follows the game's own order, with a sprint weekend's as the fallback", () => {
    assert.equal(model.nextStage(4, [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10], false), 5);
    assert.equal(model.nextStage(1, null, true), 14);
    assert.equal(model.nextStage(12, null, true), 5);
    assert.equal(model.nextStage(9, null, false), null);
});

test("who is still looking is said only when the room says it", () => {
    assert.equal(model.lookingLine(room("h")), null);
    assert.equal(model.lookingLine(room("h", { looking: ["g", "h"] })), "Still looking: Sam.");
    assert.equal(model.lookingLine(room("h", { looking: [] })), "Nobody else is still looking.");
    assert.equal(model.lookingLine(room("h", { race: { gate: { waiting_for: ["g", "k"] } } })), "The next session waits for Sam and Kim.");
});

const RACE = {
    "RaceSim/PostRace/PostRaceStandings": { 0: { driverID: 11, racePosition: 1, startingPosition: 1, bestLapTime: 81, lapCount: 57 }, 1: { driverID: 12, racePosition: 2, startingPosition: 0, bestLapTime: 80.5, lapCount: 57 } },
    "RaceSim/PostRace/DriverStandings": { 0: { driverID: 11, pointGain: 25 }, 1: { driverID: 12, pointGain: 18, retiredFromRace: false } },
};

function fakeGame(state, opts = {}) {
    const classes = new Set();
    const windowListeners = [];
    const globals = {
        document: { body: { classList: { add: (c) => classes.add(c), remove: (c) => classes.delete(c) } } },
        window: { addEventListener: (e, f) => windowListeners.push(f), removeEventListener: (e, f) => windowListeners.splice(windowListeners.indexOf(f), 1) },
    };
    const lane = setup(globals);
    class Component {
        constructor(props) { this.props = props; this.state = {}; this.base = {}; }
        setState(s) { Object.assign(this.state, s); this.redraws = (this.redraws || 0) + 1; }
    }
    class PostRaceTable { render(props) { return h("game-table", null, "GAME " + props.tableType); } }
    const original = PostRaceTable.prototype.render;
    const bus = {}, heard = {}, watchers = [], mounts = [], errors = [];
    const race = { session: { inSession: true, kind: "race", stage: 9, state: "active", weekendType: "normal" }, cars: [], carsFrom: { stage: 9 },
        driver: (id) => ({ teamId: id - 10, lastName: "L" + id, code: "C" + id }), carOfDriver: () => null };
    const std = {
        h, preact: { Component }, screen: { view: opts.view || "RaceWeekend" }, race, log: { error: (e) => errors.push(e) },
        game: {
            peek: () => null, require: () => Promise.resolve({ PostRaceTable }),
            data: {
                get: () => null, children: (p) => Object.keys(RACE[p.join("/")] || {}),
                getMany: (p) => { if (opts.broken) throw new Error("no data"); return RACE[p.slice(0, -1).join("/")][p.at(-1)]; },
            },
        },
        events: { on: (e, f) => { bus[e] = f; return { remove: () => { delete bus[e]; } }; } },
        native: { on: (e, f) => { heard[e] = f; return { remove: () => { delete heard[e]; } }; }, call: () => Promise.resolve(opts.feed ? { status: "ok", result: opts.feed } : { status: "refused" }) },
        ui: { mount: (area, C, props) => { const m = { area, C, props, update: (p) => { m.props = p; }, remove: () => { mounts.splice(mounts.indexOf(m), 1); } }; mounts.push(m); return m; } },
    };
    const store = { get: () => state, watch: (s, f) => { watchers.push(f); return () => watchers.splice(watchers.indexOf(f), 1); } };
    const stop = lane.mod.mount(std, store, {});
    const draw = (type, modifiers) => {
        const node = new PostRaceTable().render.call({ props: { tableType: type, modifiers }, state: {} }, { tableType: type, modifiers, tableItems: [] }, {});
        if (typeof node.type !== "function") return { out: node };
        const board = new node.type(node.props);
        board.componentWillMount();
        const again = () => board.render(board.props);
        const out = again();
        const refs = (n) => Array.isArray(n) ? n.forEach(refs) : n && typeof n === "object" && (n.props.ref && n.props.ref({}), refs(n.props.children));
        refs(out);
        board.componentDidMount();
        return { out, board, again };
    };
    return { ...lane, std, race, bus, heard, watchers, mounts, errors, classes, windowListeners, stop, draw, proto: PostRaceTable.prototype, original };
}

test("the host sees the players in the game's result table and can switch to all cars", async () => {
    const g = fakeGame(room("h"));
    await tick();
    const { out, board, again } = g.draw(0);
    const seen = text(out);
    assert.match(seen, /Result of the room/);
    assert.ok(seen.indexOf("Alex") < seen.indexOf("Sam"), "best of the room first");
    assert.match(seen, /1:20\.500 {2}best of the room/);
    assert.match(seen, /Kim: no car in this race\./);
    assert.match(seen, /Next: back to the team\./);
    find(out, (n) => n.props.label === "Show all cars").props.onSelect();
    assert.equal(board.redraws, 1);
    assert.match(text(again()), /Show the players GAME 0/);
    assert.deepEqual(g.errors, []);
});

test("points run up once, are still when the table is opened again, and run again for the next session", async () => {
    const g = fakeGame(room("h"));
    await tick();
    const counts = () => {
        g.motion.length = 0;
        g.draw(0);
        return g.motion.filter((m) => m[0] === "count").map((m) => m[1]);
    };
    g.bus.poll();
    assert.deepEqual(counts(), [25, 18]);
    assert.deepEqual(counts(), []);
    g.race.session.inSession = false;
    g.bus.poll();
    assert.deepEqual(counts(), [], "the screens after the session are not a new one");
    g.race.session.inSession = true;
    g.bus.poll();
    assert.deepEqual(counts(), [25, 18]);
});

test("last weekend's order is not this weekend's", async () => {
    const g = fakeGame(room("g"));
    await tick();
    g.bus.poll();
    g.heard["race.puppet_feed"]({ state: "ended" });
    assert.match(text(g.draw(0).out), /Result of the room/);
    g.race.session.inSession = false;
    g.bus.poll();
    assert.match(text(g.draw(0).out), /Result of the room/);
    g.race.session.inSession = true;
    g.bus.poll();
    assert.match(text(g.draw(0).out), /isn't here yet/);
});

test("a guest sees no order before the host's, not in the championship either, and all of it after", async () => {
    const g = fakeGame(room("g"));
    await tick();
    const { out, board, again } = g.draw(0);
    assert.match(text(out), /isn't here yet/);
    assert.doesNotMatch(text(out), /Alex|GAME|P1/);
    assert.equal(g.classes.has("f1m-finish-hold"), true, "the winner beside the table is hidden too");
    assert.match(text(g.draw(1).out), /isn't here yet/);
    find(out, (n) => /own order/.test(n.props.label || "")).props.onSelect();
    assert.match(text(again()), /not the final one.*GAME 0/);
    g.heard["race.puppet_feed"]({ state: "ended" });
    assert.ok(board.redraws >= 2);
    assert.match(text(g.draw(1).out), /GAME 1/);
    g.stop();
    assert.equal(g.classes.size, 0);
});

test("a view that opens after the host's order asks the core once and shows it", async () => {
    const g = fakeGame(room("g"), { feed: { state: "ended" } });
    await tick();
    assert.match(text(g.draw(0).out), /Result of the room/);
});

test("no room, the overview's table and broken data all give the game's own table", async () => {
    let g = fakeGame({ room: null, live: null });
    await tick();
    assert.equal(text(g.draw(0).out), "GAME 0");
    g = fakeGame(room("h"));
    await tick();
    assert.equal(text(g.draw(7, "qualifyTitle").out), "GAME 7");
    g = fakeGame(room("h"), { broken: true });
    await tick();
    assert.equal(text(g.draw(0).out), "GAME 0");
    assert.equal(g.errors.length, 1);
});

test("crossing the line mounts one moment, a key skips it, and stop leaves nothing behind", async () => {
    const g = fakeGame(room("g"));
    await tick();
    const c = (finished) => ({ carId: 1, driverId: 12, teamId: 2, finished, status: finished ? "finished" : "running", position: 1, startPosition: 1, driver: { lastName: "Norris" } });
    g.race.cars = [c(false)];
    g.bus.poll();
    assert.equal(g.mounts.length, 0);
    g.race.session.state = "chequered";
    g.race.cars = [c(true)];
    g.bus.poll();
    assert.equal(g.mounts.length, 1);
    assert.equal(g.mounts[0].props.moment.name, "Sam");
    assert.equal(g.windowListeners.length, 2);
    g.windowListeners[0]();
    assert.equal(g.mounts[0].props.moment, null);
    assert.match(g.mounts[0].props.line.text, /Not final yet/);
    assert.equal(g.windowListeners.length, 0);
    g.stop();
    assert.equal(g.mounts.length, 0);
    assert.equal(g.proto.render, g.original);
    assert.deepEqual([Object.keys(g.bus), Object.keys(g.heard), g.watchers.length, g.kit.uses], [[], [], 0, 0]);
});

test("a moment never covers a dialog of the game", async () => {
    const g = fakeGame(room("g"));
    await tick();
    const c = (finished) => ({ carId: 1, driverId: 12, teamId: 2, finished, status: "finished", position: 1, startPosition: 1, driver: null });
    g.race.cars = [c(false)];
    g.bus.poll();
    g.std.dialog = true;
    g.race.session.state = "chequered";
    g.race.cars = [c(true)];
    g.bus.poll();
    assert.equal(g.mounts[0].props.moment, null);
    assert.match(g.mounts[0].props.line.text, /Not final yet/);
    g.stop();
});

test("leaving before the game's table has loaded patches nothing, and other views are left alone", async () => {
    const g = fakeGame(room("h"));
    g.stop();
    await tick();
    assert.equal(g.proto.render, g.original);
    const menu = fakeGame(room("h"), { view: "Frontend" });
    await tick();
    assert.equal(menu.proto.render, menu.original);
    assert.deepEqual(Object.keys(menu.bus), []);
});

test("the stylesheet keeps to what the game's interface can draw", () => {
    const css = fs.readFileSync(path.join(root, "mp/finish.css"), "utf8");
    assert.doesNotMatch(css, /grid|border-radius|infinite|var\([^)]*,/);
});
