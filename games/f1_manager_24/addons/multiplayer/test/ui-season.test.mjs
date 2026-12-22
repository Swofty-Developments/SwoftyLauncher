import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import test from "node:test";
import vm from "node:vm";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const mp = path.join(here, "../ui/swofty/addons/swofty.f1m-multiplayer/mp");
const source = fs.readFileSync(path.join(mp, "season.js"), "utf8");
const plain = (x) => JSON.parse(JSON.stringify(x));
const wait = (ms) => new Promise((r) => setTimeout(r, ms));

class Component {
    constructor(props) { this.props = props; this.state = {}; }
    setState(s) { this.state = Object.assign({}, this.state, s); }
}

const h = (nodeName, attributes, ...children) => ({ nodeName, attributes: attributes || {}, children: children.flat(9).filter((c) => c !== null && c !== undefined && c !== false) });

// Draws every component of a tree and gives its words, the way a player reads them.
function draw(v) {
    if (v === null || v === undefined || typeof v !== "object")
        return v === null || v === undefined ? [] : [String(v)];
    if (typeof v.nodeName !== "function")
        return v.children.flatMap(draw);
    const props = { ...v.attributes, children: v.children };
    if (v.nodeName.prototype instanceof Component) {
        const c = new v.nodeName(props);
        return draw(c.render(c.props, c.state));
    }
    return draw(v.nodeName(props));
}

function pick(tree, test, out = []) {
    if (tree && typeof tree === "object") {
        if (test(tree))
            out.push(tree);
        (tree.children || []).forEach((c) => pick(c, test, out));
    }
    return out;
}

const Kit = (() => {
    const show = (...keys) => (p) => h("div", { ...p }, ...keys.map((k) => p[k]), p.children);
    return {
        h, use: () => { Kit.used += 1; return () => { Kit.used -= 1; }; }, used: 0, cls: (...a) => a.filter(Boolean).join(" "),
        teamVar: (t) => "var(--team" + t + ")", teamColour: () => ({ fill: "#111111", text: "#EEEEEE", ink: "#111111" }),
        Title: show("over", "text", "sub"), Text: show(), Row: show("lead", "title", "note", "end"), PlayerName: show("name"), TeamMark: show(), Rule: show(), Button: show("label"), Icon: show(),
    };
})();
const Motion = { enter: () => null, leave: () => null, stop: () => null };

function fakeNative() {
    const wraps = {};
    const api = {
        wraps, dialog: false, removed: 0,
        create: () => ({
            wrap: (id, name, spec) => { wraps[name] = spec; return { redraw: () => { api.redraws = (api.redraws || 0) + 1; }, remove() { } }; },
            dialogOpen: () => api.dialog,
            remove: () => { api.removed += 1; },
        }),
        append: (v, c) => ({ ...v, children: v.children.concat([c]) }),
        addClass: (v, c) => ({ ...v, attributes: { ...v.attributes, className: (v.attributes.className || "") + " " + c } }),
        hasClass: (v, c) => (" " + (v.attributes.className || "") + " ").includes(" " + c + " "),
        inside(v, name, fn) {
            if (!v || typeof v !== "object")
                return v;
            return api.hasClass(v, name) ? fn(v) : { ...v, children: v.children.map((c) => api.inside(c, name, fn)) };
        },
    };
    return api;
}

function load(native = fakeNative(), storage = {}) {
    let made = null;
    const window = { localStorage: { getItem: (k) => (k in storage ? storage[k] : null), setItem: (k, v) => { storage[k] = String(v); } } };
    vm.runInNewContext(source, { define: (_d, f) => { made = f(Kit, Motion, native); }, setTimeout, clearTimeout, window });
    return made;
}

