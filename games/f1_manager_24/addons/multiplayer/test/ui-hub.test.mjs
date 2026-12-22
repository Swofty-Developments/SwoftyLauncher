import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import test from "node:test";
import vm from "node:vm";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const mp = path.join(here, "../ui/swofty/addons/swofty.f1m-multiplayer/mp");

// The parts of the store's model that hub.js reads, for a tree where mp/store.js isn't merged yet.
function storeModel() {
    const live = (s) => (s && s.room && s.live) || null;
    const members = (s) => (live(s) && live(s).members) || [];
    const me = (s) => members(s).find((m) => m.id === live(s).me) || null;
    const day = (s) => (live(s) && live(s).day) || null;
    const race = (s) => (live(s) && live(s).race) || null;
    const gate = (s) => (race(s) && race(s).gate) || null;
    const byIds = (s, ids) => members(s).filter((m) => (ids || []).includes(m.id));
    const isHost = (s) => !!(me(s) && me(s).host);
    return {
        live, members, me, day, race, gate, byIds, isHost,
        hasTeam: (m) => typeof m.team === "number" && m.team > 0,
        teamName: (s, id) => (typeof id === "number" && id > 0 ? (s.room.team_names || {})[id] || "Team " + id : null),
        playerName: (s, id) => (members(s).find((m) => m.id === id) || {}).name || "A player",
        waitingFor: (s) => byIds(s, gate(s) ? gate(s).waiting_for : day(s) && day(s).waiting_for),
        goOnWithout: (s) => (!isHost(s) ? [] : gate(s) ? gate(s).can_start_without || [] : day(s) && day(s).can_advance_without ? day(s).waiting_for.filter((id) => id !== me(s).id) : []),
        situation: (s) => {
            const l = live(s);
            if (!s || !s.asked) return "asking";
            if (!s.room) return "no_room";
            if (s.link && s.link.state === "closed") return "closed";
            if (s.link && s.link.state === "down") return "reconnecting";
            if (!l) return "no_career";
            if (l.host_left) return "host_left";
            if (l.not_live) return "not_live";
            if (l.paused) return "paused";
            if (gate(s)) return "session_start";
            if (race(s) && race(s).session) return "session";
            if (!day(s)) return "idle";
            if (day(s).advancing) return "advancing";
            return me(s) && me(s).ready ? "ready" : "working";
        },
    };
}

function amd(file, deps, globals) {
    let factory = null;
    vm.runInNewContext(fs.readFileSync(path.join(mp, file), "utf8"), Object.assign({ define: (_d, f) => { factory = f; }, Promise, Date, console }, globals));
    return factory(...deps);
}

class Component {
    constructor(props) { this.props = props; this.state = {}; }
    setState(s) { this.state = Object.assign({}, this.state, s); this.updates = (this.updates || 0) + 1; }
    forceUpdate() { this.updates = (this.updates || 0) + 1; }
}

const flat = (list) => list.flat(Infinity).filter((c) => c !== null && c !== undefined && c !== false);
const h = (nodeName, attributes, ...children) => ({ nodeName, attributes: attributes || {}, children: flat(children) });

function text(node) {
    if (node === null || node === undefined) return "";
    if (typeof node !== "object") return String(node);
    const a = node.attributes || {};
    return [a.over, a.sub, a.stateText, a.label, a.name, a.note].filter((x) => typeof x === "string").concat([a.title].filter(Boolean).map(text), node.children.map(text)).join("|");
}

