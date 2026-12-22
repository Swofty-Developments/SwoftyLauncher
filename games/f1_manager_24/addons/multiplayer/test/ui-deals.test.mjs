import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import test from "node:test";
import vm from "node:vm";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const source = fs.readFileSync(path.join(here, "../ui/swofty/addons/swofty.f1m-multiplayer/mp/deals.js"), "utf8");
const plain = (x) => JSON.parse(JSON.stringify(x));
const HOUR = 3600 * 1000;

function load() {
    const h = (type, props, ...children) => ({ type, props: props || {}, children: children.flat(9) });
    const words = (keys) => (p) => h("div", { ref: p.elRef, onClick: p.onSelect }, ...keys.map((k) => p[k]), ...(p.children || []));
    const kit = {
        cls: (...a) => a.filter((x) => typeof x === "string").join(" "),
        teamVar: (t) => "var(--team" + t + ")",
        users: 0,
        use() { kit.users++; return () => { kit.users--; }; },
        ready: () => Promise.resolve(true),
        Title: words(["over", "text", "sub"]), Text: words([]), PlayerName: words(["name"]), TeamMark: words([]), Rule: words([]),
        Row: words(["title", "note", "stateText"]),
        Button: (p) => h("button", { onClick: p.disabled ? undefined : p.onSelect, label: p.label }, p.label)
    };
    const motion = { played: [], enter(el, kind) { motion.played.push(kind); }, stop() { } };
    let factory = null;
    vm.runInNewContext(source, { define: (_d, f) => { factory = f; }, Date, Promise });
    return { mod: factory(kit, motion), kit, motion, h };
}

function deal(extra) {
    return Object.assign({ id: 1, kind: "loan", from: "a", to: "b", by: "a", status: "offered", revision: 0, note: "", agreed: ["a"],
        terms: { kind: "loan", staff: 7, weeks: 4, wage_share: 60, fee: 2000000 } }, extra || {});
}

function room(deals, topics, me = "b") {
    return { room: { team_names: { 1: "Ferrari", 2: "McLaren" } }, link: { state: "up" }, topics: topics || [],
        live: { me, deals, members: [{ id: "a", name: "Alex", team: 1 }, { id: "b", name: "Sam", team: 2 }] } };
}

const { mod } = load();
const m = mod.model;
const ctx = (state) => m.ctxOf(state, { driver: (id) => ({ 7: "Oliver Bearman", 8: "Lando Norris" })[id] });
const look = (d, topics, me, pending, now) => {
    const s = room([d], topics, me);
    return m.view(m.book(s)[0], s, ctx(s), pending || null, now || 0);
};

test("no room or no deals gives an empty book, and other players' deals stay out", () => {
    assert.equal(m.book(null).length, 0);
    assert.equal(m.book({ room: null, live: null }).length, 0);
    assert.equal(m.book(room(undefined)).length, 0);
    assert.equal(m.book(room([deal({ from: "x", to: "y" })])).length, 0);
});

test("the room's book wins over an older topic", () => {
    const s = room([deal({ status: "declined" })], [{ topic: "deals.offer", at: 5, body: deal() }]);
    assert.equal(m.book(s)[0].status, "declined");
    assert.equal(m.book(room([], [{ topic: "deals.offer", at: 5, body: deal() }]))[0].at, 5);
    assert.equal(m.book(room([], [{ topic: "deals.book", body: { deals: [] } }])).length, 0);
});

test("the player's own team stands on the left and the driver with the team that gives", () => {
    const v = look(deal());
    assert.equal(v.left.teamName, "McLaren");
    assert.equal(v.left.driver, null);
    assert.equal(v.right.driver, "Oliver Bearman");
    const s = look(deal({ kind: "swap", terms: { give: 7, get: 8, cash: 0 } }));
    assert.equal(s.left.driver, "Lando Norris");
    assert.equal(s.right.driver, "Oliver Bearman");
});