// The game's DataStore as a flat table. Children and changes come through listeners only, as in the game.
function career(races, options = {}) {
    const season = options.season || 2024;
    const total = options.total || races.length;
    const t = new Map();
    const put = (at, values) => t.set(at.join("/"), { ...(t.get(at.join("/")) || {}), ...values });
    const sum = {};
    const base = ["SeasonStandings", String(season), "1"];
    const teams = options.teams || [1, 2, 3];
    put(["SeasonStandings"], { currentSeasonID: season });
    for (let i = 1; i <= total; i++) {
        put(["Races", String(i)], { isF1Race: true, trackID: i, day: 100 + i });
        const r = races[i - 1];
        const at = ["Races", String(i), "SeasonalStandings", String(season), "1"];
        put(at, { winner: r ? r.race[0][0] : -1 });
        if (!r)
            continue;
        r.race.forEach(([driver, team, points, dnf], n) => {
            put([...at, "Race", String(driver)], { teamID: team, finishPos: n + 1, pointsGained: points, DNF: !!dnf });
            sum[team] = (sum[team] || 0) + points;
        });
        put([...at, "Sprint"], { day: r.sprint ? 99 : 0 });
        (r.sprint || []).forEach(([driver, team, points], n) => {
            put([...at, "Sprint", String(driver)], { teamID: team, finishPos: n + 1, pointsGained: points });
            sum[team] = (sum[team] || 0) + points;
        });
    }
    put(["Races", String(total + 1)], { isF1Race: false, trackID: 1, day: 90 });
    put(["Races"], { nextRaceID: races.length < total ? races.length + 1 : -1, prevRaceID: races.length });
    teams.slice().sort((a, b) => (sum[b] || 0) - (sum[a] || 0)).forEach((team, i) => put([...base, "Teams", String(team)], { teamID: team, pos: i + 1, points: sum[team] || 0, thisSeasonWins: 0, thisSeasonPolePositions: options.poles?.[team] || 0 }));
    [11, 12, 21, 22, 31, 32, 321, 322].forEach((d) => put([...base, "Drivers", String(d)], { staffID: d }));
    const reads = { races: [] };
    const listeners = new Set();
    const hold = (it) => { listeners.add(it); return { remove: () => listeners.delete(it) }; };
    const kidsOf = (at) => [...new Set([...t.keys()].filter((k) => k.startsWith(at.join("/") + "/")).map((k) => k.split("/")[at.length]))];
    const get = (at, prop, or) => { const v = (t.get(at.join("/")) || {})[prop]; return v === undefined || v === null ? or : v; };
    return {
        put, reads, listeners,
        change: (at, prop, value) => { put(at, { [prop]: value }); [...listeners].filter((l) => l.prop === prop && l.at === at.join("/")).forEach((l) => l.fn(value)); },
        data: {
            get,
            getMany: (at, props) => { if (at[5] === "Race") reads.races.push(at[1]); return Object.fromEntries(props.map((p) => [p, get(at, p, undefined)])); },
            watch: (at, prop, fn, o) => { if (!o || o.immediate !== false) fn(get(at, prop, undefined)); return hold({ at: at.join("/"), prop, fn }); },
            watchChildren: (at, fn) => { const it = hold({ at: at.join("/"), fn }); setTimeout(() => fn(kidsOf(at)), 0); return it; },
        },
    };
}

const member = (id, name, team, more = {}) => ({ id, name, team, spectator: false, connected: true, ...more });
const roomOf = (members, names = { 1: "Ferrari", 2: "McLaren", 3: "Red Bull Racing" }) => ({ room: { code: "F1-T3ST42", team_names: names }, live: { me: "a", members } });

function stage(world, state, options = {}) {
    const native = options.native || fakeNative();
    const mounts = [];
    const watchers = new Set();
    const events = new Set();
    const blockers = new Set();
    const errors = [];
    const std = {
        h, preact: { Component }, log: { info() { }, warn: (m) => errors.push(m), error: (m) => errors.push(m) },
        screen: { view: options.view || "TeamManagement", is: (id) => id === (options.screen || "hub") },
        ui: { mount: (area, type, props) => { const m = { area, type, props, element: null, remove() { const i = mounts.indexOf(m); if (i >= 0) mounts.splice(i, 1); } }; mounts.push(m); return m; } },
        events: { on: (name, fn) => { events.add(fn); return { remove: () => events.delete(fn) }; } },
        game: {
            data: world.data,
            require: (id) => Promise.resolve(id === "common/core/Input" ? { onShouldBlockInput: { add: (f) => blockers.add(f), remove: (f) => blockers.delete(f) } } : id === "common/core/InputTypes" ? { InputName: { Cancel: 7, Select: 1 } } : null),
        },
    };
    let now = state;
    const store = {
        get: () => now,
        watch: (select, fn) => { const w = () => fn(select(now)); watchers.add(w); return () => watchers.delete(w); },
        set: (next) => { now = next; [...watchers].forEach((w) => w()); },
    };
    const module = options.module || load(native, options.storage);
    const off = module.mount(std, store, options.act || {});
    return { module, std, store, native, mounts, events, blockers, watchers, errors, off };
}

