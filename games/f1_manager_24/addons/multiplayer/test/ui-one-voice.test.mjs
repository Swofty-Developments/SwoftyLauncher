import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import test from "node:test";
import vm from "node:vm";
import { fileURLToPath } from "node:url";
import { createStage } from "./ui-rules-stage.mjs";

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, "../ui/swofty/addons/swofty.f1m-multiplayer");

// All the screens that are on, in one page with one copy of every file, as the frame loads them.
async function page(name, { off = "", setup = false } = {}) {
    const room = JSON.parse(fs.readFileSync(path.join(here, "rooms", name + ".json"), "utf8"));
    const stage = createStage({ room, screen: setup ? "other" : undefined });
    // The set-up before a session: in the race weekend's view, but not on the race screen.
    const screen = { current: "other", view: "RaceWeekend", weekend: "PreSession", covered: false, is: (id) => id === "other" };
    const std = setup ? Object.create(stage.std, { screen: { value: screen } }) : stage.std;
    const made = {};
    const load = (id) => {
        if (id in made)
            return made[id];
        let out = null;
        const file = path.join(root, "mp", id + ".js");
        stage.context.define = (deps, f) => { out = f(...deps.map((d) => load(d.replace("./", "")))); };
        vm.runInContext(fs.readFileSync(file, "utf8"), stage.context, { filename: file });
        return (made[id] = out);
    };
    stage.useStore(load("store"));
    const errors = [];
    const frame = load("index").create({ std, store: stage.store, act: stage.act, off: () => off, defer: (f) => f(), log: (l) => errors.push(l),
        load: (id, ok) => ok(load(id.replace("./mp/", ""))) });
    frame.sync(true);
    await stage.run(8000);
    const words = (prefix) => {
        const out = [];
        const walk = (n) => {
            if (n.nodeType === 1 && new RegExp("(^|\\s)" + prefix).test(String(n.className || "")))
                return out.push(n.textContent);
            (n.childNodes || []).forEach(walk);
        };
        walk(stage.document.body);
        return out.join(" ").trim();
    };
    const said = { link: words("f1m-link|mp-link"), waiting: words("f1m-wait") };
    frame.stop();
    return { said, errors, speakers: Object.keys(said).filter((k) => said[k]) };
}

const ROOMS = ["paused-host", "paused-player", "host-gone", "not-live-guest", "not-live-host"];

for (const name of ROOMS) {
    test(name + ": the link line says it", async () => {
        const p = await page(name);
        assert.deepEqual(p.errors, []);
        assert.deepEqual(p.speakers, ["link"], JSON.stringify(p.said));
    });
    test(name + " on the set-up screen: one of them says it, not both", async () => {
        const p = await page(name, { setup: true });
        assert.deepEqual(p.errors, []);
        assert.equal(p.speakers.length, 1, JSON.stringify(p.said));
    });
    test(name + " with the waiting band off: the link line says it on the set-up screen too", async () => {
        assert.deepEqual((await page(name, { off: "waiting", setup: true })).speakers, ["link"]);
    });
}

for (const name of ["session-start-host", "session-start-guest", "session-start-parts"])
    test(name + ": the waiting band says it alone", async () => {
        assert.deepEqual((await page(name, { setup: true })).speakers, ["waiting"]);
    });
