import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import test from "node:test";
import vm from "node:vm";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const dir = path.join(here, "../ui/swofty/addons/swofty.f1m-multiplayer/mp");
const source = fs.readFileSync(path.join(dir, "kit.js"), "utf8");
const css = fs.readFileSync(path.join(dir, "kit.css"), "utf8");

function h(type, attributes, ...children) {
    const flat = children.flat(Infinity).filter((c) => typeof c !== "boolean" && c !== null && c !== undefined);
    if (typeof type === "function")
        return type.stock ? { type: type.stock, props: attributes, children: flat } : type(Object.assign({ children: flat }, attributes));
    return { type, props: attributes || {}, children: flat };
}

function kit({ body = {}, modules = {} } = {}) {
    let Kit = null;
    const document = { body: { style: { getPropertyValue: (n) => body[n] || "" } } };
    vm.runInNewContext(source, { define: (_d, f) => { Kit = f(); }, document, Promise });
    const log = { css: 0, removed: 0 };
    const std = {
        h,
        css: () => { log.css += 1; return { remove: () => { log.removed += 1; } }; },
        game: { require: (p) => modules[p] ? Promise.resolve(modules[p]) : Promise.reject(new Error("no " + p)) },
    };
    return { Kit, std, log };
}

function stock(name) {
    const f = function () { };
    f.stock = name;
    return f;
}

const GAME = {
    "project/components/SimpleButton": { SimpleButton: stock("SimpleButton") },
    "project/components/TeamLogo": { TeamLogo: stock("TeamLogo"), TeamLogoSmall: stock("TeamLogoSmall"), TeamLogoBig: stock("TeamLogoBig") },
};

class Behaviour {
    render(props) {
        return { type: "div", attributes: { className: props.rootClassName }, children: props.children };
    }
}
GAME["common/components/ButtonBehaviour"] = { ButtonBehaviour: Behaviour };
GAME["common/components/Focusable"] = { decorate: (type) => Object.assign(stock("PickRow"), { type }) };

function find(node, test) {
    if (!node || typeof node !== "object")
        return null;
    if (test(node))
        return node;
    for (const c of node.children) {
        const hit = find(c, test);
        if (hit)
            return hit;
    }
    return null;
}
const has = (name) => (n) => String(n.props && n.props.className || "").split(" ").includes(name);
const words = (n) => typeof n === "object" ? n.children.map(words).join(" ") : String(n);

test("every stock team colour, black and white read on the game's background and under their ink", () => {
    const { Kit } = kit();
    const seen = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10].map((t) => Kit.teamColour(t)).concat(["#000000", "#FFFFFF", "#00004F", "#777777"].map(Kit.model.shades));
    for (const c of seen) {
        assert.ok(Kit.model.contrast(c.text, "#15151E") >= 4.5, "text of " + c.fill);
        assert.ok(Kit.model.contrast(c.ink, c.fill) >= 4, "ink on " + c.fill);
    }
    assert.equal(Kit.teamColour(4).text, "#27F4D2", "a light colour stays as it is");
});

test("a colour the game set on the page wins over the stock one", () => {
    const { Kit } = kit({ body: { "--team32": "#101010", "--team1": "#00FF00" } });
    assert.equal(Kit.teamColour(1).fill, "#00FF00");
    assert.equal(Kit.teamColour(32).fill, "#101010");
    assert.equal(Kit.teamColour(null).fill, "#F7F4F1");
    assert.equal(Kit.teamVar(32), "var(--team32)");
    assert.equal(Kit.teamVar(99), "var(--mp-idle)", "no such variable, so not a transparent line");
});

test("cls joins strings, lists and conditions", () => {
    const { Kit } = kit();
    assert.equal(Kit.cls("a", null, ["b", { c: 1, d: 0 }], false), "a b c");
});

test("the stylesheet is loaded once and removed with the last user", () => {
    const { Kit, std, log } = kit({ modules: GAME });
    const a = Kit.use(std);
    const b = Kit.use(std);
    a();
    a();
    assert.deepEqual(log, { css: 1, removed: 0 });
    b();
    assert.deepEqual(log, { css: 1, removed: 1 });
    Kit.use(std)();
    assert.deepEqual(log, { css: 2, removed: 2 });
});

