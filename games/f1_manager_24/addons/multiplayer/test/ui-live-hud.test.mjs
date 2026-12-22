import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import test from "node:test";
import vm from "node:vm";
import { fileURLToPath } from "node:url";

const dir = path.join(path.dirname(fileURLToPath(import.meta.url)), "../ui/swofty/addons/swofty.f1m-multiplayer/mp");
const source = fs.readFileSync(path.join(dir, "live.js"), "utf8");
const css = fs.readFileSync(path.join(dir, "live.css"), "utf8");
const plain = (v) => JSON.parse(JSON.stringify(v));

const h = (type, props, ...children) => ({ type, props: props || {}, children: children.flat(Infinity).filter((c) => c !== null && c !== undefined && typeof c !== "boolean") });
const words = (n) => n === null ? "" : typeof n === "object" ? n.children.map(words).filter(Boolean).join(" ") : String(n);
const find = (n, name) => {
    if (!n || typeof n !== "object")
        return null;
    if (String(n.props.className || "").split(" ").includes(name))
        return n;
    return n.children.reduce((hit, c) => hit || find(c, name), null);
};

function lane(document = {}, clock = { now: 0 }) {
    const used = { kit: 0, moves: [] };
    const Kit = { use: () => { used.kit += 1; return () => { used.kit -= 1; }; }, cls: (...a) => a.filter(Boolean).join(" "), teamVar: (t) => "var(--team" + t + ")" };
    const Motion = { enter: (el, kind) => { used.moves.push(kind); }, stop: (el) => { used.moves.push(el ? "stop" : "stop all"); } };
    let m = null;
    vm.runInNewContext(source, { define: (_d, f) => { m = f(Kit, Motion); }, document, Date: { now: () => clock.now }, Promise });
    return { m, used };
}

const { model } = lane().m;

const ANNA = { id: "a", name: "Anna", team: 1, host: true, connected: true };
const BEN = { id: "b", name: "Ben", team: 4, connected: true };
const CLEO = { id: "c", name: "Cleo", spectator: true, team: 5, connected: true };
const room = (race, more) => ({ room: { code: "x" }, live: Object.assign({ me: "b", members: [ANNA, BEN, CLEO], race: Object.assign({ session: "Race", rate: 4 }, race) }, more) });
const car = (carId, teamId, position, more) => Object.assign({ carId, driverId: carId + 100, teamId, position, lap: 5, inPit: false, inGarage: false, finished: false, status: "running", driver: { code: "C" + carId } }, more);
const session = (more) => Object.assign({ stageName: "Race", kind: "race", state: "active", inSession: true, raceTime: 100, safetyCar: false, vsc: false, redFlag: false, fastestLap: null, paused: false }, more);
const OWNERS = { 1: { id: "a", name: "Anna" }, 4: { id: "b", name: "Ben", me: true } };

function run(steps, rate = 1) {
    const moments = model.createMoments();
    const seen = [];
    steps.forEach(([now, cars, s]) => {
        const m = moments.step(now, { cars, session: session(s), owners: OWNERS, rate });
        if (m && seen.at(-1) !== m)
            seen.push(m);
    });
    return seen.map((m) => m.name + ": " + m.text);
}
const over = (from, to, cars, s) => {
    const out = [];
    for (let t = from; t < to; t += 250)
        out.push([t, typeof cars === "function" ? cars(t) : cars, s]);
    return out;
};

test("only players with a team own cars, never spectators", () => {
    assert.deepEqual(plain(model.owners(room())), { 1: { id: "a", name: "Anna", me: false, away: false }, 4: { id: "b", name: "Ben", me: true, away: false } });
    assert.deepEqual(plain(model.owners({ room: null, live: null })), {});
});

test("the line says who races and watches, the speed, who set it and whose race it is", () => {
    const s = model.status(room({ rate_by: { member: "a" }, showing: { shows: true } }), "race");
    assert.equal(s.title, "Shared race");
    assert.equal(s.rate, "4x");
    assert.equal(s.by, "set by Anna");
    assert.equal(s.people, "You and Anna race. Cleo watches");
    assert.equal(s.sees.text, "Live");
    assert.equal(model.status(room({ rate_by: { member: "b" }, showing: { shows: true } }), "race").sees.text, "You see the host's race live");
    assert.equal(model.status(room({ showing: { shows: true }, frames_stale: true }), "practice").sees.text, "Waiting for the host's game");
    assert.equal(model.status(room({}, { me: "a" }), "race").sees.text, "Your game runs it");
});

