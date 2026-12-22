import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import test from "node:test";
import vm from "node:vm";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const mp = path.join(here, "../ui/swofty/addons/swofty.f1m-multiplayer/mp");
const source = fs.readFileSync(path.join(mp, "teams.js"), "utf8");
const css = fs.readFileSync(path.join(mp, "teams.css"), "utf8");
const plain = (v) => JSON.parse(JSON.stringify(v));
const tick = () => new Promise((r) => setImmediate(r));

function world() {
    const w = { motion: [], kit: 0, mounts: [], timers: new Map(), listeners: [], now: 1000, factory: null, screen: "hub", menu: false, watchers: [], data: [], wraps: [], dialog: false };
    const motion = (name) => (el, kind) => { w.motion.push([name, kind]); return Promise.resolve(true); };
    const Kit = {
        use: () => { w.kit += 1; return () => { w.kit -= 1; }; },
        ready: () => Promise.resolve(true),
        teamColour: (t) => ({ fill: "#0000" + String(t).padStart(2, "0"), text: "#FFFFFF", ink: "#000000" }),
        teamVar: (t) => "var(--team" + t + ")",
        model: { gameText: (t) => "[STRING_LITERAL:Value=|" + t + "|]" },
        PlayerName: "PlayerName", TeamMark: "TeamMark", Title: "Title", Text: "Text",
    };
    const Motion = { enter: motion("enter"), leave: motion("leave"), stop: motion("stop") };
    const Native = {
        create: () => ({
            wrap: (id, name, spec) => { const it = { id, name, spec, drawn: 0 }; w.wraps.push(it); return { redraw: () => { it.drawn += 1; } }; },
            dialogOpen: () => w.dialog,
            remove: () => { w.wraps = []; },
        }),
    };
    let timer = 0;
    vm.runInNewContext(source, {
        define: (_d, f) => { w.factory = f; },
        Promise,
        Date: { now: () => w.now },
        setTimeout: (fn, ms) => { w.timers.set(++timer, { fn, ms }); return timer; },
        clearTimeout: (id) => w.timers.delete(id),
        window: {
            addEventListener: (n, fn) => w.listeners.push([n, fn]),
            removeEventListener: (n, fn) => { w.listeners = w.listeners.filter((l) => l[0] !== n || l[1] !== fn); },
        },
    });
    w.teams = w.factory(Kit, Motion, Native);
    w.store = {
        state: null,
        get: () => w.store.state,
        watch: (select, fn) => {
            const it = { select, fn };
            w.watchers.push(it);
            return () => { w.watchers = w.watchers.filter((x) => x !== it); };
        },
        set: (state) => { w.store.state = state; w.watchers.slice().forEach((x) => x.fn(x.select(state))); },
    };
    class Component {
        constructor(props) { this.props = props; }
        setState(next, done) { Object.assign(this.state, next); if (done) done(); }
    }
    w.std = {
        h: (type, props, ...children) => ({ type, props: props || {}, children: children.flat(Infinity).filter((c) => c !== null && c !== undefined) }),
        preact: { Component },
        screen: { view: "TeamManagement", is: (id) => id === w.screen },
        menu: { get isOpen() { return w.menu; } },
        events: { on: (name, fn) => { const l = ["std:" + name, fn]; w.listeners.push(l); return { remove: () => { w.listeners = w.listeners.filter((x) => x !== l); } }; } },
        ui: {
            mount: (area, component, props, options) => {
                const it = { area, component, props, options };
                w.mounts.push(it);
                props.hold({});
                return { update: () => { }, remove: () => { w.mounts = w.mounts.filter((x) => x !== it); } };
            },
        },
        game: {
            require: (id) => Promise.resolve(id.endsWith("LocalisationUtil")
                ? { teamName: (t) => (t === 32 ? "Swift Racing" : "[TEAM_" + t + "]") }
                : { translate: (k) => ({ "[TEAM_1]": "Ferrari", "[TEAM_7]": "Haas", "[TEAM_8]": "RB", "[Leclerc]": "Leclerc" })[k] || k }),
            data: {
                watch: (context, prop, fn) => {
                    const it = { key: context.join(".") + "." + prop, fn };
                    w.data.push(it);
                    return { remove: () => { w.data = w.data.filter((x) => x !== it); } };
                },
            },
        },
    };
    w.tell = (key, value) => w.data.filter((d) => d.key === key).forEach((d) => d.fn(value));
    w.fire = (name) => w.listeners.filter((l) => l[0] === name).forEach((l) => l[1]({}));
    w.runTimer = () => { const [id, t] = [...w.timers][0]; w.timers.delete(id); t.fn(); };
    return w;
}