test("every kind has its terms in words, with who pays", () => {
    const l = look(deal()).lines;
    assert.deepEqual(plain(l.map((x) => x.value)), ["4", "$2,000,000", "60%"]);
    assert.match(l[1].note, /McLaren pays Ferrari/);
    const swap = (cash) => look(deal({ kind: "swap", terms: { give: 7, get: 8, cash, effective_season: 2025 } })).lines;
    assert.match(swap(5)[0].note, /^Ferrari pays McLaren/);
    assert.match(swap(-5)[0].note, /^McLaren pays Ferrari/);
    assert.equal(swap(0)[1].value, "Season 2025");
    assert.match(look(deal({ kind: "engine_supply", terms: { season: 2025, fee_per_race: 9 } })).lines[1].note, /every race weekend/);
    assert.equal(look(deal({ kind: "design", terms: { design: 12, fee: 0 } })).lines[1].value, "Nothing");
    assert.equal(look(deal({ kind: "hire", terms: { staff: 7, salary: 100 } })).lines[1].value, "$100");
    assert.equal(look(deal({ kind: "reserve_loan", terms: { staff: 7, fee: 1 } })).lines[2].value, "100%");
    assert.equal(look(deal({ kind: "new_kind", terms: {} })).kind, "Deal");
});

test("both sides say what they give, and the list says which way it goes", () => {
    const v = look(deal());
    assert.equal(v.right.gives, "Oliver Bearman");
    assert.equal(v.left.gives, "$2,000,000 and 60% of the salary");
    const s = look(deal({ kind: "swap", terms: { give: 7, get: 8, cash: -5 } }));
    assert.equal(s.left.gives, "Lando Norris and $5");
    assert.equal(s.right.gives, "Oliver Bearman");
    const d = deal({ kind: "design", terms: { design: 12, fee: 0 } });
    assert.equal(look(d).left.gives, "Nothing");
    const state = room([d]);
    assert.equal(m.listNote(d, ctx(state)), "Design copy with Alex, Ferrari to McLaren");
    assert.equal(m.subject(d, ctx(state)).title, "Part design 12");
});

test("only the side that was asked can answer, the other can take it back", () => {
    assert.deepEqual(plain(look(deal()).can), { accept: true, decline: true, counter: true, withdraw: false });
    assert.deepEqual(plain(look(deal(), [], "a").can), { accept: false, decline: false, counter: false, withdraw: true });
    assert.deepEqual(plain(look(deal({ by: "b", revision: 1 })).can), { accept: false, decline: false, counter: false, withdraw: true });
    assert.ok(Object.values(look(deal({ status: "ready" })).can).every((x) => !x));
});

test("a sent answer is never shown as a result", () => {
    const v = look(deal(), [], "b", { answer: "accept", revision: 0 });
    assert.equal(v.phase.key, "sending");
    assert.equal(v.result, false);
    assert.equal(v.can.accept, false);
    assert.equal(look(deal(), [], "b", { answer: "accept", revision: 0, late: true }).can.accept, true);
});

test("accepted says the change is still to come, done only when applied", () => {
    const ready = look(deal({ status: "ready" })).phase;
    assert.equal(ready.word, "Accepted");
    assert.match(ready.line, /when the day moves on/);
    assert.match(look(deal({ status: "ready", kind: "engine_supply", terms: { season: 2026 } })).phase.line, /season 2026/);
    assert.equal(look(deal({ status: "applied" })).phase.word, "Deal done");
});

test("declined, taken back, expired and impossible each say why", () => {
    const no = [{ topic: "deals.decline", at: 1, body: deal({ status: "declined" }) }];
    assert.match(look(deal({ status: "declined" }), no, "a").phase.line, /^Sam said no/);
    assert.equal(look(deal({ status: "declined" }), no, "b").phase.word, "Taken back");
    assert.equal(look(deal({ status: "declined", closed_by: "b" })).phase.line, "You said no. Nothing changed.");
    assert.match(look(deal({ status: "declined" })).phase.line, /turned down or taken back/);
    assert.match(look(deal({ status: "expired" })).phase.line, /3 days/);
    const refused = (reason, summary) => look(deal({ status: "refused" }), [{ topic: "deals.applied", at: 1, body: { id: 1, status: "refused", reason, summary } }]).phase;
    assert.equal(refused("lineup").word, "No longer possible");
    assert.match(refused("lineup").line, /two race drivers/);
    assert.match(refused("else", "the team is full").line, /^The team is full\./);
    assert.match(look(deal({ status: "refused" })).phase.line, /could not make this deal/);
});

test("the time left comes from the offer, and is not made up without it", () => {
    const at = 1000 * HOUR;
    const t = (h) => look(deal(), [{ topic: "deals.offer", at, body: deal() }], "b", null, at + h * HOUR).time;
    assert.equal(t(1).text, "2 days left to answer");
    assert.equal(t(47).text, "25 hours left to answer");
    assert.equal(t(71).text, "1 hour left to answer");
    assert.match(t(71.5).text, /^Less than an hour/);
    assert.match(t(80).text, /^Time is up/);
    assert.equal(look(deal()).time.part, null);
    assert.equal(look(deal({ revision: 1, by: "a" }), [{ topic: "deals.offer", at, body: deal() }]).time.part, null, "an old offer's time is not the new one's");
    assert.equal(look(deal({ expires_at: 7200 }), [], "b", null, HOUR).time.text, "1 hour left to answer");
});

