import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import test from "node:test";
import vm from "node:vm";
import { fileURLToPath } from "node:url";
import { nativeModule, focusable } from "./native-module.mjs";

const here = path.dirname(fileURLToPath(import.meta.url));
const folder = path.join(here, "../ui/swofty/addons/swofty.f1m-multiplayer/mp");
const source = fs.readFileSync(path.join(folder, "menu.js"), "utf8");
const css = fs.readFileSync(path.join(folder, "menu.css"), "utf8");
const plain = (x) => JSON.parse(JSON.stringify(x));
const settle = () => new Promise((r) => setTimeout(r, 5));

const h = (nodeName, attributes, ...children) => ({ nodeName, attributes: attributes || {}, children: children.flat(), key: attributes?.key });
const text = (v) => (v && typeof v === "object" ? [v.attributes.text, v.attributes.over, v.attributes.sub, ...v.children.map(text)].filter(Boolean).join(" ") : v || "");

const kitSource = fs.readFileSync(path.join(folder, "kit.js"), "utf8");
const names = vm.runInNewContext("(" + /function names\([\s\S]*?\n    \}/.exec(kitSource)[0] + ")");

function load(document) {
    let factory = null;
    vm.runInNewContext(source, { define: (_deps, f) => { factory = f; }, Promise, setTimeout, clearTimeout, document });
    const named = (n) => Object.defineProperty(() => {}, "name", { value: n });
    const kit = { h, names, uses: 0, use: () => { kit.uses += 1; return () => { kit.uses -= 1; }; } };
    for (const n of ["Title", "State", "Text", "TeamMark", "Row", "PlayerName"]) kit[n] = named(n);
    return { lane: factory(kit, { enter() {}, stop() {} }, nativeModule(document)), kit };
}

const { model } = load().lane;

const room = (over = {}) => ({
    code: "F1-ABCD", name: "Sunday league", host: false, user: "b", team: 2, slot: "C:\\saves\\save7.sav",
    team_names: { 1: "Ferrari", 2: "McLaren" },
    members: [{ user: "a", name: "Alex", host: true, team: 1 }, { user: "b", name: "Bo", host: false, team: 2 }], ...over,
});
const member = (over) => ({ id: "a", name: "Alex", team: 1, host: true, spectator: false, connected: true, ready: false, blocked: null, live: null, ...over });
const live = (over = {}) => ({
    me: "b", members: [member(), member({ id: "b", name: "Bo", team: 2, host: false })],
    day: { date: "2026-03-10", waiting_for: ["a"], advancing: false }, race: null, paused: null, host_left: false, ...over,
});
const state = (over = {}) => ({ room: room(), link: { state: "live" }, live: live(), ...over });

test("the room's save is named without its folder or ending, and a strange name is refused", () => {
    assert.equal(model.slotOf(state()), "save7");
    assert.equal(model.slotOf({ room: { slot: "/a/b/save12.sav" } }), "save12");
    assert.equal(model.slotOf({ room: {}, launch: { slot: "save3" } }), "save3");
    assert.equal(model.slotOf({ room: { slot: "/a/b/save 1;x.sav" } }), null);
    assert.equal(model.slotOf({}), null);
    assert.equal(model.slotOf(null), null);
});

test("everyone in the room is listed with their team, before and after the game is connected", () => {
    const early = plain(model.people(state({ live: null })));
    assert.deepEqual(early.map((p) => [p.name, p.teamName, p.host, p.me]), [["Alex", "Ferrari", true, false], ["Bo", "McLaren", false, true]]);
    const now = plain(model.people(state({ live: live({ members: [member({ connected: false }), member({ id: "b", name: "Bo", team: null, host: false, ready: true })] }) })));
    assert.deepEqual(now.map((p) => [p.teamName, p.text]), [["Ferrari", "Away"], ["No team yet", "Ready"]]);
});