const man = (id, name, team, more) => ({ id, name, team, host: false, connected: true, ...more });
const room = (members, more) => ({ room: { code: "ABC", team_names: { 1: "Ferrari", 8: "AlphaTauri" } }, live: { me: "a", members }, ...more });
const ana = man("a", "Ana", 1, { host: true });
const ben = man("b", "Ben", 7);

function texts(node, out = []) {
    if (typeof node === "string") out.push(node);
    else if (node && node.children) {
        if (node.type === "PlayerName") out.push(node.props.name + (node.props.host ? " host" : "") + (node.props.me ? " you" : "") + (node.props.away ? " away" : ""));
        node.children.forEach((c) => texts(c, out));
    }
    return out;
}

const { model } = world().teams;
const diff = (a, b) => plain(model.changes(model.seats(room(a)), model.seats(room(b))));
const say = (change) => plain(model.wording(change, (t) => ({ 1: "Ferrari", 7: "Haas", 9: "Sauber" })[t]));

test("the host comes first, then the room's order, and only the ten teams nobody runs are free", () => {
    const g = plain(model.grid(model.seats(room([ben, ana, man("c", "Cal", null), man("d", "Dee", null, { spectator: true })]))));
    assert.deepEqual(g.seated.map((m) => m.name), ["Ana", "Ben"]);
    assert.deepEqual(g.unseated.map((m) => m.name), ["Cal"]);
    assert.deepEqual(g.watching.map((m) => m.name), ["Dee"]);
    assert.deepEqual(g.free, [2, 3, 4, 5, 6, 8, 9, 10]);
});

test("a spectator holds no team, whatever number the room gives", () => {
    assert.equal(model.seats(room([man("d", "Dee", -1, { spectator: true })])).members[0].team, null);
    assert.equal(model.seats(room([man("d", "Dee", 4, { spectator: true })])).members[0].team, null);
});

test("no room, no live list, a first read and another room are no change", () => {
    assert.equal(model.seats(null), null);
    assert.equal(model.seats({ room: { code: "ABC" }, live: null }), null);
    assert.deepEqual(plain(model.changes(null, model.seats(room([ana])))), []);
    const other = room([ana, ben]);
    other.room.code = "XYZ";
    assert.deepEqual(plain(model.changes(model.seats(room([ana])), model.seats(other))), []);
    assert.deepEqual(diff([ana, ben], [{ ...ana, connected: false }, { ...ben, ready: true }]), []);
});

test("a team is taken by a new player and by one who had none", () => {
    for (const before of [[ana], [ana, man("b", "Ben", null)]]) {
        const [c, ...more] = diff(before, [ana, ben]);
        assert.equal(more.length, 0);
        assert.equal(c.kind, "taken");
        assert.deepEqual(say(c), { title: "Ben runs Haas", sub: null });
    }
});

test("a player who changes team says what they ran and that it is free", () => {
    const got = diff([ana, ben], [ana, { ...ben, team: 9 }]);
    assert.equal(got.length, 1);
    assert.deepEqual(say(got[0]), { title: "Ben runs Sauber", sub: "Ben ran Haas before. That team is free now." });
});

test("a team that passes from one player to another is one change, not a free team and a new player", () => {
    const got = diff([ana, ben], [ana, man("c", "Cal", 7)]);
    assert.equal(got.length, 1);
    assert.deepEqual(say(got[0]), { title: "Cal runs Haas", sub: "Ben ran it before." });
    assert.equal(diff([ana, ben], [{ ...ana, team: 7 }, { ...ben, team: 1 }]).length, 2, "a swap is two");
});

test("a player who leaves frees their team", () => {
    const got = diff([ana, ben], [ana]);
    assert.equal(got.length, 1);
    assert.deepEqual(say(got[0]), { title: "Haas is free", sub: "Ben left the room." });
});

test("your own change speaks to you", () => {
    assert.deepEqual(say(diff([ben], [ben, ana])[0]), { title: "You run Ferrari", sub: null });
});

