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

const { loadRow } = addon();

test("the page names the Load Career row by the player's team, never by the slot file", () => {
    const room = { team: 3, team_names: { 3: "Red Bull Racing" }, slot: "C:/x/SaveGames/save2.sav" };
    assert.equal(loadRow(room), "the newest Red Bull Racing row");
    assert.ok(!loadRow(room).includes("save2"));
});

test("without a team yet the page asks for the newest row", () => {
    assert.equal(loadRow({ team: null, slot: "save2.sav" }), "the newest row");
    assert.equal(loadRow({}), "the newest row");
});