const realNames = amd("kit.js", []).names;
const lineups = { followed: [], stopped: 0 };
const teams = { model: { lineups: () => ({ follow: (t) => { lineups.followed = t; }, of: (t) => (t === 1 ? ["Berg", "Larsen"] : [undefined, null]), stop: () => { lineups.stopped++; } }) } };
const kit = () => {
    const calls = { used: 0, released: 0 };
    const named = (n) => Object.defineProperty(() => null, "name", { value: n });
    return { calls, h, use: () => { calls.used++; return () => { calls.released++; }; }, ready: () => Promise.resolve(true), cls: (...a) => a.filter(Boolean).join(" "), teamVar: (t) => "var(--team" + t + ")", teamColour: () => ({ fill: "#112233", text: "#FFFFFF" }), names: realNames, TeamMark: named("TeamMark"), Title: named("Title"), Text: named("Text"), Row: named("Row"), PlayerName: named("PlayerName"), Button: named("Button") };
};
const motion = () => {
    const seen = [];
    return { seen, enter: (el, kind) => { seen.push([el, kind]); }, swap: (el) => { seen.push([el, "swap"]); }, stop: (el) => { seen.push([el, "stop"]); } };
};

// What hub.js uses of mp/native.js: one wrap of a game component, applied to its prototype like the real one.
const native = (missing) => {
    const calls = { redraws: 0, removed: 0 };
    return {
        calls,
        append: (v, child) => Object.assign({}, v, { children: v.children.concat([child]) }),
        create: () => ({
            wrap: (id, name, spec) => {
                calls.wrapped = [id, name];
                calls.draw = (props, tree) => (spec.when(props) ? spec.render(tree) : tree);
                return { ready: Promise.resolve(!missing), redraw: () => { calls.redraws++; } };
            },
            remove: () => { calls.removed++; },
        }),
    };
};

const model = amd("hub.js", [kit(), motion(), { model: storeModel() }, native(), teams]).model;
const same = (a, b, why) => assert.equal(JSON.stringify(a), JSON.stringify(b), why);

const ari = { id: "a", name: "Ari", team: 1, host: true, connected: true, ready: false };
const jo = { id: "b", name: "Jo", team: 3, connected: true, ready: false };
const kim = { id: "c", name: "Kim", team: 4, connected: true, ready: false };

function room(live, more) {
    return Object.assign({
        asked: true, room: { code: "TEST01", team_names: { 1: "Ferrari", 3: "Red Bull" } }, link: { state: "live" }, notices: [], busy: null,
        live: Object.assign({ phase: 2, me: "a", members: [ari, jo, kim], day: { date: "2026-02-23", waiting_for: ["a", "b", "c"], advancing: false } }, live),
    }, more);
}
const ready = (m) => Object.assign({}, m, { ready: true });

test("the room has one state in a few words", () => {
    const title = (s) => model.now(s).title;
    assert.equal(model.now({ asked: true, room: null }), null);
    assert.equal(title(room({})), "Waiting for you, Jo and Kim");
    assert.equal(model.line(room({})).title, "Waiting for you and 2 more");
    assert.equal(title(room({ members: [ari, ready(jo), kim] })), "Waiting for you and Kim");
    assert.equal(title(room({ members: [ari, ready(jo), ready(kim)] })), "Waiting for you");
    assert.equal(title(room({ members: [ari] })), "Only you are here");
    assert.equal(title(room({ members: [ready(ari), jo, ready(kim)], day: { waiting_for: ["b"] } })), "Waiting for Jo");
    assert.equal(title(room({ members: [ready(ari), jo, kim], day: { waiting_for: ["b", "c"] } })), "Waiting for Jo and Kim");
    assert.equal(title(room({ members: [ready(ari), ready(jo)], day: { waiting_for: [] } })), "Everyone is ready");
    assert.equal(title(room({ day: { advancing: true, next: "2026-03-03", waiting_for: [] } })), "Moving to 3 Mar");
    assert.equal(title(room({ host_left: true })), "Host away");
    assert.equal(title(room({ me: "b", not_live: "why" })), "Not live");
    assert.equal(title(room({ paused: { member: "b", name: "Jo", capability: "x" } })), "Paused");
    assert.equal(title(room({ race: { session: "Practice 1" } })), "Practice 1 is on");
    assert.equal(title(room({ race: { gate: { waiting_for: ["b"] } } })), "Waiting for Jo");
    assert.equal(title(room({}, { link: { state: "down" } })), "Reconnecting");
    [{ host_left: true }, { not_live: "why" }, { paused: { member: "b" } }].forEach((l) => assert.equal(model.now(room(l)).note, "", "the link screen explains it"));
    assert.equal(title(room({ me: "b", members: [ari, Object.assign({}, jo, { spectator: true })], day: { waiting_for: ["a"] } })), "Waiting for Ari");
});

