import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import test from "node:test";
import vm from "node:vm";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const source = fs.readFileSync(path.join(here, "../ui/swofty/addons/swofty.f1m-multiplayer/main.js"), "utf8");

function addon() {
    let factory = null;
    vm.runInNewContext(source, { define: (_deps, f) => { factory = f; }, Promise, setTimeout, clearTimeout });
    return factory();
}

const { isEscape, createToasts, dayLabel, playerState, chatEscapeGuard, notLiveLine, racesAsGuest, dayChoice, dayChoiceBlock } = addon();

test("only the Escape key counts as Escape in the chat field", () => {
    assert.equal(isEscape({ keyCode: 27 }), true);
    assert.equal(isEscape({ key: "Escape" }), true);
    assert.equal(isEscape({ keyCode: 13 }), false);
    assert.equal(isEscape({ key: "Enter" }), false);
    assert.equal(isEscape(null), false);
});

test("a day reads as day month year", () => {
    assert.equal(dayLabel("2026-12-15"), "15 Dec 2026");
    assert.equal(dayLabel("2027-01-03"), "3 Jan 2027");
    assert.equal(dayLabel("soon"), "soon");
});

test("a player's state: away, blocked, syncing, ready, working", () => {
    assert.equal(playerState({ day: null }, { connected: false }).text, "AWAY");
    assert.equal(playerState({ day: null }, { connected: true, blocked: "no track" }).text, "BLOCKED");
    assert.equal(playerState({ day: { advancing: true } }, { connected: true, ready: true }).text, "SYNCING");
    assert.equal(playerState({ day: { advancing: false } }, { connected: true, ready: true }).text, "READY");
    assert.equal(playerState({ day: { advancing: false } }, { connected: true, ready: false }).text, "WORKING");
});

test("toasts: kinds, default ttl, sticky ttl 0, dismiss, actions, and at most four kept", () => {
    let t = 1000;
    {
        const api = createToasts(() => t);
        const id = api.show({ kind: "fia", body: "Track limits, car 4" });
        api.show({ kind: "offer", body: "Loan a reserve driver?", ttl_ms: 0, id: "offer-1" });
        assert.equal(api.list().length, 2);
        t += 6500;
        const left = api.list();
        assert.equal(left.length, 1, "the default ttl is 6 s");
        assert.equal(left[0].id, "offer-1", "ttl 0 stays until dismissed");
        api.dismiss("offer-1");
        assert.equal(api.list().length, 0);
        assert.equal(typeof id, "string");
        for (let i = 0; i < 6; i++) api.show({ body: "n" + i, ttl_ms: 0 });
        assert.equal(api.list().length, 4, "at most four toasts are kept");
        api.show({ kind: "nope", body: "x", ttl_ms: 0 });
        assert.equal(api.list().at(-1).kind, "info", "an unknown kind is a notice");
        api.show({ actions: [{ id: "a", label: "one" }, { id: "b", label: "two" }, { id: "c", label: "three" }], ttl_ms: 0, id: "act" });
        assert.equal(api.list().find((x) => x.id === "act").actions.length, 2, "at most two actions");
    }
});

test("actions reach every listener with the toast id and action id, then the toast goes", () => {
    const api = createToasts(() => 0);
    const seen = [];
    const off = api.onAction((id, action) => seen.push([id, action]));
    api.onAction(() => { throw new Error("a broken listener"); });
    api.show({ id: "x1", kind: "chat", ttl_ms: 0, actions: [{ id: "reply", label: "reply" }] });
    api.act("x1", "reply");
    assert.deepEqual(seen, [["x1", "reply"]]);
    assert.equal(api.list().length, 0);
    off();
    api.show({ id: "x2", ttl_ms: 0 });
    api.act("x2", "none");
    assert.deepEqual(seen, [["x1", "reply"]], "an unsubscribed listener is not called");
});

test("Escape in the field is refused while it has the focus, and the hold covers the game's Cancel", () => {
    let t = 0;
    const g = chatEscapeGuard(() => t);
    assert.equal(g.blocks(true, true), true);
    g.escape();
    t += 300;
    assert.equal(g.blocks(true, false), true);
    t += 1000;
    assert.equal(g.blocks(true, false), false);
});