test("buttons and logos draw before the game's components are there and with them after", async () => {
    const { Kit, std } = kit({ modules: GAME });
    Kit.use(std);
    let pressed = 0;
    const button = () => Kit.h(Kit.Button, { label: "Ready", onSelect: () => { pressed += 1; } });
    const early = find(button(), has("SimpleButton_root"));
    early.props.onClick();
    assert.equal(pressed, 1);
    assert.equal(Kit.h(Kit.TeamMark, { team: 1 }).children.length, 0);
    assert.equal(await Kit.ready(), true);
    const late = find(button(), (n) => n.type === "SimpleButton");
    assert.equal(late.props.focusable, false, "never takes the game's focus by itself");
    late.props.onSelect();
    assert.equal(pressed, 2);
    assert.equal(Kit.h(Kit.TeamMark, { team: 1 }).children[0].type, "TeamLogoSmall");
    assert.equal(Kit.h(Kit.TeamMark, { team: 1, size: "xl" }).children[0].type, "TeamLogo");
    assert.equal(Kit.h(Kit.TeamMark, { team: 1, size: "full" }).children[0].type, "TeamLogoBig");
});

test("a missing game component leaves a working kit", async () => {
    const { Kit, std } = kit();
    Kit.use(std);
    assert.equal(await Kit.ready(), false);
    assert.ok(find(Kit.h(Kit.Button, { label: "Leave" }), has("SimpleButton_root")));
    assert.equal(Kit.h(Kit.TeamMark, { team: 1 }).children.length, 0);
});

test("a disabled button does nothing and says why", () => {
    const { Kit, std } = kit();
    Kit.use(std);
    let pressed = 0;
    const b = Kit.h(Kit.Button, { label: "Start", disabled: true, why: "Alex isn't ready", onSelect: () => { pressed += 1; } });
    find(b, has("SimpleButton_root")).props.onClick();
    assert.equal(pressed, 0);
    assert.match(words(b), /Alex isn't ready/);
});

test("a row shows the player, the state in words and only reacts when it can be picked", () => {
    const { Kit, std } = kit();
    Kit.use(std);
    let picked = null;
    const name = Kit.h(Kit.PlayerName, { name: "Alex", me: true, host: true });
    const row = Kit.h(Kit.Row, { team: 2, title: name, state: "waiting", stateText: "Working", userData: 7, onSelect: (d) => { picked = d; } });
    assert.equal(words(row).replace(/\s+/g, " ").trim(), "Alex you, host Working");
    assert.ok(find(row, has("mp-tone-waiting")));
    row.props.onClick();
    assert.equal(picked, 7);
    assert.equal(Kit.h(Kit.Row, { title: "x", disabled: true, onSelect() { } }).props.onClick, undefined);
});

test("a row that can be picked is the game's own pressable, focusable only when asked", async () => {
    const { Kit, std } = kit({ modules: GAME });
    Kit.use(std);
    await Kit.ready();
    let picked = null;
    const ref = () => { };
    const row = Kit.h(Kit.Row, { title: "Alex", focus: true, end: "x", elRef: ref, style: { width: "1vh" }, userData: 3, onSelect: (d) => { picked = d; } });
    assert.equal(row.type, "PickRow");
    assert.equal(row.props.focusable, true);
    row.props.onSelect();
    assert.equal(picked, 3);
    let halted = 0;
    find(row, has("mp-row-end")).props.onClick({ stopPropagation: () => { halted += 1; } });
    assert.equal(halted, 1, "a button at the end of a row doesn't pick the row");
    assert.equal(Kit.h(Kit.Row, { title: "Alex", onSelect() { } }).props.focusable, false);
    assert.equal(Kit.h(Kit.Row, { title: "Alex" }).type, "div");
});

test("a title wraps by word, with the last name or the count kept with its and", () => {
    const { Kit, std } = kit();
    Kit.use(std);
    const drawn = (t) => find(Kit.h(Kit.Title, {}, t), has("mp-title-text")).children.map(words);
    assert.deepEqual(drawn("Waiting for you, Quinn and Sky"), ["Waiting", "for", "you,", "Quinn", "and Sky"]);
    assert.deepEqual(drawn("Waiting for Alex, Sam and 4 more"), ["Waiting", "for", "Alex,", "Sam", "and 4 more"]);
    assert.deepEqual(drawn("Waiting for Alex"), ["Waiting for Alex"]);
    assert.deepEqual(drawn("You and Sam, wait"), ["You and Sam, wait"]);
    assert.match(css, /\.mp-title-part \{ max-width: 100%;[^}]*overflow-wrap: break-word; \}/, "a very long name can still break");
});