test("a player's state is a word, and where they are only when the room says so", () => {
    const st = (m, live) => model.playerState(room(live || {}), m).text;
    assert.equal(st(jo), "Working");
    assert.equal(st(Object.assign({}, jo, { where: "inbox" })), "Inbox");
    assert.equal(st(Object.assign({}, jo, { where: "toString" })), "Working", "an unknown place is not shown");
    assert.equal(st(Object.assign(ready(jo), { where: "inbox" })), "Ready");
    assert.equal(st(Object.assign({}, jo, { connected: false })), "Away");
    assert.equal(st(Object.assign({}, jo, { live: { missing: ["x"] } })), "Can't play");
    assert.equal(st(jo, { race: { gate: { waiting_for: ["b"] } } }), "Setting up");
    assert.equal(st(ready(jo), { race: { session: "Practice 1" } }), "In the session");
    assert.equal(st(jo, { race: { gate: { waiting_for: ["b"], parts: [{ member: "b" }] } } }), "Needs parts");
    assert.equal(st(kim, { me: "b", race: { gate: { waiting_for: ["b"] } } }), "", "a guest is not told about the others");
});

test("the game's screens map to places", () => {
    same(["Dashboard", "Inbox", "CarWarehouse", "HQStaff", "StaffDetails", "StaffEngineeringCarsCurrentProjects", "SponsorTargetsPreRaceDriver", "ContractNegotiationCameFromScouting", "GameOver"].map(model.placeOf),
        ["home", "inbox", "factory", "facilities", "staff", "factory", "weekend", "scouting", null]);
});

test("a full room keeps the players it waits for in the line", () => {
    const many = Array.from({ length: 10 }, (_, i) => ({ id: "p" + i, name: "P" + i, team: i + 1, connected: true, ready: i !== 8, host: i === 0 }));
    const v = model.line(room({ me: "p0", members: many, day: { waiting_for: ["p8"] } }));
    same(v.players.map((p) => p.id), ["p0", "p1", "p8"]);
    assert.equal(v.more, 7);
});

test("only what changed moves", () => {
    const at = (members, wait) => model.line(room({ members, day: { waiting_for: wait } }));
    const a = at([ari, jo], ["a", "b"]);
    same(model.changes(a, at([ari, jo], ["a", "b"])), { joined: [], ready: [], left: [], back: [], title: false, all: false });
    const b = model.changes(a, at([ari, ready(jo)], ["a"]));
    same([b.ready, b.title], [["b"], true]);
    same(model.changes(a, at([ari, jo, kim], ["a", "b", "c"])).joined, ["c"]);
    same(model.changes(a, at([ari, Object.assign({}, jo, { connected: false })], ["a", "b"])).left, ["b"]);
    assert.equal(model.changes(at([ready(ari), jo], ["b"]), at([ready(ari), ready(jo)], [])).all, true);
});

test("only the host can go on, with the ids the room allows", () => {
    const waiting = { members: [ready(ari), jo, kim], day: { waiting_for: ["b", "c"], can_advance_without: true } };
    same(model.goOn(room(waiting)), { label: "Go on without Jo and Kim", without: ["b", "c"] });
    assert.equal(model.goOn(room(Object.assign({}, waiting, { me: "b" }))), null);
    assert.equal(model.goOn(room({ members: [ready(ari), jo], day: { waiting_for: ["b"], can_advance_without: false } })), null);
    same(model.goOn(room({ race: { gate: { waiting_for: ["b"], can_start_without: ["b"] } } })), { label: "Start without Jo", without: ["b"] });
    same(model.goOn(room({ paused: { member: "b", name: "Jo" } })), { label: "Go on without Jo", without: ["b"] });
    assert.equal(model.goOn(room({ me: "b", paused: { member: "c", name: "Kim" } })), null, "only the host");
    assert.equal(model.goOn(room({ paused: { member: "a", name: "Ari" } })), null, "not without the host");
});

