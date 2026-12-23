import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import test from "node:test";
import { fileURLToPath } from "node:url";
import { Note } from "./note-module.mjs";

const dir = path.join(path.dirname(fileURLToPath(import.meta.url)), "../ui/swofty/addons/swofty.f1m-multiplayer/mp");
const one = (title, said) => assert.deepEqual([...Note.pieces(title, said)], [said], title + ": " + said);
const LONG = "Alexander-Maximilian Featherston";

test("a text as wide as in the game's own bar takes the rows it took there", () => {
    one("Your career changed", "The host's game kept its own staff from your day, because the host changed");
    assert.equal(Note.pieces("Your career changed", "The host's game kept its own staff from your day, because the host changed the same staff. Look at your staff.").length, 2);
});

test("our own sentences fit whole beside their titles", () => {
    const parts = "Fit first: front wing on car 2 and 5 more.";
    for (const [title, said] of [
        ["The host's career is loading", "Set up your cars when it is in your game"],
        ["The host's career is loading", "It replaces what you changed here"],
        ["The room is waiting for you", "Finish here, go back and press the start button."],
        ["The room is waiting for you", parts],
        ["Order your pit stops", "Your cars don't make their planned stops by themselves."],
        [Note.about(LONG, " is due to stop next lap"), "No stop is ordered yet. Order it now."],
        ["Stewards' decision", LONG + ": 10 second penalty"],
        [LONG + " has new terms", "Driver loan. Open Deals on the room page."],
        ["Set-up", "You can't change the set-up during a session yet. Set the car up before the session starts."],
    ]) {
        assert.equal(Note.title(title), title);
        one(title, said);
    }
});

test("a long text is told whole, by sentences where they fit, and nothing is wider than two rows", () => {
    const said = "The host has been gone for 5 minutes, so Continue works in your game again. When the host is back, their career replaces the days you play alone. If the host opens the room again, join it with its new code.";
    const all = [...Note.pieces("The host", said)];
    assert.equal(all.join(" "), said);
    assert.equal(all[0], "The host has been gone for 5 minutes, so Continue works in your game again.");
    for (const part of all)
        assert.equal(Note.clip("The host", part), part);
    assert.deepEqual([...Note.pieces("The host", "")], []);
});

test("a cut is at the end of a word and says so, also for one endless word", () => {
    const cut = Note.clip("The room is waiting for you", "word, ".repeat(80));
    assert.match(cut, /^(word, )+word…$/);
    assert.match(Note.clip("The room", "x".repeat(400)), /^x+…$/);
    assert.match(Note.pieces("The room", "https://example.com/" + "x".repeat(400) + " Look at it.")[0], /…$/);
});

test("a title keeps what happened to a player with the longest name", () => {
    assert.equal(LONG.length, 32);
    for (const title of [LONG + " runs Aston Martin", LONG + " lost the connection", LONG + " has new terms"])
        assert.equal(Note.title(title), title);
    assert.equal(Note.about("Max Verstappen", " is due to stop next lap"), "Max Verstappen is due to stop next lap");
    assert.match(Note.about(LONG, " is due to stop next lap"), /^Alexander-.*… is due to stop next lap$/);
    assert.match(Note.name("W".repeat(32)), /^W+…$/);
    assert.ok(Note.fits(Note.name("W".repeat(32)) + " lost the connection"));
});

test("only our own text changes the bar around it", () => {
    const el = (className, parentElement) => ({ className, parentElement, style: {} });
    const outside = el("NotificationContainer_inner", null);
    const root = el("Notification_root Yellow", outside);
    const content = el("Notification_content Yellow", el("Notification_body Yellow", root));
    const title = content.firstElementChild = el("Notification_title Yellow", content);
    const body = el("Notification_footer_body Yellow", el("Notification_footer Yellow", content));
    const icon = body.nextElementSibling = el("Notification_footer_iconContainer Yellow", body.parentElement);
    const made = Note.description((type, props, said) => ({ type, props, said }), "Hello.").description;
    assert.deepEqual([made.type, made.said, made.props.style.color], ["div", "Hello.", "#F7F4F1"]);
    made.props.ref(el("", el("Notification_description", body)));
    assert.deepEqual([root.style.maxHeight, title.style.maxWidth, body.style.paddingRight, icon.style.display], ["12rem", "25.5555555556rem", "1.1111111111rem", "none"]);
    assert.deepEqual(outside.style, {});
    made.props.ref(null);
    made.props.ref(el("", null));
});

test("every toast of ours goes through the one piece that makes it readable", () => {
    for (const file of fs.readdirSync(dir).filter((f) => f.endsWith(".js") && f !== "note.js"))
        assert.doesNotMatch(fs.readFileSync(path.join(dir, file), "utf8"), /(undefined,|description:|\?) \{ description:/, file);
});