test("a team has the game's name, not the career database's older one", () => {
    const game = { team: (t) => ({ 8: "RB", 32: "Swift Racing", 9: "[TEAM_9]" })[t] };
    assert.equal(model.teamName({ 8: "AlphaTauri" }, 8, game), "RB");
    assert.equal(model.teamName({ 8: "AlphaTauri" }, 8, null), "AlphaTauri");
    assert.equal(model.teamName({ 9: "Sauber" }, 9, game), "Sauber", "a key the game can't translate is not shown");
    assert.equal(model.teamName({ 32: "CustomTeam" }, 32, null), "Created team");
    assert.equal(model.teamName({ 32: "CustomTeam" }, 32, game), "Swift Racing");
    assert.equal(model.teamName(null, 5, null), "Team 5");
});

test("the moment shows once on the hub, ends by itself and leaves nothing", async () => {
    const w = world();
    w.store.state = room([ana]);
    const stop = w.teams.mount(w.std, w.store);
    await tick();
    assert.equal(w.mounts.length, 0, "the teams already held are no news");
    w.store.set(room([ana, ben]));
    assert.equal(w.mounts.length, 1);
    assert.equal(w.mounts[0].area, "hub");
    assert.equal(w.mounts[0].options.live, false, "no redraw loop");
    assert.equal(w.mounts[0].props.words.title, "Ben runs Haas");
    w.store.set({ ...room([]), live: null });
    w.store.set(room([ana, ben]));
    assert.equal(w.mounts.length, 1, "a lost link is no change");
    w.runTimer();
    await tick();
    assert.equal(w.mounts.length, 0);
    assert.equal(w.timers.size, 0);
    stop();
    assert.equal(w.kit, 0);
    assert.equal(w.watchers.length, 0);
    assert.equal(w.listeners.length, 0);
});

test("a press skips the moment, but not one made as it arrives", async () => {
    const w = world();
    w.store.state = room([ana]);
    w.teams.mount(w.std, w.store);
    w.store.set(room([ana, ben]));
    w.fire("mousedown");
    await tick();
    assert.equal(w.mounts.length, 1);
    w.now += 800;
    w.fire("mousedown");
    await tick();
    assert.equal(w.mounts.length, 0);
});

test("moments come one after another, and one that is no longer true is dropped", async () => {
    const w = world();
    w.store.state = room([ana]);
    w.teams.mount(w.std, w.store);
    w.store.set(room([ana, ben]));
    w.store.set(room([ana, ben, man("c", "Cal", 9)]));
    w.store.set(room([ana, ben, man("c", "Cal", 8)]));
    assert.equal(w.mounts.length, 1);
    await tick();
    w.runTimer();
    await tick();
    assert.equal(w.mounts.length, 1);
    assert.equal(w.mounts[0].props.words.title, "Cal runs RB");
});

test("no moment off the hub or over the menu, and stopping mid-moment removes it", () => {
    for (const set of [(w) => { w.screen = "mainmenu"; }, (w) => { w.menu = true; }, (w) => { w.dialog = true; }]) {
        const w = world();
        set(w);
        w.store.state = room([ana]);
        w.teams.mount(w.std, w.store);
        w.store.set(room([ana, ben]));
        assert.equal(w.mounts.length, 0);
    }
    const w = world();
    w.store.state = room([ana]);
    const stop = w.teams.mount(w.std, w.store);
    w.store.set(room([ana, ben]));
    stop();
    stop();
    assert.equal(w.mounts.length + w.timers.size + w.listeners.length + w.watchers.length + w.wraps.length + w.kit, 0);
});

test("before the career plays, the room's own list says who picked what", () => {
    const state = { room: { code: "ABC", user: "a", members: [{ user: "a", name: "Ana", host: true, team: 1 }, { user: "b", name: "Ben", team: null }] }, live: null };
    const got = model.seats(state);
    assert.deepEqual(plain(got.members.map((m) => [m.id, m.team, m.away])), [["a", 1, false], ["b", null, false]]);
    assert.equal(got.me, "a");
    assert.deepEqual(plain(model.changes(got, model.seats(room([ana, ben])))).map((c) => c.kind), ["taken"], "the move to the live list is no change by itself");
});

const fanfare = () => {
    const button = (icon, onSelect) => ({ nodeName: "SimpleButton", attributes: { icon, label: "[X]", onSelect }, children: [] });
    return { nodeName: "Fanfare", attributes: { title: "[T]", buttons: [button("img/icons/tickCircle.svg", 1), button("img/icons/swap.svg", 2)] }, children: [] };
};