test("events are newest first and show a time, or a date for another day", () => {
    const v = model.page(room({}, { notices: [{ id: 1, text: "old", at: 10 }, { id: 2, text: "new", at: 20 }, { id: 3, text: "", at: 30 }] }));
    same(v.events.map((e) => e.text), ["new", "old"]);
    const d = new Date(2026, 1, 3, 9, 5);
    assert.equal(model.clock(d.getTime() / 1000, new Date(2026, 1, 3, 20, 0)), "09:05");
    assert.equal(model.clock(d.getTime(), new Date(2026, 1, 4)), "3 Feb");
});

function game() {
    const heard = [];
    const callbacks = [];
    let at = 1;
    const nav = {
        onChange: { add: (f) => callbacks.push(f), remove: (f) => callbacks.splice(callbacks.indexOf(f), 1), dispatch: (e) => { heard.push(e.screenID); callbacks.slice().forEach((f) => f(e)); } },
        get: () => at,
        set: (id) => { if (id === at) return; at = id; nav.onChange.dispatch({ screenID: id }); },
    };
    class TeamManagementHeader extends Component {
        render() { return h("div", null, h("div", null, h("i"), h("b"))); }
    }
    const data = { screens: [{ id: 1 }, { id: 3 }], screensLUT: { 1: {}, 3: {} } };
    return { heard, callbacks, nav, data, TeamManagementHeader };
}

function start(g, options) {
    const o = options || {};
    const Kit = kit();
    const Motion = motion();
    const Native = native(o.noStatusBar);
    const hub = amd("hub.js", [Kit, Motion, { model: storeModel() }, Native, teams]);
    const state = { value: room({}) };
    const watchers = [];
    const errors = [];
    const mounts = [];
    const store = { get: () => state.value, watch: (select, fn) => { const w = { select, fn }; watchers.push(w); return () => watchers.splice(watchers.indexOf(w), 1); } };
    const std = {
        h, preact: { Component }, screen: { view: o.view || "TeamManagement" }, log: { error: (e) => errors.push(e) },
        ui: { mount: (area) => { mounts.push(area); return { remove: () => mounts.splice(mounts.indexOf(area), 1) }; } },
        game: { data: o.data, require: (id) => (o.modules && o.modules[id] ? Promise.resolve(o.modules[id]) : id.endsWith("Header") ? (o.noHeader ? Promise.reject(new Error("gone")) : Promise.resolve(g)) : Promise.resolve(id.endsWith("Navigation") ? g.nav : g.data)) },
    };
    const sent = [];
    const act = { advance: (a) => { sent.push(a); return Promise.resolve(o.answer || { ok: true }); } };
    const stop = hub.mount(std, store, act);
    const push = (s) => { state.value = s; watchers.slice().forEach((w) => w.fn(w.select(s))); };
    return { hub, stop, watchers, errors, mounts, sent, push, Kit, Motion, Native };
}
const settle = () => new Promise((r) => setImmediate(r));
const statusBar = (s, props) => s.Native.calls.draw(props || {}, h("div", null, h("i"))).children;