async function read(world, state, options) {
    const s = stage(world, state, options);
    const page = s.module.Page({}).nodeName;
    const c = new page({});
    c.componentDidMount();
    await wait(options?.ms || 250);
    return { ...s, page: c, season: c.state.season, words: () => draw(c.render(c.props, c.state)).join(" | ") };
}

const RACES = [
    { race: [[11, 1, 25], [21, 2, 18], [22, 2, 15], [31, 3, 12], [12, 1, 0, true], [32, 3, 0]] },
    { race: [[21, 2, 25], [31, 3, 18], [11, 1, 15], [22, 2, 0, true], [12, 1, 0, true], [32, 3, 0]], sprint: [[31, 3, 8], [11, 1, 7]] },
    { race: [[21, 2, 25], [11, 1, 18], [12, 1, 15], [22, 2, 12], [31, 3, 10], [32, 3, 8]] },
];
const PAIR = roomOf([member("a", "Robin", 1), member("b", "Ash", 2), member("c", "Quinn", null, { spectator: true })]);

test("players are the members with a team, one entry a team, and names can't be read as text keys", () => {
    const { model } = load();
    const list = plain(model.players(roomOf([member("a", "[Robin]", 1), member("b", "Ash", 1, { connected: false }), member("c", "Quinn", 2, { spectator: true }), member("d", "Sky", null), member("e", "Noor", 32)])));
    assert.deepEqual(list, [
        { team: 1, name: "Robin and Ash", me: true, away: false, teamName: "Ferrari" },
        { team: 32, name: "Noor", me: false, away: false, teamName: null },
    ]);
    [null, {}, { room: null }, { room: {}, live: null }, { room: {}, live: {} }].forEach((s) => assert.deepEqual(plain(model.players(s)), []));
});

test("the season comes from the career: order, gap, a line through the races and the head to head", async () => {
    const s = await read(career(RACES, { total: 5, poles: { 1: 1, 2: 2 } }), PAIR);
    assert.deepEqual(s.errors, []);
    assert.equal(s.season.finished, 3);
    assert.equal(s.season.total, 5, "a race of another series is not counted");
    assert.equal(s.season.over, false);
    const [first, second] = plain(s.season.players);
    assert.deepEqual([first.name, first.pos, first.points, first.line], ["Ash", 1, 95, [0, 33, 58, 95]]);
    assert.deepEqual([second.name, second.points, second.gap, second.line], ["Robin", 80, 15, [0, 25, 47, 80]], "the sprint counts");
    assert.deepEqual([second.best, second.dnf, second.poles], [1, 2, 1]);
    assert.match(s.words(), /After race 3 of 5/);
    assert.match(s.words(), /15 behind/);
    assert.match(s.words(), /Ferrari, 2nd overall/);
    assert.match(s.words(), /Races ahead/);
    s.off();
});

test("a race that already counts its sprint is not counted twice", () => {
    const { model } = load();
    const races = [{ teams: { 1: { race: 33, sprint: 8 }, 2: { race: 18, sprint: 0 } } }];
    assert.equal(model.sprintIsApart(races, { 1: { points: 33 }, 2: { points: 18 } }), false);
    assert.equal(model.sprintIsApart(races, { 1: { points: 41 }, 2: { points: 18 } }), true);
    assert.equal(model.sprintIsApart([], {}), true);
});

test("no finished race: the players in order, no chart and nothing that needs a result", async () => {
    const s = await read(career([], { total: 24 }), PAIR);
    assert.equal(s.season.finished, 0);
    assert.match(s.words(), /No race finished yet/);
    assert.doesNotMatch(s.words(), /behind|Races ahead|constructors/);
    s.off();
});

test("another season, a points system of its own and a created team", async () => {
    const own = [{ race: [[321, 32, 10], [11, 1, 6.5], [12, 1, 4]] }, { race: [[11, 1, 10], [321, 32, 6], [322, 32, 4]] }];
    const world = career(own, { season: 1998, total: 2, teams: [1, 32] });
    world.put(["Teams", "TeamsList", "32"], { teamName: "Test Racing" });
    const s = await read(world, roomOf([member("a", "Robin", 32), member("b", "Ash", 1)], {}));
    assert.deepEqual(plain(s.season.players.map((p) => [p.name, p.teamName, p.points, p.line])),
        [["Ash", "Team 1", 20.5, [0, 10.5, 20.5]], ["Robin", "Test Racing", 20, [0, 10, 20]]]);
    assert.equal(s.season.season, 1998);
    assert.equal(s.season.over, true);
    assert.match(s.words(), /0.5 behind/);
    s.off();
});

