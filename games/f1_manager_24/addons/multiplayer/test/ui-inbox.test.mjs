import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import test from "node:test";
import vm from "node:vm";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const source = fs.readFileSync(path.join(here, "../ui/swofty/addons/swofty.f1m-multiplayer/mp/inbox.js"), "utf8");
const plain = (x) => JSON.parse(JSON.stringify(x));
const settle = async () => { for (let i = 0; i < 20; i++) await Promise.resolve(); };

function load(kit = {}, motion = {}, native = {}) {
    let factory = null;
    vm.runInNewContext(source, { define: (_deps, f) => { factory = f; }, Promise, Date, Symbol, console });
    return factory(kit, motion, native);
}

const m = load().model;
const room = (members, extra) => ({ room: { team_names: { 2: "McLaren", 4: "Mercedes" } }, live: Object.assign({ me: "me", members }, extra) });
const jo = (extra) => Object.assign({ id: "jo", name: "Jo", team: null, connected: true }, extra);

test("each kind of notice has one place, and what the room's screens already show has none", () => {
    const at = (kind, live, hub = true) => m.fromNotice({ id: 1, kind, text: "Something happened.", at: 5 }, { live }, hub)?.place ?? null;
    assert.equal(at("member"), "line");
    assert.equal(at("something_new"), "line");
    assert.equal(at("deadline"), "note");
    assert.equal(at("order_refused"), "note");
    assert.equal(at("signing"), "note");
    assert.equal(at("host_edit"), "mail");
    assert.equal(at("deal"), null, "the offer's own mail says it");
    assert.equal(at("race_control"), null);
    assert.equal(at("blocked"), null, "the link line says it");
    assert.equal(at("order_refused", {}, false), null, "the orders line says it");
    assert.equal(at("host", { host_left: true }), null);
    assert.equal(at("host", { host_left: false }), "line");
    assert.equal(at("paused", { paused: { member: "jo" } }), null);
    assert.equal(at("parts", { race: { gate: {} } }), null);
    assert.equal(at("constructor"), "line", "a kind named like an object member is unknown");
    assert.equal(m.fromNotice({ id: 1, kind: "deadline", text: "x".repeat(200), at: 5 }, {}).place, "mail", "a toast has no room for it");
});

test("joins, leaves, connection and team changes come from the players, never about yourself", () => {
    assert.deepEqual(plain(m.changes(room([]), room([jo()])).map(m.lineText)), ["Jo joined the room."]);
    assert.deepEqual(plain(m.changes(room([jo()]), room([])).map(m.lineText)), ["Jo left the room."]);
    assert.deepEqual(plain(m.changes(room([jo()]), room([jo({ connected: false })])).map(m.lineText)), ["Jo lost the connection."]);
    const took = m.changes(room([jo()]), room([jo({ team: 2 })]));
    assert.equal(took.length, 1);
    assert.equal(took[0].place, "note");
    assert.equal(took[0].title, "McLaren");
    assert.equal(took[0].text, "Jo takes over the team.");
    assert.equal(m.changes(room([jo({ team: 2 })]), room([jo({ team: 4 })]))[0].text, "Jo moved here from McLaren.");
    assert.equal(m.changes(room([]), room([jo({ team: 2 })])).length, 1, "joining with a team is one event");
    assert.equal(m.changes(room([]), room([{ id: "me", name: "Me", team: 2 }])).length, 0);
    assert.equal(m.changes(room([jo()]), { room: {}, live: null }).length, 0, "a lost room is not everyone leaving");
    assert.equal(m.changes(room([jo({ host: true })]), room([jo({ host: true, connected: false })])).length, 0);
});

test("the race banner tells people in a weekend, the teams screen tells teams in the hub", () => {
    const [joined] = m.changes(room([]), room([jo()]));
    const [took] = m.changes(room([jo()]), room([jo({ team: 2 })]));
    assert.deepEqual([m.told(joined, true), m.told(joined, false), m.told(took, true), m.told(took, false)], [true, false, false, true]);
});

test("a burst becomes one line, and someone who drops and is back says nothing", () => {
    const q = m.createQueue();
    const both = m.changes(room([]), room([jo(), { id: "ari", name: "Ari", connected: true }]));
    both.forEach((e) => q.add(e, 1000));
    assert.deepEqual(plain(q.next(1000)), { wait: 1200 });
    assert.equal(m.lineText(q.next(2200).event), "Jo and Ari joined the room.");
    assert.equal(q.next(2200), null);
    m.changes(room([jo()]), room([jo({ connected: false })])).forEach((e) => q.add(e, 3000));
    m.changes(room([jo({ connected: false })]), room([jo()])).forEach((e) => q.add(e, 3500));
    assert.equal(q.next(9000), null);
});