test("what the room waits for", () => {
    const title = (over) => model.waits(state(over)).title;
    assert.equal(title({}), "Waiting for Alex");
    assert.equal(title({ live: live({ day: { waiting_for: ["a", "b"] } }) }), "Waiting for you and Alex");
    const many = ["a", "c", "d", "e"].map((id, i) => member({ id, name: ["Alex", "Cy", "Di", "Ed"][i] }));
    assert.equal(title({ live: live({ members: many, day: { waiting_for: ["a", "c", "d", "e"] } }) }), "Waiting for Alex, Cy and 2 more");
    assert.equal(title({ live: live({ day: { waiting_for: [] } }) }), "Everyone is ready");
    assert.equal(title({ live: live({ host_left: true }) }), "Alex left");
    assert.equal(title({ live: live({ not_live: "x" }) }), "Waiting for Alex");
    assert.equal(title({ live: live({ not_live: "x", me: "a" }) }), "Waiting for you");
    assert.equal(title({ live: null, room: room({ slot: null }) }), "Waiting for Alex");
    assert.equal(title({ link: { state: "closed", why: "x" } }), "The room is closed");
});

test("the one next step: wait, open, or go back to the launcher", () => {
    const can = { canOpen: true };
    const save = { found: true, label: "22/12/2026 - 17:42", day: "2026-03-10" };
    assert.deepEqual(plain(model.step(state(), save, can)), { can: true, tone: "ready", label: "Continue the career", detail: "22/12/2026 - 17:42" });
    assert.equal(model.step(state({ room: room({ slot: null }), live: null }), null, can).label, "Wait for Alex to start the career");
    const hosting = room({ host: true, user: "a", slot: null });
    assert.match(model.step(state({ room: hosting, live: null }), null, can).label, /in the launcher$/);
    assert.equal(model.step(state({ link: { state: "closed" } }), save, can).can, false);
    const unnamed = state({ room: room({ slot: undefined, career: "c1" }), live: null });
    assert.equal(model.step(unnamed, null, can).label, "Continue the career");
    assert.equal(model.step(state(), { found: false }, can).can, false);
});

test("the room's own start is never doubled", () => {
    for (const s of ["pending", "opening"])
        assert.equal(model.step(state({ launch: { state: s, action: "load" } }), null, { canOpen: true }).can, false);
    assert.equal(model.step(state({ launch: { state: "pending", action: "create" } }), null, { canOpen: true }).label, "Starting the career");
    assert.equal(model.step(state(), null, { canOpen: true, opening: true }).can, false);
    const none = model.step(state(), { found: true, label: "22/12/2026" }, {});
    assert.equal(none.can, false);
    assert.match(none.detail, /Load Career: 22\/12\/2026/);
    const failed = model.step(state({ launch: { state: "failed", action: "load", why: "No answer." } }), null, { canOpen: true });
    assert.deepEqual([failed.can, failed.label, failed.detail], [true, "Try again", "No answer."]);
});

test("a host can't take the room back to an older day, a guest gets the day from the host", () => {
    const old = { found: true, label: "x", day: "2026-03-09" };
    assert.equal(model.step(state({ live: live({ me: "a" }) }), old, { canOpen: true }).can, false);
    assert.equal(model.step(state(), old, { canOpen: true }).can, true);
});

