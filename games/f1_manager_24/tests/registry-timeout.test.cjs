"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");

test("bound the registry read when Gameface never answers", async () => {
    let timeout;
    let aborted = false;
    class XHR {
        open() {}
        send() {}
        abort() { aborted = true; }
    }
    const api = {};
    const file = path.join(__dirname, "../core/lib/http.js");
    new Function("define", "XMLHttpRequest", "setTimeout", fs.readFileSync(file, "utf8"))(
        (_, factory) => factory(null, api, {}), XHR, fn => { timeout = fn; }
    );

    const read = api.readText("coui://ui/registry.json");
    assert.equal(typeof timeout, "function");
    timeout();
    await assert.rejects(read, /no reply/);
    assert.equal(aborted, true);
});