test("in a room the game's switch team button is off and says why, and nothing else on the screen changes", async () => {
    const w = world();
    w.store.state = room([ana, ben]);
    w.teams.mount(w.std, w.store);
    await tick();
    const [wrap] = w.wraps;
    assert.equal(wrap.name, "_FanfareNewSeasonObjectives");
    const stock = fanfare();
    const [accept, change] = wrap.spec.render(stock).attributes.buttons;
    assert.deepEqual(plain(accept), plain(fanfare().attributes.buttons[0]));
    assert.equal(change.attributes.disabled, true);
    assert.equal(change.attributes.label, "[STRING_LITERAL:Value=|You keep Ferrari in this room|]");
    assert.deepEqual(plain(stock), plain(fanfare()), "the game's own tree is not changed in place");
});

test("the switch team button is the game's own without a live room, with a closed one, and for a spectator", () => {
    for (const state of [
        null,
        { ...room([ana]), live: null },
        { ...room([ana]), link: { state: "closed" } },
        room([man("a", "Ana", null, { spectator: true })]),
    ]) {
        const w = world();
        w.store.state = state;
        w.teams.mount(w.std, w.store);
        const stock = fanfare();
        assert.equal(w.wraps[0].spec.render(stock), stock);
    }
});

test("only the career hub is patched", () => {
    const w = world();
    w.std.screen.view = "Frontend";
    w.teams.mount(w.std, w.store);
    assert.equal(w.wraps.length, 0);
});

function open(w) {
    const Grid = w.teams.view(w.std, w.store);
    const grid = new Grid({});
    grid.render();
    grid.componentDidMount();
    return grid;
}

test("the grid shows each player, the game's team name, the host and both drivers as the game knows them", async () => {
    const w = world();
    w.store.state = room([{ ...ben, connected: false }, ana]);
    const grid = open(w);
    await tick();
    assert.deepEqual(texts(grid.render()).slice(0, 4), ["Ana host you", "Ferrari", "Ben away", "Haas"], "no driver is made up");
    w.tell("Teams.TeamsList.1.driver1ID", 12);
    w.tell("Teams.TeamsList.1.driver2ID", -1);
    w.tell("Staff.12.lastName", "[Leclerc]");
    w.tell("Teams.TeamsList.7.driver1ID", 30);
    w.tell("Staff.30.lastName", "Typed Name");
    assert.deepEqual(texts(grid.render()).slice(0, 7), ["Ana host you", "Ferrari", "Leclerc", "No driver", "Ben away", "Haas", "Typed Name"]);
    w.tell("Teams.TeamsList.1.driver1ID", 13);
    assert.ok(!texts(grid.render()).includes("Leclerc"), "the old driver goes with the seat");
    assert.ok(!w.data.some((d) => d.key === "Staff.12.lastName"));
    grid.componentWillUnmount();
    assert.equal(w.data.length, 0);
    assert.equal(w.watchers.length, 0);
});

test("the row of a team that changes hands moves, and the drivers of a team nobody runs are let go", async () => {
    const w = world();
    w.store.state = room([ana, ben]);
    const grid = open(w);
    await tick();
    w.motion.length = 0;
    w.store.set(room([ana, { ...ben, team: 8 }]));
    assert.deepEqual(w.motion, [["enter", "join"]]);
    assert.ok(texts(grid.render()).includes("RB"));
    assert.ok(!w.data.some((d) => d.key.startsWith("Teams.TeamsList.7.")));
});

test("a created team shows its own name and who made it", async () => {
    const w = world();
    w.store.state = room([man("h", "Hana", 32, { host: true }), ana]);
    const grid = open(w);
    await tick();
    assert.ok(texts(grid.render()).includes("Swift Racing, created by Hana"));
});

test("the grid draws nothing without a room and keeps its last list while the link is down", async () => {
    const w = world();
    const grid = open(w);
    await tick();
    assert.equal(grid.render(), null);
    w.store.set(room([ana]));
    w.store.set({ ...room([]), live: null });
    assert.equal(texts(grid.render())[0], "Ana host you");
});

test("the styles stay inside Gameface and the brief", () => {
    assert.doesNotMatch(css, /display:\s*grid|border-radius|var\([^)]*,|infinite/);
    for (const cls of source.match(/mp-teams-[a-z]+/g)) assert.ok(css.includes("." + cls), cls + " has a rule");
});
