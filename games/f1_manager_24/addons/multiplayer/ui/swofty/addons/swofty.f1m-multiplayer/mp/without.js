// The host's way on while the room is paused for another player's game: under the connection line, on every screen of the
// career and the weekend. It asks once more before it does it. The only place that offers this.
define(["./kit"], function (Kit) {
    "use strict";

    var INPUT = "common/core/Input";
    var INPUT_TYPES = "common/core/InputTypes";
    var ICON = "common/components/InputIcon";
    // The line above needs its time first, and a question nobody answers goes away.
    var SHOW_MS = 4000;
    var ASK_MS = 12000;
    var SAID_MS = 8000;

    // The player the host can go on without, or null.
    function waitsFor(state) {
        var live = state && state.live;
        var paused = live && live.paused;
        var host = !!live && (live.members || []).some(function (m) { return m.id === live.me && m.host; });
        if (!host || live.host_left || live.not_live || !paused || !paused.member || paused.member === live.me)
            return null;
        // With a session start open the room takes this for that start only and stays paused.
        if (live.race && live.race.gate)
            return null;
        if (state.link && (state.link.state === "closed" || state.link.state === "down"))
            return null;
        var member = (live.members || []).filter(function (m) { return m.id === paused.member; })[0];
        return { id: paused.member, name: String(paused.name || (member && member.name) || "this player") };
    }

    function isPress(e) {
        return !e.button || typeof e.button.isPressed !== "function" || e.button.isPressed();
    }

    function mount(std, store, act) {
        var screen = std.screen;
        if (!screen || screen.view === "Frontend" || !act || typeof act.advance !== "function")
            return function () { };
        var h = Kit.h;
        var release = Kit.use(std);
        var gone = false;
        var undo = [];
        var names = null;
        var icon = null;
        var player = null;
        var shown = false;
        var asking = false;
        var busy = false;
        var said = null;
        var held = null;
        var timers = {};

        function clear(name) {
            clearTimeout(timers[name]);
            delete timers[name];
        }

        function later(name, ms, fn) {
            clear(name);
            timers[name] = setTimeout(function () {
                delete timers[name];
                fn();
                draw();
            }, ms);
        }

        function ask() {
            if (busy)
                return;
            said = null;
            asking = true;
            later("ask", ASK_MS, function () { asking = false; });
            draw();
        }

        function wait() {
            clear("ask");
            asking = false;
            draw();
        }

        function go() {
            if (busy || !player)
                return;
            clear("ask");
            asking = false;
            busy = true;
            draw();
            var done = function (r) {
                if (gone)
                    return;
                busy = false;
                if (!r || !r.ok) {
                    said = String((r && r.reason) || "The room didn't take it. Try again.");
                    later("said", SAID_MS, function () { said = null; });
                }
                draw();
            };
            Promise.resolve(act.advance({ without: [player.id] })).then(done, function () { done(null); });
        }

        function Way(props) {
            var p = props.player;
            if (!p)
                return null;
            var hint = function (name) {
                return icon && names ? h(icon, { rootClassName: "f1m-without-key", inputName: names[name] }) : null;
            };
            var choice = function (key, input, label, kind, onSelect) {
                return h("div", { key: key, className: "f1m-without-choice" }, hint(input), h(Kit.Button, { label: label, kind: kind, disabled: props.busy, onSelect: onSelect }));
            };
            return h("div", { className: "f1m-without" },
                props.asking || props.said ? h("div", { key: "say", className: Kit.cls("f1m-without-say", props.said && "mp-tone-lost") }, props.said || "Go on without " + p.name + "? " + p.name + " stays in the room, but misses everything until their game works again.") : null,
                h("div", { key: "do", className: "f1m-without-do" }, props.asking
                    ? [choice("yes", "Select", "Go on without " + p.name, "main", go), choice("no", "Cancel", "Wait", "quiet", wait)]
                    : choice("ask", "Thumb_Right_Press", "Go on without " + p.name, "quiet", ask)));
        }

        var ui = std.ui.mount("screen.top", Way, { player: null, asking: false, busy: false, said: null }, { live: false });

        function visible() {
            return shown && !!player && !(std.menu && std.menu.isOpen);
        }

        function draw() {
            if (!gone)
                ui.update({ player: visible() ? player : null, asking: asking, busy: busy, said: said });
        }

        // While the question stands the controller answers it, and the game underneath gets neither button.
        function onInput(e) {
            if (!e || !names)
                return false;
            // The release belongs to the press that was taken.
            if (e.inputName === held && !isPress(e)) {
                held = null;
                return true;
            }
            if (!visible() || busy)
                return false;
            var answer = asking ? (e.inputName === names.Select ? go : e.inputName === names.Cancel ? wait : null)
                : e.inputName === names.Thumb_Right_Press ? ask : null;
            if (!answer)
                return false;
            if (!isPress(e))
                return false;
            held = e.inputName;
            answer();
            return true;
        }

        function take(next) {
            if (next && player && next.id === player.id) {
                player = next;
                return draw();
            }
            ["show", "ask", "said"].forEach(clear);
            player = next;
            shown = asking = false;
            said = null;
            if (next)
                later("show", SHOW_MS, function () { shown = true; });
            draw();
        }

        undo.push(store.watch(waitsFor, take, { now: true }));
        if (std.events && std.events.on) {
            var poll = std.events.on("poll", function () { if (player) draw(); });
            undo.push(function () { poll.remove(); });
        }
        Promise.all([INPUT, INPUT_TYPES, ICON].map(function (id) {
            return std.game.require(id).then(null, function () { return null; });
        })).then(function (m) {
            var signal = m[0] && m[0].onShouldBlockInput;
            if (gone || !signal || !m[1] || !m[1].InputName)
                return;
            names = m[1].InputName;
            icon = (m[2] && m[2].ControllerExclusiveInputIcon) || null;
            signal.add(onInput);
            undo.push(function () { signal.remove(onInput); });
            draw();
        }).then(null, function (e) { std.log.warn("go on without a player: no controller button: " + ((e && e.message) || e)); });

        return function () {
            gone = true;
            Object.keys(timers).forEach(clear);
            undo.splice(0).forEach(function (f) { f(); });
            ui.remove();
            release();
        };
    }

    return { id: "without", model: { waitsFor: waitsFor }, mount: mount };
});