test("changing the terms stays inside the room's limits", () => {
    const d = deal();
    assert.equal(m.nudge(d, d.terms, "weeks", 1).weeks, 5);
    assert.equal(m.nudge(d, { weeks: 1 }, "weeks", -1).weeks, 1);
    assert.equal(m.nudge(d, { wage_share: 98 }, "wage_share", 1).wage_share, 100);
    assert.equal(m.nudge(d, { fee: 0 }, "fee", -1).fee, 0);
    assert.equal(m.nudge(deal({ kind: "swap" }), { cash: 0 }, "cash", -1).cash, -50000);
    assert.equal(m.nudge(d, d.terms, "staff", 1), d.terms);
    assert.equal(d.terms.weeks, 4);
});

function stage(state) {
    const env = load();
    const mounts = [];
    const timers = [];
    const sent = [];
    let watcher = null;
    let reply = () => Promise.resolve({ ok: true, reason: null });
    const timer = (list, ms, fn) => { const t = { ms, fn, remove() { const i = list.indexOf(t); if (i >= 0) list.splice(i, 1); } }; list.push(t); return t; };
    const std = {
        h: env.h, every: (ms, fn) => timer(timers, ms, fn), after: (ms, fn) => timer(timers, ms, fn),
        ui: { mount(area, C, props) {
            const e = { area, C, props, update(p) { Object.assign(e.props, p); }, remove() { const i = mounts.indexOf(e); if (i >= 0) mounts.splice(i, 1); } };
            mounts.push(e);
            return e;
        } },
        game: { require: () => Promise.reject(new Error("not here")), data: { get: (_c, _p, d) => d } }
    };
    const store = { get: () => state, watch(sel, fn) { watcher = () => fn(sel(state)); return () => { watcher = null; }; } };
    const act = { topic(a) { sent.push(plain(a)); return reply(a); } };
    const expand = (node, out) => {
        if (node === null || node === undefined || typeof node === "boolean") return;
        if (typeof node !== "object") { out.text.push(String(node)); return; }
        if (typeof node.type === "function") { expand(node.type(Object.assign({}, node.props, { children: node.children })), out); return; }
        if (typeof node.props.ref === "function") node.props.ref(out.els[out.n] || (out.els[out.n] = {}));
        out.n++;
        if (node.props.label) out.buttons[node.props.label] = node.props.onClick;
        else if (node.props.onClick) out.clicks.push(node.props.onClick);
        node.children.forEach((c) => expand(c, out));
    };
    const draw = (area) => {
        const e = mounts.find((x) => x.area === area);
        if (!e) return null;
        const out = { text: [], buttons: {}, clicks: [], n: 0, els: e.els || (e.els = []) };
        expand(e.C(e.props), out);
        out.text = out.text.join(" | ");
        return out;
    };
    const undo = env.mod.mount(std, store, act);
    return { env, mounts, timers, sent, draw, undo, set(next) { state = next; if (watcher) watcher(); }, reply(fn) { reply = fn; }, watched: () => !!watcher };
}

const settle = () => new Promise((r) => setTimeout(r, 0));

test("accepting asks first, waits for the room and only then says accepted", async () => {
    const s = stage(room([deal()]));
    assert.match(s.draw("hub.bottom-right").text, /Alex has an offer/);
    s.draw("hub.bottom-right").clicks[0]();
    assert.equal(s.draw("hub.bottom-right"), null);
    s.draw("hub").buttons.Accept();
    assert.equal(s.sent.length, 0);
    assert.match(s.draw("hub").text, /Accept this deal\?/);
    s.draw("hub").buttons.Confirm();
    assert.deepEqual(s.sent, [{ topic: "deals.accept", body: { id: 1 } }]);
    await settle();
    assert.match(s.draw("hub").text, /Sending your yes/);
    assert.doesNotMatch(s.draw("hub").text, /Accepted|Deal done/);
    s.set(room([deal({ status: "ready" })]));
    assert.match(s.draw("hub").text, /Accepted/);
    assert.ok(s.env.motion.played.includes("order-confirmed"));
    const before = s.env.motion.played.length;
    s.draw("hub");
    assert.equal(s.env.motion.played.length, before, "drawing again plays nothing");
    s.undo();
});