test("what the room doesn't send is left out instead of guessed", () => {
    const s = model.status(room({ rate: null }), "race");
    assert.equal(s.by, null);
    assert.equal(s.rate, null);
    assert.equal(s.sees.text, "The host's game runs it");
    assert.equal(model.status(room({ gate: {} }), "race"), null);
    assert.equal(model.status({ room: null, live: null }, "race"), null);
});

test("a game that isn't showing the host's race says so and gets no moments", () => {
    assert.equal(model.status(room({}, { not_live: "why" }), "race").sees.on, false);
    assert.equal(model.status(room({ showing: { shows: false } }), "race").sees.on, false);
});

test("a place counts once it has settled, and other cars never count", () => {
    const steps = [[0, [car(1, 1, 5), car(9, 7, 3)]], ...over(250, 3000, [car(1, 1, 3), car(9, 7, 5)])];
    assert.deepEqual(run(steps), ["Anna: C1 gains 2 places, now P3"]);
    assert.deepEqual(run([[0, [car(1, 1, 5)]], [250, [car(1, 1, 4)]], ...over(500, 5000, [car(1, 1, 5)])]), []);
});

test("a car that changes places all the time still gets its moment, with the place it holds", () => {
    const churn = over(250, 12000, (t) => [car(1, 1, t % 500 ? 4 : 3)]);
    const said = run([[0, [car(1, 1, 8)]], ...churn], 16);
    assert.ok(said.length >= 1);
    assert.match(said[0], /^Anna: C1 gains [45] places, now P[34]$/);
});

test("one moment at a time with a pause between, the most important first", () => {
    const moments = model.createMoments();
    const at = (t, cars, s) => moments.step(t, { cars, session: session(s), owners: OWNERS, rate: 16 });
    at(0, [car(1, 1, 5), car(2, 4, 8)]);
    const both = [car(1, 1, 5, { inPit: true }), car(2, 4, 8, { status: "dnf" })];
    const first = at(250, both);
    assert.equal(first.text, "C2 is out");
    assert.equal(first.name, "You");
    assert.equal(at(3000, both), first);
    assert.equal(at(3100, both), null, "quiet after a moment");
    assert.equal(at(5900, both), null);
    assert.equal(at(6100, both).text, "C1 pits from P5");
});

test("a safety car is calm: no places, stops or fastest laps, a retirement still shows", () => {
    const sc = { safetyCar: true };
    assert.deepEqual(run([[0, [car(1, 1, 5)], sc], ...over(250, 4000, [car(1, 1, 2, { inPit: true })], sc)]), []);
    assert.deepEqual(run([[0, [car(1, 1, 5)], sc], ...over(250, 4000, [car(1, 1, 2)], sc), ...over(4000, 9000, [car(1, 1, 2)])]), [], "places from the safety car aren't told afterwards");
    assert.deepEqual(run([[0, [car(1, 1, 5)], sc], [250, [car(1, 1, 5, { status: "dnf" })], sc]]), ["Anna: C1 is out"]);
});

test("a stop is one moment, not a stop and lost places", () => {
    const inPit = over(250, 2000, [car(1, 1, 9, { inPit: true })]);
    assert.deepEqual(run([[0, [car(1, 1, 3)]], ...inPit, ...over(2000, 12000, [car(1, 1, 9)])]), ["Anna: C1 pits from P3"]);
});

test("a fastest lap counts when it is new, not when the player joins", () => {
    const f = (time) => ({ fastestLap: { driverId: 101, time } });
    assert.deepEqual(run([[0, [car(1, 1, 3)], f(92.5)], [250, [car(1, 1, 3)], f(92.5)]]), []);
    assert.deepEqual(run([[0, [car(1, 1, 3)], f(92.5)], [250, [car(1, 1, 3)], f(92.417)]]), ["Anna: C1 sets the fastest lap, 1:32.417"]);
    assert.equal(model.lapTime(59.9996), "1:00.000");
    assert.equal(model.lapTime(61.05), "1:01.050");
});

test("a new session, a jump back in time and the finish start from nothing", () => {
    const before = [[0, [car(1, 1, 9)]]];
    assert.deepEqual(run([...before, ...over(250, 5000, [car(1, 1, 1)], { stageName: "Sprint", kind: "sprint" })]), []);
    assert.deepEqual(run([...before, ...over(250, 5000, [car(1, 1, 1)], { raceTime: 5 })]), []);
    assert.deepEqual(run([...before, ...over(250, 5000, [car(1, 1, 1)], { state: "finishing" })]), []);
});

test("practice and qualifying tell no places and no stops", () => {
    const q = { stageName: "Q1", kind: "qualifying" };
    assert.deepEqual(run([[0, [car(1, 1, 9)], q], ...over(250, 5000, [car(1, 1, 1, { inPit: true })], q)]), []);
});

