// The game's Continue button as the room's ready button, the line of missing players under it, and the moment when the
// last player is ready. The button stays the game's own: only the props of its vnode change while a room is live, and
// any error gives the stock button back.
define(["./kit", "./motion", "./native"], function (Kit, Motion, Native) {
    "use strict";

    var CONTAINER = "project/components/ContinueButtonContainer";
    var PANEL = "project/modules/teamManagement/TimeProgressionPanel";
    var DATA = "common/core/DataStore";
    var ENGINE = "common/core/Engine";
    var ICON = "../../img/icons/";
    var CONTINUE = 3;
    var TO_WEEKEND = 42;
    var SPECTATOR_TEAM = -1;
    var ANSWER_MS = 8000;
    var SAID_MS = 6000;
    var MOMENT_MS = 1400;
    var SHOWN = 3;

    // By the game's advance type. The press stays the game's own: it opens the screen that settles it.
    var BLOCKERS = {
        1: ["Answer a mail", "The days wait for your answer"],
        2: ["Read a mail", "The days wait until you've read it"],
        5: ["Set your race targets", "Then the race weekend can start"],
        6: ["Sign a driver", "Your team has an empty seat"],
        7: ["Hire a chief designer", "Your team can't go on without one"],
        8: ["Hire a head of aerodynamics", "Your team can't go on without one"],
        9: ["Hire a race engineer", "Your team can't go on without one"],
        10: ["Hire a chief mechanic", "Your team can't go on without one"],
        11: ["Check your car's parts", "A part is missing or failed inspection"],
        13: ["Go to the new season", "This season is over"],
        14: ["Plan pit crew training", "The days wait for your plan"],
        15: ["Choose your sponsors", "The deals have to be signed today"],
        16: ["Plan sponsor activities", "The days wait for your plan"]
    };

    function list(v) {
        return Array.isArray(v) ? v : [];
    }

    function sentence(text) {
        var s = String(text || "").trim();
        return s ? s.charAt(0).toUpperCase() + s.slice(1) : "";
    }

    function names(people) {
        var all = people.map(function (p) { return p.name || "a player"; });
        if (all.length < 2)
            return all[0] || "";
        if (all.length === 2)
            return all[0] + " and " + all[1];
        return all[0] + " and " + (all.length - 1) + " others";
    }

    function silent(state) {
        return /isn't answering/.test(String((state && state.error) || ""));
    }

    // The part of the room's state this lane draws, or null without a live room.
    function select(state) {
        var live = state && state.room && state.live;
        if (!live)
            return null;
        var day = live.day || null;
        var stuck = list(live.notices).filter(function (n) { return n.kind === "stuck"; });
        return {
            silent: silent(state),
            link: state.link ? state.link.state || null : null,
            me: live.me,
            members: list(live.members).map(function (m) {
                return { id: m.id, name: m.name, team: m.team, host: !!m.host, connected: m.connected !== false, ready: !!m.ready, blocked: !!m.blocked,
                    spectator: m.spectator === true || m.team === SPECTATOR_TEAM };
            }),
            day: day && { date: day.date || null, advancing: !!day.advancing, waiting: list(day.waiting_for), canGoOn: !!day.can_advance_without, auto: day.auto || null },
            hostLeft: !!live.host_left,
            notLive: live.not_live || null,
            blocked: live.blocked || null,
            paused: live.paused || null,
            racing: !!live.race,
            stuck: stuck.length ? stuck[stuck.length - 1].text : null
        };
    }

    function person(view, id) {
        return view.members.filter(function (m) { return m.id === id; })[0] || null;
    }

    function hostOf(view) {
        return view.members.filter(function (m) { return m.host; })[0] || null;
    }

    function missing(view) {
        var ids = view.day ? view.day.waiting : [];
        return view.members.filter(function (m) { return m.id !== view.me && !m.spectator && ids.indexOf(m.id) >= 0; });
    }

    function doing(m, paused) {
        if (!m.connected)
            return "is away";
        if (m.blocked || (paused && paused.member === m.id))
            return "can't play right now";
        return "is still working";
    }

    function autoLeft(view, now) {
        var auto = view.day && view.day.auto;
        if (!auto || typeof auto.at_ms !== "number")
            return null;
        var left = Math.ceil((auto.at_ms - now) / 1000);
        return left > 0 ? left : null;
    }

    function without(view) {
        var me = person(view, view.me);
        if (!me || !me.host || !view.day || view.day.advancing)
            return [];
        if (view.day.canGoOn)
            return missing(view).map(function (m) { return m.id; });
        return view.paused && view.paused.member && view.paused.member !== me.id ? [view.paused.member] : [];
    }

    function lineOf(view, now) {
        var people = missing(view);
        var left = autoLeft(view, now);
        var go = without(view);
        var going = left === null ? [] : view.members.filter(function (m) { return list(view.day.auto.without).indexOf(m.id) >= 0; });
        var tail = null;
        if (going.length)
            tail = "Going on without " + names(going) + " in " + left + " s";
        else if (people.length === 1)
            tail = doing(people[0], view.paused);
        else if (people.length)
            tail = "are still working";
        if (!people.length && !go.length && !tail)
            return null;
        return {
            people: people.slice(0, SHOWN),
            more: Math.max(0, people.length - SHOWN),
            tail: tail,
            left: left,
            go: go,
            goText: go.length ? "Go on without " + (people.length ? "them" : names([person(view, go[0]) || { name: (view.paused || {}).name }])) : null
        };
    }

    function hold(label, sub, press) {
        return { mode: "hold", label: label, sub: sub, press: press || "none" };
    }

    // What the button is right now. `i`: view (from select), advance (the game's advance type), running (the game's own
    // days are running), pending ({ want, at }), said (a refusal to show), now. null leaves the game's button alone.
    function decide(i) {
        var v = i.view;
        if (!v)
            return null;
        var me = person(v, v.me);
        var plain = i.advance === CONTINUE;
        if (v.silent || v.link === "closed") {
            if (!plain)
                return null;
            return hold("Continue", v.link === "closed" ? "The room is gone. Join it again in the launcher" : "The launcher isn't answering. Keep it open", "game");
        }
        if (!me)
            return null;
        if (me.spectator)
            return { mode: "watch", label: "Spectating", sub: "The days run when the players are ready", press: "none", line: v.day && !v.day.advancing ? lineOf(v, i.now) : null };
        if (v.day && v.day.advancing)
            return { mode: "run", label: "Days are running", sub: "For everyone in the room", press: "none" };
        if (i.running)
            return null;
        if (BLOCKERS[i.advance])
            return { mode: "blocker", label: BLOCKERS[i.advance][0], sub: BLOCKERS[i.advance][1], press: "stock", line: v.day ? lineOf(v, i.now) : null };
        // Into a weekend the press stays the game's: the core turns a guest's into "ready" until the host is in, then
        // lets it through.
        var weekend = i.advance === TO_WEEKEND && !!v.day && !v.racing;
        if (!plain && !(weekend && me.ready && !me.host))
            return weekend ? { mode: "stock", label: null, sub: null, press: "stock", line: lineOf(v, i.now) } : null;
        var host = hostOf(v);
        var hostName = (host && host.name) || "the host";
        if (v.hostLeft)
            return hold("Waiting for " + hostName, "The host left. Days go on when they're back");
        if (v.blocked)
            return hold("Your game can't go on", sentence(v.blocked));
        if (v.notLive)
            return hold("Waiting for the room", me.host ? "Close the game and press Play on the room page" : sentence(v.notLive));
        if (!v.day)
            return v.racing ? hold("Race weekend", "The days go on after it") : null;
        if (!v.day.date)
            return hold("The room is starting", v.stuck || "Continue works once everyone's game is in", "game");
        if (v.racing)
            return hold("Race weekend", "The days go on after it");
        var line = lineOf(v, i.now);
        var ready = i.pending ? i.pending.want : me.ready;
        var out = ready
            ? { mode: "ready", label: "Ready", sub: "Press again if you're not done", press: "unready", line: line }
            : { mode: "turn", label: "I'm ready", sub: null, press: "ready", line: line };
        if (ready && !line)
            out.sub = "Everyone is ready";
        if (!ready && !v.members.some(function (m) { return m.id !== me.id && !m.spectator; }))
            out.label = null;
        else if (!ready && !line && v.day.waiting.indexOf(me.id) >= 0)
            out.sub = "Everyone else is ready";
        if (v.paused)
            out.sub = v.paused.member === me.id ? "The room waits for your game" : "The room waits for " + (v.paused.name || "a player") + "'s game";
        if (v.link === "down")
            out.sub = "Reconnecting to the room";
        if (i.said)
            out.sub = i.said;
        return out;
    }

    // Whether the shared moment plays for this change, once for each day.
    function moment(memory, view) {
        var day = view && view.day;
        if (!day || !day.date)
            return { date: null, ready: false, advancing: false, played: memory ? memory.played : null, play: false };
        var me = person(view, view.me);
        var started = !!memory && memory.date === day.date && day.advancing && !memory.advancing;
        var missed = !!memory && !!memory.date && memory.date !== day.date && memory.ready && !memory.advancing;
        var of = missed ? memory.date : day.date;
        var play = (started || missed) && memory.played !== of;
        return { date: day.date, ready: !!(me && me.ready), advancing: day.advancing, played: play ? of : memory ? memory.played : null, play: play };
    }

    function settled(pending, view, now) {
        if (!pending)
            return "none";
        var me = view && person(view, view.me);
        if (!me || !view.day || view.day.advancing || me.ready === pending.want || view.day.date !== pending.date)
            return "done";
        return now - pending.at >= ANSWER_MS ? "late" : "open";
    }

    function find(vnode, test) {
        if (!vnode || typeof vnode !== "object")
            return null;
        if (test(vnode))
            return vnode;
        var kids = list(vnode.children);
        for (var i = 0; i < kids.length; i++) {
            var hit = find(kids[i], test);
            if (hit)
                return hit;
        }
        return null;
    }

    function attr(vnode, name) {
        return vnode.attributes ? vnode.attributes[name] : undefined;
    }

    function isButton(vnode) {
        return typeof vnode.nodeName === "function" && attr(vnode, "advanceType") !== undefined && attr(vnode, "manualFocusKey") !== undefined;
    }

    // The tree with fn's vnode in place of the first one that passes. The game may draw a vnode again, so none is changed.
    function change(vnode, test, fn) {
        if (!vnode || typeof vnode !== "object")
            return vnode;
        if (test(vnode))
            return fn(vnode);
        var kids = list(vnode.children);
        for (var i = 0; i < kids.length; i++) {
            var next = change(kids[i], test, fn);
            if (next !== kids[i])
                return Native.rebuild(vnode, vnode.attributes, kids.slice(0, i).concat([next], kids.slice(i + 1)));
        }
        return vnode;
    }

    function Line(props) {
        var h = Kit.h;
        var line = props.line;
        return h("div", { className: "f1m-days-line", ref: props.elRef },
            line.people.map(function (m) {
                return h("div", { key: m.id, className: Kit.cls("f1m-days-who", !m.connected && "f1m-days-off") },
                    h("div", { className: "f1m-days-edge", style: { backgroundColor: Kit.teamVar(m.team) } }),
                    h("div", { className: "f1m-days-name" }, m.name || "Player"));
            }),
            line.more ? h("div", { className: "f1m-days-word" }, "and " + line.more + " more") : null,
            line.tail ? h("div", { className: "f1m-days-word" }, line.tail) : null,
            line.goText ? h("div", { className: "f1m-days-go", onClick: props.onGo }, line.goText) : null);
    }

    function Moment(props) {
        var h = Kit.h;
        return h("div", { className: "f1m-days-moment", ref: props.elRef },
            h(Kit.Title, { size: "xl", align: "center" }, "Everyone is ready"),
            h("div", { className: "f1m-days-crew" }, props.people.map(function (m) {
                return h("div", { key: m.id, className: "f1m-days-who" },
                    h("div", { className: "f1m-days-edge", style: { backgroundColor: Kit.teamVar(m.team) } }),
                    h("div", { className: "f1m-days-name" }, m.name || "Player"));
            })));
    }

    function mount(std, store, act) {
        var gone = false;
        var native = Native.create(std);
        var wraps = [];
        var drawn = null;
        var game = {};
        var view = select(store.get());
        var memory = moment(null, view);
        var pending = null;
        var said = null;
        var going = false;
        var timers = {};
        var lineEl = null;
        var show = null;
        var leaving = null;
        var release = Kit.use(std);

        function safely(what, fn) {
            try {
                return fn();
            }
            catch (e) {
                std.log.error("days: " + what, e);
                return undefined;
            }
        }

        function clear(name) {
            if (timers[name])
                clearTimeout(timers[name]);
            timers[name] = null;
        }

        function later(name, ms, fn) {
            clear(name);
            timers[name] = setTimeout(function () {
                timers[name] = null;
                if (!gone)
                    safely(name, fn);
            }, ms);
        }

        function redraw() {
            wraps.forEach(function (w) { w.redraw(); });
        }

        function running() {
            return !!(game.data && game.data.getValue(["MainHud"], "advancing"));
        }

        function say(text) {
            said = text;
            later("said", SAID_MS, function () { said = null; redraw(); });
            redraw();
        }

        function toGame() {
            if (game.engine && typeof game.engine.sendEvent === "function")
                game.engine.sendEvent("AdvanceToNextEvent");
        }

        function expect(want) {
            pending = { want: want, at: Date.now(), date: view && view.day ? view.day.date : null };
            said = null;
            later("answer", ANSWER_MS + 50, check);
        }

        function check() {
            var how = settled(pending, view, Date.now());
            if (how !== "done" && how !== "late")
                return;
            pending = null;
            clear("answer");
            if (how === "late")
                say("The room didn't answer. Press again");
            else
                redraw();
        }

        function lost(reason) {
            return /isn't answering|not connected/.test(String(reason || ""));
        }

        function ask(want) {
            expect(want);
            redraw();
            if (want)
                celebrate("ready");
            var mine = pending;
            Promise.resolve().then(function () { return act.ready({ ready: want }); }).then(null, function (e) {
                return { ok: false, reason: (e && e.message) || "" };
            }).then(function (r) {
                if (gone || (r && r.ok) || pending !== mine)
                    return;
                if (want && lost(r && r.reason))
                    return toGame();
                pending = null;
                clear("answer");
                say((r && r.reason) || "The room refused it");
            });
        }

        function goOn(ids) {
            if (going || !ids.length)
                return;
            going = true;
            Promise.resolve().then(function () { return act.advance({ without: ids }); }).then(null, function (e) {
                return { ok: false, reason: (e && e.message) || "" };
            }).then(function (r) {
                going = false;
                if (!gone && !(r && r.ok))
                    say((r && r.reason) || "The room refused it");
            });
        }

        function celebrate(kind) {
            var el = drawn && drawn.base && drawn.base.querySelector ? drawn.base.querySelector(".ContinueButton_root") : null;
            if (el)
                Motion.enter(el, kind, { sound: false });
        }

        function press(how, stock, self) {
            if (how === "ready" || how === "unready")
                return function () { ask(how === "ready"); };
            if (how === "game")
                return function () { toGame(); };
            if (how === "stock")
                return function (data) {
                    if (self.state.isAdvancing && !running())
                        self.setState({ isAdvancing: false });
                    return stock(data);
                };
            return function () { };
        }

        // One function for every draw: a new ref would leave and enter the element again each time.
        function takeLine(el) {
            lineEl = el;
            if (el)
                Motion.enter(el, "fade");
        }

        function dress(self, state, tree) {
            var advance = state.advanceType;
            var d = decide({ view: view, advance: advance, running: running(), pending: pending, said: said, now: Date.now() });
            if (!d)
                return tree;
            var button = find(tree, isButton);
            var isContent = function (v) { return attr(v, "className") === "ContinueButtonContainer_content"; };
            if (!button || !find(tree, isContent))
                return tree;
            var a = Object.assign({}, button.attributes);
            var keep = d.mode === "turn" && a.disabled;
            if (!keep) {
                var stock = a.onSelect;
                if (d.label)
                    a.label = d.label;
                if (d.sub)
                    a.subLabel = d.sub;
                a.onSelect = press(d.press, stock, self);
                if (d.mode === "ready") {
                    a.icon = ICON + "continueCheckmark.svg";
                    a.disabled = false;
                }
                if (d.mode === "run")
                    a.icon = ICON + "continueCalendar.svg";
                if (d.press === "none")
                    a.disabled = true;
                a.modifiers = Kit.cls(a.modifiers, "f1m-days-" + d.mode);
            }
            tree = change(tree, isButton, function (v) { return Native.rebuild(v, a, v.children); });
            if (d.line)
                tree = change(tree, isContent, function (v) {
                    return Native.append(v, Kit.h(Line, {
                        key: "f1m-days-line",
                        line: d.line,
                        elRef: takeLine,
                        onGo: function () { goOn(d.line.go); }
                    }));
                });
            if (d.line && d.line.left !== null)
                later("second", 1000, redraw);
            return tree;
        }

        function wrapGame() {
            // The game's own isAdvancing can stick when a held press starts no day; the data store has the real one.
            wraps.push(native.wrap(CONTAINER, "ContinueButtonContainer", {
                inner: true,
                when: function () { return !!view; },
                state: function (state) { return Object.assign(state, { isAdvancing: running() }); },
                render: function (tree, at) {
                    drawn = at.self;
                    return dress(at.self, at.self.state, tree);
                }
            }));
            // While the room runs the days the core keeps every press, so the calendar's Stop would do nothing.
            wraps.push(native.wrap(PANEL, "TimeProgressionPanel", {
                when: function () { return !!(view && view.day && view.day.advancing); },
                render: function (tree) {
                    return change(tree, isButton, function (v) {
                        return Native.rebuild(v, Object.assign({}, v.attributes, { label: "Days are running", subLabel: "For everyone in the room", disabled: true }), v.children);
                    });
                }
            }));
        }

        function endMoment(quick) {
            clear("moment");
            if (typeof window !== "undefined" && window.removeEventListener) {
                window.removeEventListener("keydown", skip, true);
                window.removeEventListener("mousedown", skip, true);
            }
            var was = show;
            show = null;
            if (!was)
                return;
            var remove = function () { safely("the moment's end", function () { was.ui.remove(); }); };
            if (quick || !was.el) {
                if (was.el)
                    Motion.stop(was.el);
                return remove();
            }
            leaving = was;
            Motion.leave(was.el, "fade").then(remove, remove);
        }

        function skip(e) {
            if (!e || !e.repeat)
                endMoment(true);
        }

        function playMoment() {
            endMoment(true);
            var mine = { ui: null, el: null };
            show = mine;
            var people = view.members.filter(function (m) { return !m.spectator && m.connected; });
            mine.ui = std.ui.mount("hub", Moment, {
                people: people,
                elRef: function (el) {
                    if (el && !mine.el)
                        Motion.enter(el, "all-ready");
                    mine.el = el;
                }
            }, { live: false });
            if (typeof window !== "undefined" && window.addEventListener) {
                window.addEventListener("keydown", skip, true);
                window.addEventListener("mousedown", skip, true);
            }
            later("moment", MOMENT_MS, function () { endMoment(false); });
        }

        function changed(next) {
            view = next;
            memory = moment(memory, view);
            if (memory.play)
                safely("the moment", playMoment);
            check();
            redraw();
        }

        var unwatch = store.watch(select, function (next) {
            if (!gone)
                safely("a room change", function () { changed(next); });
        });
        // A press on another of the game's buttons, or on the controller, reaches the room through the core.
        var heard = std.flow && std.flow.onContinue ? std.flow.onContinue(function () {
            var me = view && person(view, view.me);
            if (gone || pending || !me || me.spectator || me.ready || !view.day || view.day.advancing)
                return;
            expect(true);
            redraw();
        }) : null;

        if (std.game && typeof std.game.require === "function")
            Promise.all([DATA, ENGINE].map(function (id) {
                return std.game.require(id).then(null, function () { return null; });
            })).then(function (m) {
                if (gone)
                    return;
                game.data = m[0];
                game.engine = m[1];
                wrapGame();
            });

        return function () {
            if (gone)
                return;
            endMoment(true);
            if (leaving)
                safely("the moment's end", function () { leaving.ui.remove(); });
            gone = true;
            if (typeof unwatch === "function")
                unwatch();
            if (heard && typeof heard.remove === "function")
                heard.remove();
            Object.keys(timers).forEach(clear);
            if (lineEl)
                Motion.stop(lineEl);
            var now = safely("the game's state", running);
            safely("the game's button", function () {
                if (drawn && drawn.base && drawn.state.isAdvancing && !now)
                    drawn.setState({ isAdvancing: false });
            });
            native.remove();
            drawn = null;
            release();
        };
    }

    return {
        id: "days",
        model: { BLOCKERS: BLOCKERS, select: select, decide: decide, missing: missing, moment: moment, settled: settled, names: names, without: without },
        mount: mount
    };
});