test("the line joins the game's status bar, and leaving the room takes everything back", async () => {
    const g = game();
    const set = g.nav.set;
    const s = start(g);
    await settle();
    same(s.Native.calls.wrapped, ["project/modules/teamManagement/TeamManagementStatusBar", "TeamManagementStatusBar"]);
    assert.equal(statusBar(s).length, 2);
    assert.equal(statusBar(s)[1].attributes.key, "mp-hub");
    assert.equal(statusBar(s, { modifiers: "preseason" }).length, 1, "the bar of another screen stays the game's");
    assert.equal(statusBar(s, { options: true }).length, 1);
    assert.equal(g.data.screens.length, 3);
    s.stop();
    s.stop();
    assert.equal(s.Native.calls.removed, 1);
    assert.equal(g.nav.set, set);
    assert.equal(g.data.screens.length, 2);
    same(Object.keys(g.data.screensLUT), ["1", "3"]);
    assert.equal(g.callbacks.length, 0);
    assert.equal(s.Kit.calls.released, 1);
    same(s.errors, []);
});

test("nothing is changed when the room is left before the game's modules arrive, or in another view", async () => {
    const g = game();
    const early = start(g);
    early.stop();
    await settle();
    assert.equal(g.data.screens.length, 2);
    assert.equal(early.Native.calls.removed, 1);
    const s = start(g, { view: "RaceWeekend" });
    await settle();
    assert.equal(s.Native.calls.wrapped, undefined);
    assert.equal(s.Kit.calls.used, 0);
});

test("without the game's status bar the line stands in the corner, without its header there is no tab", async () => {
    const g = game();
    const s = start(g, { noStatusBar: true, noHeader: true });
    await settle();
    same(s.mounts, ["hub.bottom-right"]);
    assert.equal(g.data.screens.length, 2);
    assert.equal(s.errors.length, 1);
    s.stop();
    same(s.mounts, []);
});

test("the page opens as a screen, the game keeps its own place, and every way back works", async () => {
    const g = game();
    const s = start(g);
    await settle();
    g.heard.length = 0;
    g.nav.set(s.hub.SCREEN);
    g.nav.set(s.hub.SCREEN);
    same(g.heard, [s.hub.SCREEN]);
    assert.equal(statusBar(s).length, 1, "the page says it all, so the line is gone there");
    assert.equal(s.Native.calls.redraws, 1);
    assert.equal(g.nav.get(), 1, "the game's code never sees the page's id");
    g.nav.set(1);
    assert.equal(statusBar(s).length, 2);
    same(g.heard, [s.hub.SCREEN, 1], "Home leads back although the game never left it");
    g.nav.set(1);
    assert.equal(g.heard.length, 2);
    g.nav.set(s.hub.SCREEN);
    g.nav.set(3);
    assert.equal(g.heard.at(-1), 3);
    g.nav.set(s.hub.SCREEN);
    s.stop();
    assert.equal(g.heard.at(-1), 3, "leaving the room closes the page");
});

function draw(vnode, base) {
    const c = new vnode.nodeName(vnode.attributes);
    c.props = vnode.attributes;
    c.base = base || { id: "base" };
    const paint = () => {
        const tree = c.render(c.props, c.state);
        (function refs(n) {
            if (!n || typeof n !== "object") return;
            const a = n.attributes || {};
            if (typeof a.ref === "function" && typeof n.nodeName === "string") a.ref({ of: a.className });
            n.children.forEach(refs);
        })(tree);
        return tree;
    };
    let tree = paint();
    c.componentDidMount();
    return { c, get tree() { return tree; }, update() { tree = paint(); if (c.componentDidUpdate) c.componentDidUpdate(); return tree; } };
}

test("the line redraws only on a change and animates only the player who changed", async () => {
    const g = game();
    const s = start(g);
    await settle();
    const l = draw(statusBar(s)[1]);
    assert.match(text(l.tree), /Ari.*Jo.*Kim.*Waiting for you and 2 more/);
    s.Motion.seen.length = 0;
    l.update();
    same(s.Motion.seen, []);
    s.push(room({ members: [ari, ready(jo), kim] }));
    assert.match(text(l.update()), /Ready.*Waiting for you and Kim/);
    same(s.Motion.seen.map((m) => [m[0].of, m[1]]), [["mp-hub-state", "ready"], ["mp-hub-now", "swap"]]);
    s.push({ asked: true, room: null });
    assert.equal(text(l.update()), "");
    l.c.componentWillUnmount();
    assert.equal(s.watchers.length, 0);
});