test("a new race reads that race and the last one, and leaving takes every listener out", async () => {
    const world = career(RACES.slice(0, 2), { total: 3 });
    const s = await read(world, PAIR);
    assert.deepEqual([...new Set(world.reads.races)], ["1", "2"]);
    world.reads.races.length = 0;
    const at = ["Races", "3", "SeasonalStandings", "2024", "1"];
    RACES[2].race.forEach(([d, team, points], n) => world.put([...at, "Race", String(d)], { teamID: team, finishPos: n + 1, pointsGained: points, DNF: false }));
    world.put(at, { winner: 21 });
    world.change(["Races"], "prevRaceID", 3);
    await wait(150);
    assert.deepEqual([...new Set(world.reads.races)], ["3"]);
    assert.equal(s.page.state.season.finished, 3);
    s.page.componentWillUnmount();
    assert.equal([...world.listeners].filter((l) => l.at.startsWith("SeasonStandings/")).length, 0, "nothing is read while nobody looks");
    s.off();
    s.off();
    assert.equal(world.listeners.size, 0);
    assert.equal(s.watchers.size, 0);
    assert.equal(s.events.size, 0);
    assert.equal(s.native.removed, 1);
    assert.equal(s.module.Page({}), null);
    assert.equal(Kit.used, 0);
});

test("the pair to compare is you and the closest player, or the one you choose", () => {
    const { model } = load();
    const list = [{ team: 1 }, { team: 2, me: true }, { team: 3 }];
    assert.deepEqual(plain(model.pair(list, null)).map((p) => p.team), [2, 1]);
    assert.deepEqual(plain(model.pair(list, 3)).map((p) => p.team), [2, 3]);
    assert.deepEqual(plain(model.pair(list, 2)).map((p) => p.team), [2, 1]);
    assert.deepEqual(plain(model.pair([{ team: 1 }, { team: 3 }], null)).map((p) => p.team), [1, 3], "a spectator sees the top two");
    assert.equal(model.pair([{ team: 1 }], null), null);
});

test("the comparison knows which side is better, also where less is better or nothing was scored", () => {
    const { model } = load();
    const a = { points: 10, wins: 0, poles: null, best: 4, dnf: 3, finishes: [4, null, null] };
    const b = { points: 10, wins: 1, poles: 1, best: null, dnf: 1, finishes: [null, 7, null] };
    const by = Object.fromEntries(plain(model.compare(a, b)).map((r) => [r.label, [r.a, r.b, r.better]]));
    assert.deepEqual(by, {
        Points: ["10", "10", null], "Races ahead": ["1", "1", null], "Best result": ["P4", "-", "a"],
        Wins: ["0", "1", "b"], Poles: ["-", "1", null], Retirements: ["3", "1", "b"],
    });
});

test("chart lines join up, stay inside, and names at the end never cover each other", () => {
    const { model } = load();
    for (const n of [1, 2, 5, 10]) {
        const players = Array.from({ length: n }, (_, i) => ({ team: i + 1, name: "P" + i, line: [0, 10, 10 + i % 2, 20] }));
        const c = plain(model.chart({ finished: 3, total: 24, players }, 84, 26));
        c.lines.forEach((l) => {
            l.pieces.forEach((p, i) => {
                const next = l.pieces[i + 1] || l;
                assert.ok(Math.abs(p.x + p.length * Math.cos(p.angle * Math.PI / 180) - next.x) < 1e-6);
                assert.ok(Math.abs(p.y + p.length * Math.sin(p.angle * Math.PI / 180) - next.y) < 1e-6);
                assert.ok(p.y >= 0 && p.y <= 26);
            });
        });
        const names = c.lines.map((l) => l.nameY).sort((x, y) => x - y);
        names.slice(1).forEach((y, i) => assert.ok(y - names[i] > 2.59));
        assert.ok(names[n - 1] <= 26.001);
        assert.ok(n > 10 || names[0] > -0.001, "fits for " + n);
        assert.ok(c.rounds.length <= 13);
    }
    assert.equal(plain(model.chart({ finished: 1, total: 1, players: [{ line: [0, 0] }] }, 84, 26)).lines[0].y, 26, "no points at all");
});