test("a refused answer says why and can be sent again", async () => {
    const s = stage(room([deal()]));
    s.reply(() => Promise.resolve({ ok: false, reason: "the deal is expired" }));
    s.env.mod.open(1);
    s.draw("hub").buttons.Decline();
    s.draw("hub").buttons.Confirm();
    await settle();
    assert.match(s.draw("hub").text, /the deal is expired/);
    assert.ok(s.draw("hub").buttons.Decline);
    s.undo();
});

test("a room that stays silent gives the buttons back", async () => {
    const s = stage(room([deal()]));
    s.env.mod.open(1);
    s.draw("hub").buttons.Accept();
    s.draw("hub").buttons.Confirm();
    await settle();
    s.timers.find((t) => t.ms === 15000).fn();
    assert.match(s.draw("hub").text, /hasn't confirmed it yet/);
    assert.ok(s.draw("hub").buttons.Accept);
    s.undo();
});

test("an offer that changes under an open question closes the question", () => {
    const s = stage(room([deal()]));
    s.env.mod.open(1);
    s.draw("hub").buttons.Accept();
    const old = s.draw("hub").buttons.Confirm;
    s.set(room([deal({ status: "expired" })]));
    old();
    assert.equal(s.sent.length, 0);
    assert.match(s.draw("hub").text, /Expired/);
    s.undo();
});

test("new terms go out as a counter with the whole set", async () => {
    const s = stage(room([deal()]));
    s.env.mod.open(1);
    s.draw("hub").buttons["Change the terms"]();
    assert.equal(s.draw("hub").buttons["Send these terms"], undefined);
    s.draw("hub").buttons.More();
    s.draw("hub").buttons["Send these terms"]();
    s.draw("hub").buttons.Confirm();
    assert.equal(s.sent[0].topic, "deals.counter");
    assert.deepEqual(s.sent[0].body.terms, { kind: "loan", staff: 7, weeks: 4, wage_share: 65, fee: 2000000 });
    await settle();
    s.set(room([deal({ by: "b", revision: 1 })]));
    assert.match(s.draw("hub").text, /Waiting for Alex/);
    assert.match(s.draw("hub").text, /days left/);
    s.undo();
});

test("the list has open and past deals, and a result shows on the hub once", () => {
    const s = stage(room([deal({ by: "b" }), deal({ id: 2, status: "expired" })]));
    s.env.mod.open();
    const text = s.draw("hub").text;
    assert.match(text, /Open \| 1/);
    assert.match(text, /Past \| 1/);
    s.draw("hub").buttons.Close();
    assert.match(s.draw("hub.bottom-right").text, /1 open/);
    s.set(room([deal({ by: "b", status: "applied" }), deal({ id: 2, status: "expired" })]));
    assert.match(s.draw("hub.bottom-right").text, /Deal done/);
    s.draw("hub.bottom-right").clicks[0]();
    s.draw("hub").buttons.Close();
    assert.equal(s.draw("hub.bottom-right"), null);
    s.undo();
});

test("without the room's book the topics alone bring an offer and its yes", async () => {
    const offer = { id: 1, topic: "deals.offer", at: 5, body: deal() };
    const s = stage(room(undefined, [offer]));
    s.env.mod.open(1);
    s.draw("hub").buttons.Accept();
    s.draw("hub").buttons.Confirm();
    await settle();
    s.draw("hub").buttons.Close();
    assert.equal(s.draw("hub.bottom-right"), null, "an answer on its way is not asked for again");
    s.set(room(undefined, [offer, { id: 2, topic: "deals.agreed", at: 6, body: deal({ status: "ready" }) }]));
    assert.match(s.draw("hub.bottom-right").text, /Accepted/);
    s.undo();
});

test("a lost link stops every answer", () => {
    const state = room([deal()]);
    state.link = { state: "down" };
    const s = stage(state);
    s.env.mod.open(1);
    assert.equal(s.draw("hub").buttons.Accept, undefined);
    assert.match(s.draw("hub").text, /reconnecting/);
    s.undo();
});

test("leaving the room removes everything", async () => {
    const s = stage(room([deal()]));
    s.env.mod.open(1);
    s.draw("hub").buttons.Accept();
    s.draw("hub").buttons.Confirm();
    await settle();
    s.undo();
    s.undo();
    assert.equal(s.mounts.length, 0);
    assert.equal(s.timers.length, 0);
    assert.equal(s.watched(), false);
    assert.equal(s.env.kit.users, 0);
    assert.equal(s.env.mod.open(1), false);
});
