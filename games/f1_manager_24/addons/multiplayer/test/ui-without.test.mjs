import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import test from "node:test";
import vm from "node:vm";
import { fileURLToPath } from "node:url";
import { createStage } from "./ui-rules-stage.mjs";

const here = path.dirname(fileURLToPath(import.meta.url));
const mp = path.join(here, "../ui/swofty/addons/swofty.f1m-multiplayer/mp");
const NAMES = { Cancel: "UI_Cancel", Select: "UI_Select", Thumb_Right_Press: "R3" };

async function world({ room = "paused-player", screen, change, answer = { ok: true } } = {}) {
    const doc = JSON.parse(fs.readFileSync(path.join(here, "rooms", room + ".json"), "utf8"));
    if (change)
        change(doc.doc.live);
    const stage = createStage({ room: doc, screen });
    const made = {};
    const load = (n) => {
        if (n in made)
            return made[n];
        let out = null;
        stage.context.define = (deps, f) => { out = f(...deps.map((d) => load(d.replace("./", "")))); };
        vm.runInContext(fs.readFileSync(path.join(mp, n + ".js"), "utf8"), stage.context, { filename: n });
        return (made[n] = out);
    };
    stage.useStore(load("store"));
    const blockers = new Set();
    const parts = { "common/core/Input": { onShouldBlockInput: { add: (f) => blockers.add(f), remove: (f) => blockers.delete(f) } }, "common/core/InputTypes": { InputName: NAMES } };
    const game = Object.assign({}, stage.std.game, { require: (n) => Promise.resolve(parts[n] || null) });
    const sent = [];
    const act = Object.assign({}, stage.act, { advance: (a) => { sent.push(JSON.parse(JSON.stringify(a))); return Promise.resolve(answer); } });
    const before = stage.left();
    const undo = load("without").mount(Object.create(stage.std, { game: { value: game } }), stage.store, act);
    const all = (cls, n = stage.document.body, out = []) => {
        if (n.nodeType === 1 && (" " + n.className + " ").includes(" " + cls + " "))
            out.push(n);
        (n.childNodes || []).forEach((c) => all(cls, c, out));
        return out;
    };
    return {
        stage, sent, undo, before, blockers,
        labels: () => all("mp-button").map((b) => b.textContent),
        text: () => all("f1m-without").map((b) => b.textContent).join(" "),
        async click(label) { all("mp-button").find((b) => b.textContent.includes(label)).click(); await stage.run(50); },
        async press(name) {
            const took = [true, false].map((down) => [...blockers].map((f) => f({ inputName: name, button: { isPressed: () => down } })).some(Boolean));
            await stage.run(50);
            return took;
        },
    };
}

for (const screen of ["hub", "other", "weekend"])
    test("the host can go on without a paused player on the screen " + screen + ", after a second yes", async () => {
        const w = await world({ screen });
        await w.stage.run(3000);
        assert.deepEqual(w.labels(), [], "the line above comes first");
        await w.stage.run(2000);
        assert.equal(w.labels().length, 1);
        await w.click("Go on without Sky");
        assert.deepEqual(w.sent, []);
        assert.match(w.text(), /Go on without Sky\?/);
        await w.click("Go on without Sky");
        assert.deepEqual(w.sent, [{ without: ["u-sky"] }]);
        w.undo();
        await w.stage.run(1000);
        assert.deepEqual(w.stage.left(), w.before);
    });

test("a controller asks, takes back and confirms, and the game gets none of those buttons", async () => {
    const w = await world();
    await w.stage.run(5000);
    assert.deepEqual(await w.press("UI_Select"), [false, false], "without the question they are the game's");
    assert.deepEqual(await w.press("R3"), [true, true]);
    assert.match(w.text(), /Wait$/);
    await w.press("UI_Cancel");
    assert.doesNotMatch(w.text(), /Wait$/);
    assert.deepEqual(w.sent, []);
    await w.press("R3");
    await w.press("UI_Select");
    assert.deepEqual(w.sent, [{ without: ["u-sky"] }]);
    w.undo();
    assert.equal(w.blockers.size, 0);
});

test("a question nobody answers goes away, and so does everything when the player is back", async () => {
    const w = await world();
    await w.stage.run(5000);
    await w.click("Go on without");
    await w.stage.run(13000);
    assert.deepEqual([w.labels().length, w.sent.length], [1, 0]);
    w.stage.set(JSON.parse(fs.readFileSync(path.join(here, "rooms", "host-waiting.json"), "utf8")));
    await w.stage.run(1000);
    assert.equal(w.text(), "");
    assert.deepEqual(await w.press("R3"), [false, false]);
});

test("a refusal is said, and the button comes back", async () => {
    const w = await world({ answer: { ok: false, reason: "Sky is back already." } });
    await w.stage.run(5000);
    await w.click("Go on without");
    await w.click("Go on without Sky");
    assert.match(w.text(), /Sky is back already\./);
    assert.equal(w.labels().length, 1);
});

test("guests, and a host whose own game is the one, get no button", async () => {
    for (const change of [(l) => { l.me = "u-ash"; }, (l) => { l.paused.member = l.me; }, (l) => { l.host_left = true; }, (l) => { l.race = { gate: { session: "Race", waiting_for: [], ready: [], parts: [], can_start_without: [] } }; }]) {
        const w = await world({ change });
        await w.stage.run(6000);
        assert.equal(w.text(), "");
        w.undo();
    }
});