test("a burst of notes shows the last and counts the rest, notes go before lines, and a steady stream still shows", () => {
    const q = m.createQueue();
    q.add({ place: "line", group: "info", text: "quiet" }, 0);
    ["a", "b", "b", "c"].forEach((text, i) => q.add({ place: "note", group: "order_refused", title: "Order refused", text }, i));
    const first = q.next(5000).event;
    assert.equal(first.place, "note");
    assert.equal(m.noteText(first), "c And 2 more.");
    assert.equal(q.next(5000).event.text, "quiet");
    for (let t = 0; t <= 3000; t += 500) q.add({ place: "note", group: "g", title: "T", text: "t" + t }, t);
    assert.ok(q.next(3000).event, "it does not wait for ever");
    for (let i = 0; i < 9; i++) q.add({ place: "line", group: "l" + i, text: "l" + i }, 0);
    assert.equal(q.size(), 4);
    assert.equal(q.next(9000).event.text, "l5", "the oldest quiet lines are dropped");
});

test("host changes within a minute share one unread mail", () => {
    let t = 1e9;
    const box = m.createMails(() => t);
    const edit = (id, text, at) => box.tell({ id, group: "host_edit", title: "Your career changed", text, at });
    edit("n1", "Budget raised.", t);
    edit("n2", "Norris moved.", t + 20000);
    assert.equal(box.list().length, 1);
    assert.deepEqual(plain(box.list()[0].lines), ["Budget raised.", "Norris moved."]);
    assert.deepEqual(plain(box.counts()), { asks: 0, unread: 1 });
    box.read("n1");
    edit("n3", "One more.", t + 30000);
    assert.equal(box.list().length, 2, "a read mail is not changed behind your back");
    edit("n4", "Long ago.", t - 5000000);
    assert.equal(box.find("n4").read, true);
});

test("an offer asks twice where it matters, is sent once, and a refusal gives the buttons back", async () => {
    const box = m.createMails(() => 5);
    const sent = [];
    let result = { ok: false, reason: "The host is away." };
    box.put({ id: 9, subject: "Loan", actions: [{ id: "accept", label: "Accept", confirm: "Accept for sure?" }, { id: "decline", label: "Decline" }], onAction: (a) => { sent.push(a); return Promise.resolve(result); } });
    assert.equal(box.press("9", "accept"), false);
    assert.equal(box.find("9").armed, "accept");
    assert.equal(box.press("9", "accept"), true);
    assert.equal(box.press("9", "accept"), false, "busy");
    await settle();
    assert.equal(box.find("9").error, "The host is away.");
    assert.equal(box.counts().asks, 1);
    result = { ok: true };
    box.press("9", "accept");
    box.press("9", "accept");
    await settle();
    assert.equal(box.find("9").answer, "Answered: Accept.");
    assert.equal(box.counts().asks, 0);
    box.end("9", "Expired");
    assert.equal(box.find("9").ended, null, "an answered offer stays answered");
    assert.equal(box.press("9", "decline"), false);
    assert.deepEqual(sent, ["accept", "accept"]);
});

test("an offer that waits for an answer is never dropped for newer mail", () => {
    let t = 1;
    const box = m.createMails(() => ++t);
    box.put({ id: "ask", actions: [{ id: "accept", label: "Accept" }] });
    for (let i = 0; i < 60; i++) box.put({ id: "m" + i, lines: ["x"] });
    assert.equal(box.list().length, 40);
    assert.ok(box.find("ask"));
});

test("the tab keeps the game's own mark first", () => {
    const stock = { showNotification: true, notificationLabel: "3", modifiers: "mailNotification" };
    assert.equal(m.badge(stock, { unreadCount: 3 }, { asks: 0, unread: 0 }), stock);
    assert.equal(m.badge(stock, { unreadCount: 3 }, { asks: 0, unread: 2 }).notificationLabel, "5");
    assert.equal(m.badge(stock, { unreadCount: 3 }, { asks: 1, unread: 1 }).notificationLabel, "!");
    const must = { showNotification: true, notificationLabel: "!", modifiers: "" };
    assert.deepEqual(plain(m.badge(must, { unreadCount: 1, unrespondedCountDilemma: 1 }, { asks: 1, unread: 1 })), must);
});

test("mail that holds the career's day always opens first", () => {
    assert.equal(m.folderFor(undefined, false, 1), "room");
    assert.equal(m.folderFor(undefined, true, 1), "career");
    assert.equal(m.folderFor(["Mail", "4"], false, 1), "career");
    assert.equal(m.folderFor(undefined, false, 0), "career");
});