test("the page fits the room page's column with any number of players", () => {
    const { model } = load();
    for (let n = 1; n <= 11; n++) {
        for (const over of [false, true]) {
            const f = model.fit(n, over);
            assert.ok(f.head + f.row * n + 2 + f.block <= 56.001, n + " players");
            assert.ok(f.row >= 2.8 && f.block >= 16, n + " players: " + f.block);
        }
    }
    const rounds = plain(model.chart({ finished: 9, total: 24, players: [{ line: [0, 1] }] }, 47, 26)).rounds.map((r) => r.round);
    const crowd = Array.from({ length: 9 }, (_, i) => ({ team: i + 1, line: [0, 100 - i] }));
    const few = plain(model.chart({ finished: 1, total: 24, players: crowd }, 47, 16, (l) => l.team < 3)).lines;
    assert.ok(few[0].nameY >= 0 && few[1].nameY < 5, "names that aren't drawn push nothing");
    assert.equal(few[8].nameY, undefined);
    [1, 9, 24].forEach((finished) => {
        const c = plain(model.chart({ finished, total: 24, players: [{ line: Array(finished + 1).fill(5) }] }, 47, 26));
        assert.ok(c.lines[0].x + 13 <= 47.001 && c.plot <= 46.001, "room for the name after race " + finished);
    });
    assert.deepEqual(rounds, [3, 6, 9, 12, 15, 18, 21, 24]);
});

test("the room remembers a closed season for a player who starts the game again", async () => {
    const seen = [];
    const mounted = async (season_seen) => {
        const room = roomOf([member("a", "Robin", 1), member("b", "Ash", 2)]);
        room.room.season_seen = season_seen;
        const s = stage(career(RACES), room, { act: { seasonSeen: (a) => seen.push(plain(a)) } });
        await wait(300);
        return s;
    };
    const old = await mounted(2023);
    assert.equal(old.mounts.length, 1);
    [...old.blockers][0]({ inputName: 7 });
    assert.deepEqual(seen, [{ season: 2024 }]);
    old.off();
    const again = await mounted(2024);
    assert.equal(again.mounts.length, 0);
    again.off();
});

test("the gap says who is ahead, and level when they are level", () => {
    const { model } = load();
    assert.equal(model.gapText([{ name: "A" }], 0), "");
    assert.equal(model.gapText([{ name: "A" }, { name: "B", gap: 3 }], 0), "3 ahead");
    assert.equal(model.gapText([{ name: "A" }, { name: "B", gap: 3 }], 1), "3 behind A");
    assert.equal(model.gapText([{ name: "A" }, { name: "B", gap: 3 }], 1, true), "3 behind");
    assert.equal(model.gapText([{ name: "A" }, { name: "B", gap: 0 }], 0), "Level with B");
    assert.equal(model.gapText([{ name: "A" }, { name: "B", gap: 0 }], 1), "Level with A");
});

test("the closing words fit a win, a tie and a player on their own", () => {
    const { model } = load();
    const s = (players) => ({ season: 2024, players });
    const p = (name, points, pos, wins) => ({ name, points, pos, wins, poles: 0, teamName: name + " Racing" });
    const won = plain(model.closing(s([p("Ash", 101, 1, 3), p("Robin", 100, 2, 1)])));
    assert.deepEqual(won, { over: "2024 season", title: "Ash wins", sub: "Beat Robin by 1 point. Ash Racing are constructors' champions.", awards: [{ label: "Most wins", value: "Ash", count: "3 wins" }] });
    assert.match(model.closing(s([p("Ash", 90, 3, 0), p("Robin", 90, 4, 0)])).sub, /^Level on points with Robin, placed ahead\. Ash Racing finished 3rd/);
    assert.equal(model.closing(s([p("Ash", 90, 11, 0)])).title, "Ash");
    assert.match(model.closing(s([p("Ash", 90, 11, 0)])).sub, /^Ash Racing finished 11th/);
    assert.equal(model.closing(s([])), null);
});