test("the game's other saves are told apart from the room's", () => {
    assert.match(model.otherSaves("save7", "save7", true), /room's career too/);
    assert.match(model.otherSaves("save7", "save1", true), /without the room's players/);
    assert.match(model.otherSaves("save7", "autosave", true), /autosave, not the room's save/);
    assert.doesNotMatch(model.otherSaves(null, "save1", true), /without/);
    assert.equal(model.otherSaves("save7", null, false), "Not part of the room");
});

const GAME = {
    "Save/Saves": { continueSlotName: "0" },
    "Save/Saves/0": { slotName: "save1" },
    "Save/Saves/1": { slotName: "save7", trackID: 3, day: [0, 0, 0, 0, 10, 3, 2026] },
};
const data = (watched = {}) => ({
    get: (c, p) => GAME[c.join("/")]?.[p],
    children: () => ["0", "1"],
    watch: (_c, _p, fn) => { watched.fn = fn; return { remove: () => { watched.removed = true; } }; },
});

test("the save list is read by the save's name, not its place", () => {
    const s = plain(model.readSave(data(), "save7", {}));
    assert.deepEqual(s, { found: true, label: "", day: "2026-03-10", track: 3, continues: "save1" });
    assert.equal(model.readSave(data(), "save9", {}).found, false);
    assert.equal(model.readSave({ get: () => undefined, children: () => [] }, "save9", {}).found, null);
});

function menuTree() {
    const FDiv = () => {};
    return h("div", { className: "MainMenu_root" },
        h("back", {}),
        h(FDiv, { rootClassName: "MainMenu_content" },
            h("div", { className: "MainMenu_leftBox" }, h("div", { className: "MainMenu_vBox spacing20 mainButtons" }, h("stock", {}))),
            h("div", { className: "MainMenu_rightBox" }, h("news", { rootClassName: "MainMenu_carousel" }), h("div", { className: "MainMenu_bottomRightDisplay" }))));
}

function rig(first, act) {
    const calls = { redraws: 0 };
    const watched = {};
    const watchers = [];
    let current = first;
    class Inner {
        constructor() { this.state = { currentSaveCtx: ["x"] }; }
        render() { return menuTree(); }
        forceUpdate() { calls.redraws += 1; this.tree = this.render({}, this.state); }
    }
    const stock = Inner.prototype.render;
    const Wrapper = focusable(Inner, h);
    const menu = new Inner();
    menu.base = {};
    menu.forceUpdate();
    calls.redraws = 0;
    const { lane, kit } = load({ getElementsByTagName: () => [{ _component: { _component: menu } }], getElementsByClassName: () => [] });
    const modules = {
        "project/modules/frontend/components/MainMenu": { MainMenu: Wrapper },
        "project/modules/frontend/components/FrontendTextureButton": { FrontendTextureButton: "tile" },
        "project/components/Texture": { Texture: "texture" },
        "project/utils/TrackUtil": { getTextureURLForTrackImage: (id) => "Tracks/" + id },
    };
    const warnings = [];
    const std = {
        screen: { view: "Frontend" }, preact: { Component: class {} }, log: { warn: (w) => warnings.push(w) },
        game: { require: (id) => Promise.resolve(modules[id] || null), data: data(watched) },
    };
    const store = {
        get: () => current,
        watch: (select, fn) => {
            const w = { select, fn, last: select(current) };
            watchers.push(w);
            return () => watchers.splice(watchers.indexOf(w), 1);
        },
    };
    const set = (next) => {
        current = next;
        for (const w of watchers.slice()) {
            const v = w.select(next);
            if (v !== w.last) { w.last = v; w.fn(v); }
        }
    };
    return { lane, kit, std, store, set, menu, Inner, stock, calls, watched, watchers, warnings, modules, off: () => lane.mount(std, store, act) };
}

const shape = (t) => JSON.stringify(t, (k, v) => (typeof v === "function" ? "fn" : v));
const entryOf = (t) => t.children.at(-1).children[0].children[0].children[0];

test("a player the room waits for never just reads as in the room", () => {
    const words = (over) => plain(model.people(state({ live: live(over) }))).map((p) => p.text);
    assert.deepEqual(words({ members: [member()] }), ["Working"]);
    assert.deepEqual(words({ members: [member()], race: { gate: { waiting_for: ["a"] } } }), ["Setting up"]);
    assert.deepEqual(words({ members: [member({ id: "z" })] }), ["In the room"]);
    assert.deepEqual(words({ members: [member({ connected: false })] }).includes("Working"), false);
});

test("the players the room waits for come first", () => {
    const members = ["a", "b", "c"].map((id) => member({ id, ready: id !== "c" }));
    const list = plain(model.people(state({ live: live({ members, day: { waiting_for: ["c"] } }) })));
    assert.deepEqual(list.map((p) => p.id + " " + p.text), ["c Working", "a Ready", "b Ready"]);
});

test("with a room the entry comes first in the game's own list, over the room's picture, and leaving puts everything back", async () => {
    const r = rig(state(), { openCareer: () => Promise.resolve({ ok: true }) });
    const stop = r.off();
    await settle();
    const t = r.menu.tree;
    assert.match(t.attributes.className, /f1m-menu-on/);
    assert.equal(t.children[1].key, "f1m-menu-picture");
    assert.equal(t.children[1].children[0].attributes.src, "Tracks/3");
    const e = entryOf(t);
    assert.equal(e.nodeName, "tile");
    assert.equal(e.attributes.defaultFocus, true);
    assert.match(text(e), /Multiplayer Career/);
    assert.match(text(e), /Sunday league, code F1-ABCD/);
    assert.match(text(e), /Continue the career/);
    const left = t.children[2].children[0].children[0].children;
    assert.deepEqual(plain(left.map((c) => c.key || c.nodeName)), ["f1m-menu-entry", "f1m-menu-other", "stock"]);
    assert.equal(t.children[2].children[1].children[0].key, "f1m-menu-room");
    assert.deepEqual(r.warnings, []);
    stop();
    assert.equal(r.Inner.prototype.render, r.stock);
    assert.equal(shape(r.menu.tree), shape(menuTree()));
    assert.equal(r.watchers.length, 0);
    assert.equal(r.watched.removed, true);
    assert.equal(r.kit.uses, 0);
});

test("without a room the menu is the game's own", async () => {
    const r = rig({ room: null });
    r.off();
    await settle();
    assert.equal(shape(r.menu.tree), shape(menuTree()));
    r.set(state());
    assert.equal(entryOf(r.menu.tree).key, "f1m-menu-entry");
    r.set({ room: null });
    assert.equal(shape(r.menu.tree), shape(menuTree()));
});

test("one press opens the room's save once, and a refusal is shown with another try", async () => {
    const asked = [];
    let answer;
    const r = rig(state(), { openCareer: (a) => { asked.push(plain(a)); return new Promise((ok) => { answer = ok; }); } });
    r.off();
    await settle();
    const press = entryOf(r.menu.tree).attributes.onSelect;
    press();
    press();
    await settle();
    assert.deepEqual(asked, [{ slot: "save7" }]);
    assert.equal(entryOf(r.menu.tree).attributes.disabled, true);
    answer({ ok: false, reason: "The save can't be read." });
    await settle();
    assert.match(text(entryOf(r.menu.tree)), /Try again The save can't be read\./);
    assert.equal(entryOf(r.menu.tree).attributes.disabled, false);
});

test("a menu that isn't the known one, a broken state or another view leaves the game's menu alone", async () => {
    const other = h("div", { className: "MainMenu_root" }, h("div", { className: "New" }));
    const before = shape(other);
    assert.equal(model.place(other, {}), other);
    assert.equal(shape(other), before);
    const r = rig(state({ room: { ...room(), name: { get x() { throw new Error("no"); } }, get code() { throw new Error("no"); } } }));
    r.store.watch = () => () => {};
    r.off();
    await settle();
    assert.equal(shape(r.menu.tree), shape(menuTree()));
    assert.equal(r.warnings.length, 1);
    const hub = rig(state());
    hub.std.screen.view = "TeamManagement";
    hub.off()();
    await settle();
    assert.equal(hub.Inner.prototype.render, hub.stock);
});

test("removed before the game's parts have loaded, it patches nothing", async () => {
    const r = rig(state());
    r.off()();
    await settle();
    assert.equal(r.Inner.prototype.render, r.stock);
    assert.equal(r.kit.uses, 0);
});

test("the stylesheet touches the game's menu only while the room is drawn, and fits Gameface", () => {
    assert.doesNotMatch(css, /display:\s*grid|var\([^)]*,|infinite/);
    for (const rule of css.replace(/\/\*[^]*?\*\//g, "").split("}").map((x) => x.split("{")[0].trim()).filter(Boolean))
        for (const s of rule.split(",")) assert.match(s.trim(), /^\.f1m-menu-/);
});
