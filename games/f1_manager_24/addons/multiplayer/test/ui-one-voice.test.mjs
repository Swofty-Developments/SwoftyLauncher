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
async function page(name, off = "") {
    const room = JSON.parse(fs.readFileSync(path.join(here, "rooms", name + ".json"), "utf8"));
    const stage = createStage({ room });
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
    const frame = load("index").create({ std: stage.std, store: stage.store, act: stage.act, off: () => off, defer: (f) => f(), log: (l) => errors.push(l),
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

for (const name of ["paused-host", "paused-player", "host-gone", "not-live-guest", "not-live-host"])
    test(name + ": one explanation, not two", async () => {
        const p = await page(name);
        assert.deepEqual(p.errors, []);
        assert.equal(p.speakers.length, 1, JSON.stringify(p.said));
    });

test("host-gone with the waiting band off: the link line says it", async () => {
    assert.deepEqual((await page("host-gone", "waiting")).speakers, ["link"]);
});