test("the closing screen comes once at the hub after the last race, and Cancel closes it", async () => {
    const storage = {};
    const s = stage(career(RACES), PAIR, { storage });
    await wait(300);
    assert.deepEqual(s.errors, []);
    assert.equal(s.mounts.length, 1);
    assert.equal(s.mounts[0].area, "hub");
    const words = draw(h(s.mounts[0].type, s.mounts[0].props)).join(" | ");
    assert.match(words, /2024 season/);
    assert.match(words, /Ash wins/);
    assert.match(words, /Beat Robin by 15 points\. McLaren are constructors' champions\./);
    const block = [...s.blockers][0];
    assert.equal(block({ inputName: 3 }), false, "other input is left alone");
    assert.equal(block({ inputName: 7 }), true);
    await wait(500);
    assert.equal(s.mounts.length, 0);
    assert.equal(s.blockers.size, 0, "the controller is free again");
    [...s.events].forEach((fn) => fn({ id: "hub" }));
    await wait(200);
    assert.equal(s.mounts.length, 0, "only once");
    s.off();
    const again = stage(career(RACES), PAIR, { storage });
    await wait(200);
    assert.equal(again.mounts.length, 0, "only once in this room and season");
    again.off();
});

test("no closing screen before the last race, on another screen, without a team, or over a dialog", async () => {
    const native = fakeNative();
    native.dialog = true;
    const cases = [
        stage(career(RACES, { total: 4 }), PAIR), stage(career([], { total: 4 }), PAIR), stage(career(RACES), PAIR, { screen: "other" }),
        stage(career(RACES), PAIR, { view: "RaceWeekend" }), stage(career(RACES), roomOf([member("a", "Robin", null)])), stage(career(RACES), PAIR, { native }),
    ];
    await wait(300);
    cases.forEach((s, i) => { assert.equal(s.mounts.length, 0, "case " + i); s.off(); });
});

test("leaving the room takes the closing screen and the controller hold with it", async () => {
    const world = career(RACES);
    const s = stage(world, PAIR);
    await wait(300);
    assert.equal(s.mounts.length, 1);
    s.off();
    assert.equal(s.mounts.length, 0);
    assert.equal(s.blockers.size, 0);
    assert.equal(world.listeners.size, 0);
});

test("the game's standings get the players' names, and only there", () => {
    const { model } = load();
    assert.equal(model.isF1Standings(["SeasonStandings", "2024", "1", "Teams", "2"]), true);
    assert.equal(model.isF1Standings(["SeasonStandings", "2024", "2", "Teams", "2"]), false);
    assert.equal(model.isF1Standings(["Races", "3", "SeasonalStandings", "2024", "1", "Race", "11"]), true);
    assert.equal(model.isF1Standings(["Staff", "3"]), false);
    assert.equal(model.isF1Standings(undefined), false);

    const s = stage(career(RACES, { total: 4 }), PAIR);
    const cell = s.native.wraps.DSCollectionTableCellTeam;
    const at = ["SeasonStandings", "2024", "1", "Teams", "2"];
    class TeamLabel extends Component { render(p) { return h("div", {}, "Team " + p.teamID); } }
    const drew = (team, value = team) => draw(cell.render(h("div", {}, h(TeamLabel, { teamID: team })), { props: { value } }));
    assert.equal(cell.when({ value: 2, context: at }), true);
    assert.equal(cell.when({ value: 2, context: ["Staff", "2"] }), false, "a table that is no standings");
    assert.equal(cell.when({ value: 1, context: ["SeasonStandings", "2024", "1", "Drivers", "11"] }), true, "the drivers' table has the same team cell");
    assert.deepEqual(drew(2), ["Team 2", "Ash"]);
    assert.deepEqual(drew(1), ["Team 1", "You"]);
    assert.deepEqual(drew(3), ["Team 3"], "a team no player runs");
    assert.deepEqual(drew(2, 3), ["Team 2", "Ash"], "a driver with two contracts is named by the team the game shows");

    class StandingsRow extends Component { }
    class StandingsContent extends Component { }
    s.native.wraps.Standings.render(h("div", {}, h(StandingsContent, { sortedTeams: [] })));
    s.native.wraps.StandingsContent.render(h("div", {}, h(StandingsRow, { position: 1, points: "95", teamID: 2 })));
    const row = s.native.wraps.StandingsRow;
    assert.equal(row.when({ teamID: 3 }), false);
    const drawn = row.render(h("div", {}, h("div", { className: "StandingsRow_leftSideBox" }, "McLaren"), h("div", {}, "95")), { props: { teamID: 2 } });
    assert.deepEqual(draw(drawn), ["McLaren", "Ash", "95"]);

    s.store.set(roomOf([member("a", "Robin", 1), member("b", "Ash", 3)]));
    assert.ok(s.native.redraws > 0);
    assert.deepEqual(drew(3), ["Team 3", "Ash"], "a player who changes team");
    s.off();

    const race = stage(career(RACES, { total: 4 }), PAIR, { view: "RaceWeekend" });
    const line = race.native.wraps.DataViewStandingsDriversRow;
    assert.equal(line.when({ item: undefined }), false);
    const got = line.render(h("div", {}, h("div", { className: "DataViewStandingsDriversRow_cell constructors" }, "McLaren")), { props: { item: { teamID: 2 } } });
    assert.deepEqual(draw(got), ["McLaren", "Ash"]);
    race.off();
});