function world(viewName) {
    let now = 0;
    const log = { required: [], toasts: [], read: [], wraps: {}, mounts: [], errors: [], input: [], timers: [] };
    const removed = { wraps: 0 };
    const signal = { add: (f) => log.input.push(f), remove: (f) => log.input.splice(log.input.indexOf(f), 1) };
    const mods = {
        "project/utils/NotificationsService": { show: (...a) => log.toasts.push(a) },
        "common/components/InputIcon": { ControllerExclusiveInputIcon: function Icon() { } },
        "project/modules/teamManagement/TeamManagementHeader": { TeamManagementHeader: function Header() { } },
        "project/components/ContinueButtonContainer": { ContinueButtonContainer: function Continue() { } },
        "common/core/Focus": { onUnhandledInput: signal, getFocusable: () => null },
        "common/core/InputTypes": { InputName: { Thumb_Right_Press: "R3", Up: "Up", Down: "Down" } },
    };
    const only = (name, allowed) => new Proxy(allowed, { get(t, k) { if (k in t) return t[k]; throw new Error(name + "." + String(k) + " must not be used"); } });
    class Component { constructor(props) { this.props = props; this.state = {}; } forceUpdate() { } }
    const watches = new Set();
    const std = {
        h: (nodeName, attributes, ...children) => ({ nodeName, attributes, children }),
        preact: { Component },
        screen: { view: viewName },
        log: { info() { }, warn: (...a) => log.errors.push(a), error: (...a) => log.errors.push(a) },
        after(ms, fn) { const t = { at: now + ms, fn }; log.timers.push(t); return { remove() { log.timers = log.timers.filter((x) => x !== t); } }; },
        ui: { mount(area, C, props) { const e = { area, props }; log.mounts.push(e); return { remove() { log.mounts.splice(log.mounts.indexOf(e), 1); } }; } },
        game: only("std.game", {
            require: (id) => { log.required.push(id); return Promise.resolve(mods[id] || null); },
            data: only("std.game.data", {
                get: (c, p) => { log.read.push(c.concat(p).join("/")); return log.career?.[p] ?? 0; },
                watch: (c, p, fn) => { watches.add(fn); return { remove: () => watches.delete(fn) }; },
            }),
        }),
    };
    let onScreen = null;
    const native = {
        append: (v, c) => Object.assign({}, v, { children: v.children.concat([c]) }),
        create: () => ({
            wrap: (id, name, spec) => { log.wraps[name + (spec.inner ? ":inner" : "")] = spec; return { redraw() { } }; },
            watchScreen: (fn) => { onScreen = fn; },
            dialogOpen: () => false,
            remove: () => { removed.wraps += 1; },
        }),
    };
    const kit = { cls: (...a) => a.filter((x) => typeof x === "string").join(" "), use: () => () => { removed.kit = true; } };
    for (const n of ["Title", "Text", "Row", "Rule", "Button", "State", "TeamMark"]) kit[n] = function () { };
    let state = { room: { team_names: {} }, live: { me: "me", members: [] }, notices: [] };
    const watchers = new Set();
    const store = {
        get: () => state,
        watch(select, fn) { const w = { select, fn, v: select(state) }; watchers.add(w); return () => watchers.delete(w); },
        set(next) { state = Object.assign({}, state, next); for (const w of watchers) { const v = w.select(state); if (v !== w.v) { w.v = v; w.fn(v); } } },
    };
    const clock = { now: () => now };
    let factory = null;
    vm.runInNewContext(source, { define: (_d, f) => { factory = f; }, Promise, Date: clock, Symbol });
    const lane = factory(kit, { enter() { }, leave() { }, stop() { } }, native);
    const run = (ms) => {
        const end = now + ms;
        for (;;) {
            const t = log.timers.filter((x) => x.at <= end).sort((a, b) => a.at - b.at)[0];
            if (!t) break;
            log.timers = log.timers.filter((x) => x !== t);
            now = t.at;
            t.fn();
        }
        now = end;
    };
    return { lane, std, store, log, removed, run, watches, watchers, screen: (name) => onScreen({ name }) };
}

test("in the hub: a mail for a host change, a toast for a deadline, a line for a join, each in one place", async () => {
    const w = world("TeamManagement");
    const stop = w.lane.mount(w.std, w.store);
    await settle();
    w.store.set({ notices: [{ id: "1", kind: "host_edit", text: "Budget raised.", at: 0 }] });
    w.run(9000);
    assert.equal(w.log.toasts.length + w.log.mounts.length, 0);
    const tab = w.log.wraps.InboxNavTab.render({ attributes: { showNotification: false } }, { state: { unreadCount: 0 } });
    assert.equal(tab.attributes.notificationLabel, "1");
    w.store.set({ notices: [{ id: "2", kind: "deadline", text: "Settled.", at: 0 }] });
    w.run(2000);
    assert.deepEqual(w.log.toasts.map((t) => t[0]), ["Deadline passed"]);
    assert.equal(w.log.mounts.length, 0);
    w.store.set({ live: { me: "me", members: [{ id: "jo", name: "Jo", connected: true }] } });
    w.run(3000);
    assert.equal(w.log.mounts.length, 0, "it waits for the toast to go");
    w.run(4000);
    assert.equal(w.log.mounts[0].area, "hub.top");
    w.run(9000);
    assert.equal(w.log.mounts.length, 0);
    assert.equal(w.log.timers.length, 0, "nothing runs while nothing happens");
    assert.deepEqual(w.log.errors, []);
    stop();
});