test("a room that isn't live yet says who it waits for and why", () => {
    const members = [{ id: "h", host: true }, { id: "m", host: false }];
    const why = "the host's game hasn't started the room's live session yet";
    const member = notLiveLine({ me: "m", members, not_live: why });
    assert.match(member, /^Waiting for the host's game to play the room live \(the host's game hasn't started/);
    assert.match(member, /Continue waits/);
    const host = notLiveLine({ me: "h", members, not_live: "the room has no key yet" });
    assert.equal(host, "Your game isn't playing the room live yet (the room has no key yet). Close the game and press Play on the room page.");
});

const older = { date: "2024-02-18", room_date: "2024-02-28", days: 10 };

test("an older day the host's game opened: the room's day comes first, and going back says what it costs", () => {
    const first = dayChoice({ older }, false);
    assert.equal(first.text, "Your game opened 18 Feb 2024. The room is on 28 Feb 2024.");
    assert.deepEqual(Array.from(first.actions, (a) => a.label), ["OPEN 28 FEB 2024", "GO BACK TO 18 FEB 2024"]);
    assert.equal(first.actions[1].act, undefined, "the first press only asks again");
    const asked = dayChoice({ older }, true);
    assert.equal(asked.text, "Go back to 18 Feb 2024? Everyone loses 10 days.");
    assert.deepEqual(Array.from(asked.actions, (a) => a.act), ["keep_day", "go_back"]);
    assert.match(dayChoice({ older: { ...older, days: 1 } }, true).text, /loses 1 day\.$/);
    assert.equal(dayChoice({ undo_back: "2024-02-28" }, false).actions[0].act, "undo_back");
    assert.equal(dayChoice({}, false), null);
});

test("going back takes two presses, and another older day asks from the start", () => {
    const acts = [];
    const c = { busy: null, askBack: null, act: (name) => acts.push(name) };
    const h = (tag, props, ...children) => ({ tag, props: props || {}, children: children.flat() });
    const buttons = (live) => dayChoiceBlock(h, c, live).children[1].children;
    buttons({ older })[1].props.onClick();
    assert.deepEqual(acts, []);
    assert.equal(buttons({ older: { ...older, date: "2024-02-19" } })[1].children[0], "GO BACK TO 19 FEB 2024");
    assert.equal(buttons({ older })[1].children[0], "GO BACK");
    buttons({ older })[1].props.onClick();
    assert.deepEqual(acts, ["go_back"]);
    assert.equal(c.askBack, null);
    assert.equal(dayChoiceBlock(h, c, {}), null);
});

test("only a player whose race runs in another's game has its radio answers hidden", () => {
    const race = { race: { session: "Race" } };
    assert.equal(racesAsGuest(race, { host: false }), true);
    assert.equal(racesAsGuest(race, { host: true }), false);
    assert.equal(racesAsGuest({ race: null }, { host: false }), false);
    assert.equal(racesAsGuest(null, null), false);
    const css = fs.readFileSync(path.join(here, "../ui/swofty/addons/swofty.f1m-multiplayer/main.css"), "utf8");
    assert.match(css, /\.f1m-mp-guest \.TeamCommSkin_buttons \{ display: none; \}/);
});

test("the race page has no orders of its own: those would change the guest's own game and never reach the host's", () => {
    assert.doesNotMatch(source, /"race\.control"/);
});

test("a guest's strategy says the car makes no planned stop by itself, and the host's doesn't", () => {
    const shown = (me, box) => {
        const lines = [];
        const layer = { appendChild: (el) => lines.push(el) };
        const document = {
            body: {},
            getElementById: () => layer,
            createElement: () => ({ style: {} }),
            querySelector: (q) => (q === ".StrategyDriverContent_root" && box ? { getBoundingClientRect: () => box } : null),
        };
        let factory = null;
        vm.runInNewContext(source, { define: (_deps, f) => { factory = f; }, Promise, setTimeout, clearTimeout, document });
        factory().paintStopLine({ race: {} }, me);
        return lines.map((l) => l.textContent);
    };
    const box = { left: 10, top: 90, height: 300 };
    const line = ["Your cars don't make their planned stops by themselves. Order each stop."];
    assert.deepEqual(shown({ host: false }, box), line);
    assert.deepEqual(shown({ host: true }, box), []);
    assert.deepEqual(shown({ host: false }, null), [], "nothing while no strategy is on screen");
});