test("the page draws now, players and events, and says why the room refused", async () => {
    const g = game();
    const s = start(g, { answer: { ok: false, reason: "Too early." } });
    await settle();
    const Screen = g.data.screensLUT[s.hub.SCREEN].component;
    const screen = new Screen({}).render();
    assert.equal(screen.children[0].nodeName, g.TeamManagementHeader);
    s.push(room({ members: [ready(ari), jo], day: { date: "2026-02-23", waiting_for: ["b"], can_advance_without: true } }, { notices: [{ id: 1, text: "Jo joined.", at: 10 }] }));
    const p = draw(screen.children[1]);
    assert.match(text(p.update()), /Room TEST01, 23 Feb 2026.*Waiting for Jo.*Go on without Jo.*Red Bull.*Ferrari.*Berg.*Larsen.*Latest.*Jo joined\./);
    p.c.goOn(["b"]);
    await settle();
    same(s.sent, [{ without: ["b"] }]);
    assert.match(text(p.update()), /Too early\./);
    same(lineups.followed, [3, 1]);
    s.push(room({}));
    const plain = text(p.update());
    assert.doesNotMatch(plain, /Latest/, "no events, no column");
    assert.match(plain, /Press Continue, top right/);
    p.c.componentWillUnmount();
    assert.equal(lineups.stopped > 0, true);
});

test("the ground follows the next race's track and lets go of it", async () => {
    const g = game();
    const live = new Set();
    const watch = (context, prop, fn) => { const w = { prop, fn }; live.add(w); return { remove: () => live.delete(w) }; };
    const track = { getTextureURLForLargeTrackImage: (t) => "Tracks/" + t, getTrackImage: (t) => "map" + t, TrackImage: { Background: 8 } };
    const s = start(g, { data: { watch }, modules: { "project/utils/TrackUtil": track, "project/components/Texture": { Texture: "texture" } } });
    await settle();
    const page = draw(new g.data.screensLUT[s.hub.SCREEN].component({}).render().children[1]);
    const ground = draw(page.tree.children.find((n) => n.attributes.key === "ground"));
    await settle();
    const names = (n) => n.children.map((c) => c.attributes.key);
    same(names(ground.update()), ["wash", "grid"], "no race known: the team's colour alone");
    const say = (prop, v) => [...live].filter((w) => w.prop === prop).forEach((w) => w.fn(v));
    say("nextRaceID", 7);
    say("trackID", 2);
    same(names(ground.update()), ["photo", "shade", "wash", "grid", "shape"]);
    say("nextRaceID", -1);
    assert.equal([...live].filter((w) => w.prop === "trackID").length, 0);
    ground.c.componentWillUnmount();
    page.c.componentWillUnmount();
    assert.equal(live.size, 0);
    same(s.errors, []);
});

test("another lane fills a named place, once per opening", async () => {
    const g = game();
    const s = start(g);
    await settle();
    const p = draw(new g.data.screensLUT[s.hub.SCREEN].component({}).render().children[1]);
    const places = (n) => (typeof n !== "object" ? [] : (n.attributes.draw ? [n] : []).concat(...n.children.map(places)));
    assert.equal(places(p.tree).length, 0);
    const log = [];
    const empty = s.hub.fill("hub.chat", () => { log.push("in"); return () => log.push("out"); });
    const found = places(p.update());
    same(found.map((n) => n.attributes.name), ["hub.chat"]);
    draw(found[0]).c.componentWillUnmount();
    same(log, ["in", "out"]);
    empty();
    assert.equal(places(p.update()).length, 0);
    assert.throws(() => s.hub.fill("nowhere", () => null), /there is no place/);
});