function game(options = {}) {
    const clock = { now: 1000 };
    const page = { controls: "ControlPanel_container", other: false };
    const document = { querySelectorAll: () => page.drawn || [], querySelector: (q) => q === ".ControlPanel_container" ? (page.controls === null ? null : { className: page.controls }) : page.other ? {} : null };
    const { m, used } = lane(document, clock);
    class Row {
        constructor(teamID, carID) {
            this.state = { teamID, hover: false };
            this.props = { standing: { carID, driverID: carID + 100 }, selectedDriverID: 0 };
            this.redraws = 0;
        }
        render() { return h("div", { className: "RaceStandingsRow_root" }, h("div", { className: "RaceStandingsRow_name" }, "COD")); }
        componentWillUnmount() { this.gone = true; }
        enqueueForceUpdate() { this.redraws += 1; }
    }
    const stock = { render: Row.prototype.render, unmount: Row.prototype.componentWillUnmount };
    let state = options.state || room({ showing: { shows: true } });
    let watchers = [];
    const store = {
        get: () => state,
        watch: (sel, fn, o) => {
            const w = { fn, pick: typeof sel === "function" ? sel : (s) => s[sel] };
            watchers.push(w);
            if (o && o.now)
                fn(w.pick(state));
            return () => { watchers = watchers.filter((x) => x !== w); };
        },
    };
    let poll = null;
    let line = null;
    let sheets = [];
    const errors = [];
    const std = {
        h, preact: { Component: class { constructor(p) { this.props = p; } } },
        screen: { view: options.view || "RaceWeekend", is: () => page.screen !== false },
        race: { session: session(), cars: [car(1, 1, 3), car(2, 4, 8)] },
        log: { error: (e) => errors.push(e) },
        events: { on: (_n, fn) => { poll = fn; return { remove: () => { poll = null; } }; } },
        ui: { mount: (area, C, props) => { line = new C(props); line.area = area; return { update: (p) => { Object.assign(line.props, p); }, remove: () => { line = null; } }; } },
        game: {
            require: (id) => Promise.resolve(options.noRow ? null : id.endsWith("RaceStandingsRow") ? { RaceStandingsRow: Row } : null),
            cssText: (text) => { const s = { text, remove: () => { sheets = sheets.filter((x) => x !== s); } }; sheets.push(s); return s; },
        },
    };
    return {
        m, std, store, page, clock, used, Row, stock, errors,
        poll: () => poll && poll(), line: () => line, polls: () => poll, watchers: () => watchers, sheets: () => sheets,
        set: (next) => { state = next; watchers.slice().forEach((w) => w.fn(w.pick(state))); },
    };
}

test("the tower keeps the game's row and adds a line on a rival player's car, the name only when asked", async () => {
    const g = game();
    const off = g.m.mount(g.std, g.store, {});
    await Promise.resolve();
    await Promise.resolve();
    const rival = new g.Row(1, 1);
    const own = new g.Row(4, 2);
    const other = new g.Row(7, 9);
    assert.equal(find(rival.render(), "mp-live-edge").props.style.backgroundColor, "var(--team1)");
    assert.equal(find(rival.render(), "mp-live-who"), null);
    assert.equal(find(own.render(), "mp-live-edge"), null, "the game already marks your own cars");
    assert.equal(other.render().children.length, 1);
    rival.state.hover = true;
    assert.equal(words(find(rival.render(), "mp-live-who")), "Anna");
    rival.state.hover = false;
    rival.props.selectedDriverID = 101;
    assert.ok(find(rival.render(), "mp-live-who-brief"));
    g.poll();
    assert.equal(words(find(own.render(), "mp-live-who-on")), "You", "all names at the start of a session");
    g.clock.now += 6000;
    g.poll();
    assert.equal(find(own.render(), "mp-live-who"), null);
    off();
    assert.equal(g.Row.prototype.render, g.stock.render);
    assert.equal(g.Row.prototype.componentWillUnmount, g.stock.unmount);
    assert.ok(rival.redraws > 0, "the rows are drawn again without us");
});

test("rows that were on screen before us are drawn again at once", async () => {
    const g = game();
    const row = new g.Row(1, 1);
    g.page.drawn = [{ _component: row }, { _component: null }, {}];
    g.m.mount(g.std, g.store, {});
    await Promise.resolve();
    await Promise.resolve();
    assert.equal(row.redraws, 1);
    assert.equal(g.errors.length, 0);
});