test("the career is only read, and the day's own mail and Continue come first", async () => {
    const w = world("TeamManagement");
    const stop = w.lane.mount(w.std, w.store);
    await settle();
    w.lane.showMail({ id: "deal-4", subject: "Loan", lines: ["Jo offers a driver."], actions: [{ id: "accept", label: "Accept" }], onAction: () => ({ ok: true }) });
    const stock = { nodeName: "stock", attributes: {}, children: [] };
    const inbox = w.log.wraps.Inbox;
    const Room = inbox.render(stock, { props: {}, self: {} }).nodeName;
    assert.notEqual(Room, "stock");
    const screen = new Room({});
    screen.componentWillMount();
    const words = (v) => !v || typeof v !== "object" ? [] : [v.nodeName, ...(v.children || []).flat(9).flatMap(words)];
    const Continue = (await w.std.game.require("project/components/ContinueButtonContainer")).ContinueButtonContainer;
    assert.ok(words(screen.render()).includes(Continue), "the game's Continue stays on the room folder");
    w.log.career = { unrespondedCountDilemma: 1 };
    assert.ok(!words(screen.render()).includes(Continue), "Continue would lead back to this same screen");
    assert.equal(inbox.render(stock, { props: {}, self: {} }), stock);
    w.log.career = {};
    assert.equal(inbox.render(stock, { props: { context: ["Mail", "3"] }, self: {} }), stock);
    const allowed = ["project/utils/NotificationsService", "common/components/InputIcon", "project/modules/teamManagement/TeamManagementHeader", "project/components/ContinueButtonContainer", "common/core/Focus", "common/core/InputTypes"];
    assert.deepEqual(w.log.required.filter((id) => !allowed.includes(id)), []);
    assert.deepEqual([...new Set(w.log.read)].sort(), ["Mail/unreadCountAttention", "Mail/unrespondedCountDilemma"]);
    assert.doesNotMatch(source, /engine\.send|sendEvent|setValue|createContext|deleteContext|SendEmail|career\.mail|flow\./);
    assert.deepEqual(w.log.errors, []);
    stop();
});

test("in a race weekend there is no inbox: an offer is told once and nothing of the inbox is touched", async () => {
    const w = world("RaceWeekend");
    const stop = w.lane.mount(w.std, w.store);
    await settle();
    w.lane.showMail({ id: "deal-4", subject: "Loan", actions: [{ id: "accept", label: "Accept" }] });
    w.lane.showMail({ id: "deal-4", subject: "Loan", actions: [{ id: "accept", label: "Accept" }] });
    w.run(9000);
    assert.deepEqual(w.log.toasts.map((t) => t[0]), ["Loan"]);
    assert.deepEqual(Object.keys(w.log.wraps), []);
    stop();
});

test("leaving the room takes everything away", async () => {
    const w = world("TeamManagement");
    const stop = w.lane.mount(w.std, w.store);
    await settle();
    assert.equal(w.log.input.length, 1);
    w.store.set({ live: { me: "me", members: [{ id: "jo", name: "Jo", connected: true }] } });
    w.run(2000);
    assert.equal(w.log.mounts.length, 1);
    stop();
    assert.equal(w.log.mounts.length + w.log.timers.length + w.log.input.length + w.watches.size + w.watchers.size, 0);
    assert.equal(w.removed.wraps, 1);
    assert.equal(w.removed.kit, true);
    const early = world("TeamManagement");
    early.lane.mount(early.std, early.store)();
    await settle();
    assert.deepEqual(Object.keys(early.log.wraps), [], "gone before the game's modules arrived");
});

test("a broken room folder gives the game's inbox back", async () => {
    const w = world("TeamManagement");
    const stop = w.lane.mount(w.std, w.store);
    await settle();
    w.lane.showMail({ id: "x", subject: "X", actions: [{ id: "accept", label: "Accept" }] });
    const stock = { nodeName: "stock", attributes: {}, children: [] };
    const self = {};
    const Room = w.log.wraps.Inbox.render(stock, { props: {}, self }).nodeName;
    const screen = new Room({});
    screen.mail = () => { throw new Error("boom"); };
    screen.componentWillMount();
    screen.render();
    w.run(10);
    assert.equal(w.log.wraps.Inbox.render(stock, { props: {}, self }), stock);
    assert.equal(w.log.wraps.Inbox.render(stock, { props: {}, self: {} }), stock);
    stop();
});