test("a title with a width takes the largest size that needs at most two lines", () => {
    const { Kit, std } = kit();
    Kit.use(std);
    const fit = Kit.model.fitTitle;
    assert.equal(fit("Waiting for Ash, Quinn and Sky", "l", 52), "l");
    assert.equal(fit("Waiting for Ash, Quinn and Sky", "l", 36), "m");
    assert.equal(fit("Waiting for Alexandria Featherstonehaugh and WWWWWWWWWWWWWWWWWWWWWWWW", "l", 52), "s");
    assert.equal(fit("Race day", "hero", 118), "hero");
    assert.equal(fit("Waiting for Ash, Quinn and 4 more", "xl", 70), "l", "a line that only just fits takes the smaller size");
    assert.equal(fit("Waiting for Ash, Quinn and Sky", "l"), "l", "no width, no change");
    const title = Kit.h(Kit.Title, { size: "l", width: 36 }, "Waiting for Ash, Quinn and Sky");
    assert.ok(has("mp-title-m")(title));
});

test("names read as a sentence at every count", () => {
    const { Kit } = kit();
    const all = ["Alex", "Sam", "Kim", "Jo", "Pat"];
    assert.deepEqual([0, 1, 2, 3, 4, 5].map((n) => Kit.names(all.slice(0, n))),
        ["", "Alex", "Alex and Sam", "Alex, Sam and Kim", "Alex, Sam and 2 more", "Alex, Sam and 3 more"]);
    assert.equal(Kit.names(all, 1), "Alex and 4 more");
    assert.equal(Kit.names(all.slice(0, 3), 2), "Alex and 2 more");
});

test("the rule's mark moves by whole steps and fills by share, inside its ends", () => {
    const { Kit } = kit();
    const m = (p) => ({ ...Kit.model.markStyle(p) });
    assert.deepEqual(m({ at: 2, of: 4 }), { width: "25%", transform: "translateX(200%)" });
    assert.equal(m({ at: 9, of: 4 }).transform, "translateX(300%)");
    assert.equal(m({ value: 1.7 }).transform, "scaleX(1)");
    assert.equal(m({ value: "x", upright: true }).transform, "scaleY(0)");
    assert.equal(Kit.model.markStyle({}), null);
});

test("equal styles are the same object, so a redraw keeps what an animation set", () => {
    const { Kit, std } = kit();
    Kit.use(std);
    const draw = () => Kit.h(Kit.Title, { team: 3, style: { marginTop: "1vh" } }, "Hi");
    assert.ok(draw().props.style);
    assert.equal(draw().props.style, draw().props.style);
    assert.equal(find(draw(), has("mp-title-text")).props.style, find(draw(), has("mp-title-text")).props.style);
});

test("a label reaches the game's translator as literal text, its own keys as they are", () => {
    const { Kit } = kit();
    assert.equal(Kit.model.gameText("I'm ready"), "[STRING_LITERAL:Value=|I'm ready|]");
    assert.equal(Kit.model.gameText("[Alex] | x"), "[STRING_LITERAL:Value=|[Alex] / x|]");
    assert.equal(Kit.model.gameText("[SETTINGS]"), "[SETTINGS]");
    assert.equal(Kit.model.gameText(null), "");
});

test("the stylesheet keeps to what the game's UI engine can draw, and to the style rules", () => {
    assert.doesNotMatch(css, /display:\s*grid|var\([^()]*,|infinite|\bgap:/);
    assert.doesNotMatch(css, /border-radius:\s*[1-9]/);
    for (const m of css.matchAll(/--mp-(?:size|text)-[a-z]+:\s*([\d.]+)vh/g))
        assert.ok(Number(m[1]) >= 1.6, m[0]);
    const { Kit } = kit();
    for (const tone of Kit.TONES)
        for (const kind of ["tone", "fill", "icon"])
            assert.ok(css.includes(".mp-" + kind + "-" + tone + " "), kind + " " + tone);
});