test("an error of ours leaves the game's row as it is, for good", async () => {
    const g = game();
    g.m.mount(g.std, g.store, {});
    await Promise.resolve();
    await Promise.resolve();
    const broken = new g.Row(1, 1);
    broken.props.standing = null;
    assert.equal(words(broken.render()), "COD");
    assert.equal(new g.Row(1, 1).render().children.length, 1);
    assert.equal(g.errors.length, 1);
});

test("the line follows the game's screen: hidden with its controls, in the other views and during a radio question", () => {
    const g = game();
    const off = g.m.mount(g.std, g.store, {});
    g.poll();
    assert.equal(g.line().area, "weekend.bottom");
    assert.match(words(g.line().render()), /^Shared race 4x You see the host's race live You and Anna race\. Cleo watches$/);
    g.clock.now += 9000;
    g.poll();
    assert.equal(words(g.line().render()), "Shared race 4x You see the host's race live", "the names go after a while");
    for (const c of ["ControlPanel_container hideUI", "ControlPanel_container comms Negative dilemma", null]) {
        g.page.controls = c;
        g.poll();
        assert.equal(g.line().render(), null, String(c));
    }
    g.page.controls = "ControlPanel_container";
    g.page.other = true;
    g.poll();
    assert.equal(g.line().render(), null);
    g.page.other = false;
    g.std.race.session = session({ paused: true });
    g.poll();
    assert.ok(find(g.line().render(), "mp-live-line-raised"), "above the game's Hide UI prompt");
    g.line().componentWillUnmount();
    assert.ok(!g.used.moves.includes("stop all"), "never stops another module's animations");
    off();
    assert.equal(g.line(), null);
    assert.equal(g.polls(), null);
    assert.equal(g.watchers().length, 0);
    assert.equal(g.used.kit, 0);
});

test("a moment takes the line's place and marks its row", async () => {
    const g = game();
    g.m.mount(g.std, g.store, {});
    await Promise.resolve();
    await Promise.resolve();
    const rival = new g.Row(1, 1);
    rival.render();
    g.poll();
    g.clock.now += 250;
    g.std.race.cars = [car(1, 1, 3, { inPit: true }), car(2, 4, 8)];
    const before = rival.redraws;
    g.poll();
    assert.equal(words(g.line().render()), "Anna C1 pits from P3");
    assert.equal(rival.redraws, before + 1);
    assert.ok(find(rival.render(), "mp-live-edge-now"));
});

test("leaving the race state takes the line away, and only the race weekend and the map get anything", () => {
    const g = game();
    g.m.mount(g.std, g.store, {});
    g.poll();
    g.set(room({}, { race: null }));
    g.poll();
    assert.equal(g.line().render(), null);
    const hub = game({ view: "TeamManagement" });
    hub.m.mount(hub.std, hub.store, {})();
    assert.equal(hub.watchers().length, 0);
    assert.equal(hub.line(), null);
});

test("the map makes players' dots a little larger and takes that back", () => {
    const g = game({ view: "MinimapContent" });
    const off = g.m.mount(g.std, g.store, {});
    assert.equal(g.sheets().length, 1);
    assert.match(g.sheets()[0].text, /\.small\.team1 \{[^]*\.small\.team4 \{/);
    g.set({ room: null, live: null });
    assert.equal(g.sheets().length, 0);
    off();
});

test("an update with 20 cars and 20 redrawn rows stays below 1 ms", async () => {
    const g = game();
    g.m.mount(g.std, g.store, {});
    await Promise.resolve();
    await Promise.resolve();
    const rows = Array.from({ length: 20 }, (_, i) => new g.Row(1 + (i >> 1), i));
    const samples = [];
    for (let n = 0; n < 2000; n++) {
        g.clock.now += 250;
        g.std.race.cars = rows.map((_, i) => car(i, 1 + (i >> 1), 1 + (i + n) % 20));
        const t = process.hrtime.bigint();
        g.poll();
        rows.forEach((r) => r.render());
        samples.push(Number(process.hrtime.bigint() - t) / 1e6);
    }
    samples.sort((a, b) => a - b);
    assert.ok(samples[1000] < 1, "median " + samples[1000] + " ms");
});

test("the styles use what Gameface can draw and the room's style rules", () => {
    assert.doesNotMatch(css, /var\([^)]*,/, "no var() with a fallback");
    assert.doesNotMatch(css, /display:\s*grid|border-radius|box-shadow|infinite/);
    for (const [, body] of css.matchAll(/@keyframes [^{]+\{((?:[^{}]*\{[^}]*\})*)/g))
        assert.doesNotMatch(body, /\b(left|top|width|height|margin)\b/);
    for (const [, size] of css.matchAll(/font-size: ([\d.]+)vh/g))
        assert.ok(Number(size) >= 1.6, size + "vh");
});
