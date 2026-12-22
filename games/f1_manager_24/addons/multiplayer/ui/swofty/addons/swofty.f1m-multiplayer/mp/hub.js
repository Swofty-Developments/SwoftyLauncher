define(["./kit", "./motion", "./store"], function (Kit, Motion, Store) {
    "use strict";

    var S = Store.model;
    var SCREEN = 9001;
    var HOME = 1;
    var HEADER = "project/modules/teamManagement/TeamManagementHeader";
    var NAV = "project/utils/TeamManagementNavigation";
    var SCREENS = "project/data/TeamManagementData";
    var TITLE = "Multiplayer Career";
    var LINE_MAX = 4;
    var ROWS_LARGE = 5;
    var EVENTS = 8;
    var MONTHS = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
    var WHERE = {
        home: "Home", inbox: "Inbox", calendar: "Calendar", circuits: "Circuits", factory: "Factory", drivers: "Drivers",
        staff: "Staff", scouting: "Scouting", facilities: "Facilities", board: "Board", finances: "Finances",
        standings: "Standings", preseason: "Pre-season", weekend: "Race weekend"
    };
    // The places other lanes draw in on the room page. An empty one takes no space.
    var PLACES = ["hub.continue", "hub.compare", "hub.chat"];
    var fills = {};
    var fillWatchers = [];

    // The game's screen name (ScreenID in project/data/TeamScreens) to one of the keys of WHERE.
    function placeOf(screen) {
        var s = String(screen || "");
        var rules = [
            [/^Dashboard$/, "home"], [/^Inbox/, "inbox"], [/^Calendar/, "calendar"], [/^CircuitList/, "circuits"],
            [/^StaffEngineeringCars|^Car|^WarehouseEngineering/, "factory"], [/^Scouting|FromScouting$/, "scouting"],
            [/^Driver/, "drivers"], [/^(Staff|PitCrew|Engineering|TMPitCrew|CompareStaff|Contract)/, "staff"],
            [/^(HQ|Headquarters)/, "facilities"], [/^(Board|MyProfile)/, "board"], [/^(Financ|Sponsorship)/, "finances"],
            [/^Standings/, "standings"], [/^(PreSeason|WelcomeToNewSeason)/, "preseason"], [/^SponsorTargets/, "weekend"]
        ];
        for (var i = 0; i < rules.length; i++)
            if (rules[i][0].test(s))
                return rules[i][1];
        return null;
    }

    function whereText(m) {
        return typeof m.where === "string" && Object.prototype.hasOwnProperty.call(WHERE, m.where) ? WHERE[m.where] : null;
    }

    function dayText(date) {
        var m = /^(\d{4})-(\d{2})-(\d{2})$/.exec(String(date || ""));
        return m ? Number(m[3]) + " " + MONTHS[Number(m[2]) - 1] : String(date || "");
    }

    function crowd(names) {
        if (names.length > 2)
            return names[0] + " and " + (names.length - 1) + " others";
        return names.join(" and ");
    }

    function has(list, id) {
        return Array.isArray(list) && list.indexOf(id) >= 0;
    }

    function asksForParts(gate, id) {
        return !!gate && Array.isArray(gate.parts) && gate.parts.some(function (p) { return p.member === id; });
    }

    // What one player is doing, in one word or two. ready is true only for a player the room no longer waits for.
    function playerState(state, m) {
        var gate = S.gate(state);
        if (!m.connected)
            return { text: "Away", tone: "idle", ready: false };
        if (m.blocked || (m.live && Array.isArray(m.live.missing) && m.live.missing.length))
            return { text: "Can't play yet", tone: "warning", ready: false };
        if (m.spectator)
            return { text: "Watching", tone: "idle", ready: false };
        if (gate) {
            if (asksForParts(gate, m.id))
                return { text: "Needs parts", tone: "waiting", ready: false };
            if (has(gate.waiting_for, m.id))
                return { text: "Preparing", tone: "waiting", ready: false };
            var own = S.live(state).me === m.id;
            if (own && gate.ready === false)
                return { text: "Preparing", tone: "waiting", ready: false };
            // Only the host is told about everyone, so a guest reads nothing here for the others.
            return own || S.isHost(state) ? { text: "Ready", tone: "ready", ready: true } : { text: "", tone: "idle", ready: false };
        }
        if (S.race(state) && S.race(state).session)
            return { text: "In the session", tone: "live", ready: false };
        if (m.ready)
            return { text: "Ready", tone: "ready", ready: true };
        return { text: whereText(m) || "Working", tone: "idle", ready: false };
    }

    function named(state, ids) {
        return S.byIds(state, ids).map(function (m) { return m.name || "A player"; });
    }

    // The room's one state: title fits the header, note says what to do.
    function now(state) {
        var live = S.live(state);
        var me = S.me(state);
        var waiting = S.waitingFor(state).filter(function (m) { return !me || m.id !== me.id; });
        var names = waiting.map(function (m) { return m.name || "A player"; });
        var host = S.isHost(state);
        switch (S.situation(state)) {
            case "no_launcher":
            case "asking":
            case "no_room":
                return null;
            case "closed":
                return { title: "The room is gone", note: "Open or join it again in the launcher.", tone: "lost" };
            case "reconnecting":
                return { title: "Reconnecting", note: "The connection to the room dropped. It comes back by itself.", tone: "warning" };
            case "no_career":
                return { title: "Waiting for the career", note: "It starts when the career is in the room.", tone: "text" };
            case "host_left":
                return { title: "The host left", note: "The room waits. Their game picks up where it was when they come back.", tone: "warning" };
            case "not_live":
                return host
                    ? { title: "Not live yet", note: "Close the game and press Play on the room page.", tone: "warning" }
                    : { title: "Waiting for the host", note: "Continue works when the host's game plays the room live.", tone: "text" };
            case "paused":
                var who = live.paused.name || S.playerName(state, live.paused.member);
                return live.paused.member === live.me
                    ? { title: "Paused for you", note: "Your game can't play this yet. Restart it from the launcher.", tone: "warning" }
                    : { title: "Paused for " + who, note: "Their game can't play this yet. The room waits.", tone: "warning" };
            case "session_start":
                if (S.gate(state).waiting_for && has(S.gate(state).waiting_for, live.me))
                    return { title: "Waiting for you", note: "Finish your preparations to start the session.", tone: "text" };
                return names.length
                    ? { title: "Waiting for " + crowd(names), note: "The session starts when everyone is ready.", tone: "text" }
                    : { title: "Session starting", note: "", tone: "live" };
            case "session":
                return { title: S.race(state).session + " is on", note: "The session runs in the host's game.", tone: "live" };
            case "advancing":
                return { title: "Moving to " + (S.day(state).next ? dayText(S.day(state).next) : "the next day"), note: "", tone: "live" };
            case "ready":
                return names.length
                    ? { title: "Waiting for " + crowd(names), note: "You're ready. The day moves when everyone is.", tone: "text" }
                    : { title: "Everyone is ready", note: "The day moves on.", tone: "ready", all: true };
            case "working":
                if (me && me.spectator)
                    return { title: names.length ? "Waiting for " + crowd(names) : "Everyone is ready", note: "You're watching. Your team plays on the host's side.", tone: "text" };
                var others = S.members(state).filter(function (m) { return m.connected && !m.spectator && (!me || m.id !== me.id); });
                if (others.length && others.every(function (m) { return m.ready; }))
                    return { title: "Waiting for you", note: "Everyone else is ready. Press Continue when you're done.", tone: "text" };
                if (!others.length)
                    return { title: "Only you are here", note: "Press Continue when you're done.", tone: "text" };
                var playing = others.length + (me ? 1 : 0);
                return { title: others.filter(function (m) { return m.ready; }).length + " of " + playing + " ready", note: "Press Continue when you're done.", tone: "text" };
            default:
                return { title: "In the room", note: "", tone: "text" };
        }
    }

    function player(state, m) {
        var live = S.live(state);
        var st = playerState(state, m);
        return {
            id: m.id, name: m.name || "Player", team: S.hasTeam(m) ? m.team : null, teamName: m.spectator ? null : S.teamName(state, m.team),
            me: m.id === live.me, host: !!m.host, away: !m.connected, awaited: has(S.waitingFor(state).map(function (w) { return w.id; }), m.id),
            text: st.text, tone: st.tone, ready: st.ready
        };
    }

    // The players the header names: everyone in seat order while they fit, else first those the room waits for.
    function fold(players, max) {
        if (players.length <= max)
            return { shown: players, more: 0 };
        var first = players.filter(function (p) { return p.awaited; }).concat(players.filter(function (p) { return !p.awaited; })).slice(0, max - 1);
        return { shown: players.filter(function (p) { return first.indexOf(p) >= 0; }), more: players.length - first.length };
    }

    function line(state) {
        var at = now(state);
        if (!at)
            return null;
        var f = fold(S.members(state).map(function (m) { return player(state, m); }), LINE_MAX);
        return { players: f.shown, more: f.more, title: at.title, tone: at.tone, all: !!at.all };
    }

    // The host's one way on while the room waits for others.
    function goOn(state) {
        var live = S.live(state);
        if (!live || !S.isHost(state) || live.not_live || live.host_left)
            return null;
        var ids = live.paused ? (live.paused.member !== live.me ? [live.paused.member] : []) : S.goOnWithout(state);
        if (!ids.length)
            return null;
        var names = live.paused && live.paused.name ? [live.paused.name] : named(state, ids);
        if (!names.length)
            return null;
        return { label: (S.gate(state) && !live.paused ? "Start without " : "Go on without ") + crowd(names), without: ids };
    }

    function clock(at, today) {
        var n = Number(at);
        if (!n)
            return "";
        var d = new Date(n > 1e11 ? n : n * 1000);
        if (d.toDateString() !== (today || new Date()).toDateString())
            return d.getDate() + " " + MONTHS[d.getMonth()];
        return ("0" + d.getHours()).slice(-2) + ":" + ("0" + d.getMinutes()).slice(-2);
    }

    function page(state) {
        var at = now(state);
        if (!at)
            return null;
        var day = S.day(state);
        var notices = (state.notices && state.notices.length ? state.notices : (S.live(state) || {}).notices) || [];
        return {
            now: at,
            over: ["Room " + state.room.code, day && day.date ? dayText(day.date) + " " + String(day.date).slice(0, 4) : null].filter(Boolean).join(", "),
            players: S.members(state).map(function (m) { return player(state, m); }),
            goOn: goOn(state),
            busy: !!state.busy,
            events: notices.slice().sort(function (a, b) { return b.at - a.at; }).slice(0, EVENTS).map(function (n) {
                return { id: String(n.id), text: String(n.text || ""), at: n.at };
            }).filter(function (e) { return e.text; })
        };
    }

    // What changed between two header lines, so only that moves.
    function changes(before, after) {
        var out = { joined: [], ready: [], left: [], back: [], title: false, all: false };
        if (!before || !after)
            return out;
        var old = {};
        before.players.forEach(function (p) { old[p.id] = p; });
        after.players.forEach(function (p) {
            var o = old[p.id];
            if (!o) {
                if (after.players.length + after.more > before.players.length + before.more)
                    out.joined.push(p.id);
                return;
            }
            if (p.ready && !o.ready)
                out.ready.push(p.id);
            if (p.away && !o.away)
                out.left.push(p.id);
            if (!p.away && o.away)
                out.back.push(p.id);
        });
        out.title = before.title !== after.title;
        out.all = out.title && after.all && !before.all;
        return out;
    }

    function fits(props) {
        return !!props && !props.f1mRoomPage && !props.hideBreadcrumb && !props.hasStatusBar && !!props.breadcrumbs && props.breadcrumbs.length > 0;
    }

    // Other lanes: fill(name, draw). draw(el) runs when the page opens and returns what takes it out again.
    function fill(name, draw) {
        if (PLACES.indexOf(name) < 0)
            throw new Error("hub: there is no place " + name + "; places are " + PLACES.join(", "));
        fills[name] = draw;
        fillWatchers.slice().forEach(function (fn) { fn(); });
        return function () {
            if (fills[name] !== draw)
                return;
            delete fills[name];
            fillWatchers.slice().forEach(function (fn) { fn(); });
        };
    }

    function mount(std, store, act) {
        if (!std.screen || std.screen.view !== "TeamManagement")
            return function () { };
        var h = Kit.h;
        var Component = std.preact.Component;
        var alive = true;
        var undo = [];
        var entered = false;
        var fallback = null;
        var nav = null;
        var release = Kit.use(std);

        function fail(what, e) {
            if (std.log && std.log.error)
                std.log.error("room hub: " + what + ": " + ((e && e.message) || e));
        }

        function tidy(what, fn) {
            try {
                fn();
            } catch (e) {
                fail(what, e);
            }
        }

        function openPage() {
            if (alive && nav)
                nav.set(SCREEN);
        }

        class Watching extends Component {
            constructor(props, select) {
                super(props);
                this.select = select;
                this.state = { view: select(store.get()) };
            }

            componentDidMount() {
                var self = this;
                self.off = store.watch(self.select, function (view) { self.setState({ view: view }); });
                var view = self.select(store.get());
                if (JSON.stringify(view) !== JSON.stringify(self.state.view))
                    self.setState({ view: view });
            }

            componentWillUnmount() {
                if (this.off)
                    this.off();
                this.off = null;
                if (this.base)
                    Motion.stop(this.base);
            }
        }

        class Line extends Watching {
            constructor(props) {
                super(props, line);
                this.els = {};
            }

            componentDidMount() {
                super.componentDidMount();
                this.last = this.state.view;
                if (!entered && this.base && this.state.view) {
                    entered = true;
                    Motion.enter(this.base, "fade", { sound: false });
                }
            }

            componentDidUpdate() {
                var view = this.state.view;
                if (view === this.last)
                    return;
                var c = changes(this.last, view);
                var els = this.els;
                this.last = view;
                c.joined.forEach(function (id) { Motion.enter(els["p" + id], "left", { sound: false }); });
                c.ready.forEach(function (id) { Motion.enter(els["s" + id], "ready", { sound: false, sweep: false }); });
                c.left.forEach(function (id) { Motion.enter(els["p" + id], "pulse", { sound: false }); });
                c.back.forEach(function (id) { Motion.enter(els["p" + id], "fade", { sound: false }); });
                if (c.all)
                    Motion.enter(els.title, "all-ready", { sound: false, sweep: false });
                else if (c.title)
                    Motion.swap(els.title);
            }

            keep(name) {
                var els = this.els;
                var key = "_" + name;
                if (!els[key])
                    els[key] = function (el) { els[name] = el; };
                return els[key];
            }

            render(props, state) {
                var self = this;
                var view = state.view;
                if (!view)
                    return h("div", { className: "mp-hub-none" });
                return h("div", { className: Kit.cls("mp-hub-line", props.light && "mp-hub-light", props.alone && "mp-hub-alone"), onClick: openPage },
                    h("div", { className: "mp-hub-people" },
                        view.players.map(function (p) {
                            return h("div", { key: p.id, className: Kit.cls("mp-hub-player", p.away && "mp-hub-away", p.awaited && "mp-hub-awaited"), ref: self.keep("p" + p.id) },
                                h("div", { className: "mp-hub-edge", style: { backgroundColor: Kit.teamVar(p.team) } }),
                                h("div", { className: "mp-hub-name" }, p.name),
                                h("div", { className: "mp-hub-state", ref: self.keep("s" + p.id) }, p.text || "\u00a0"),
                                h("div", { className: Kit.cls("mp-hub-under", p.ready && "mp-hub-under-on"), style: { backgroundColor: Kit.teamVar(p.team) } }));
                        }),
                        view.more ? h("div", { key: "more", className: "mp-hub-more" }, "+" + view.more) : null),
                    h("div", { className: "mp-hub-now", ref: self.keep("title") }, view.title));
            }
        }

        class Place extends Component {
            shouldComponentUpdate() {
                return false;
            }

            componentDidMount() {
                var self = this;
                tidy(self.props.name, function () { self.out = self.props.draw(self.base); });
            }

            componentWillUnmount() {
                var out = this.out;
                this.out = null;
                if (typeof out === "function")
                    tidy(this.props.name, out);
            }

            render(props) {
                return h("div", { className: "mp-hub-place mp-hub-place-" + props.name.split(".")[1] });
            }
        }

        function place(name) {
            return fills[name] ? h(Place, { key: name, name: name, draw: fills[name] }) : null;
        }

        class RoomPage extends Watching {
            constructor(props) {
                super(props, page);
                this.state.refused = null;
                this.els = {};
            }

            componentDidMount() {
                var self = this;
                super.componentDidMount();
                self.last = self.state.view;
                self.redraw = function () { self.forceUpdate(); };
                fillWatchers.push(self.redraw);
                Kit.ready().then(function () { if (self.off) self.forceUpdate(); });
                if (self.els.now)
                    Motion.enter(self.els.now, "left", { sound: false });
                if (self.els.players)
                    Motion.enter(self.els.players, "rise", { sound: false, order: 2 });
                if (self.els.side)
                    Motion.enter(self.els.side, "rise", { sound: false, order: 4 });
            }

            componentWillUnmount() {
                var i = fillWatchers.indexOf(this.redraw);
                if (i >= 0)
                    fillWatchers.splice(i, 1);
                super.componentWillUnmount();
            }

            componentDidUpdate() {
                var before = this.last;
                var view = this.state.view;
                if (view === before)
                    return;
                this.last = view;
                if (!before || !view)
                    return;
                if (before.now.title !== view.now.title && this.els.now)
                    Motion.swap(this.els.now);
                var seen = before.events.map(function (e) { return e.id; });
                if (view.events.length && seen.indexOf(view.events[0].id) < 0 && this.els.newest)
                    Motion.enter(this.els.newest, "drop", { sound: false });
            }

            goOn(without) {
                var self = this;
                self.setState({ refused: null });
                act.advance({ without: without }).then(function (r) {
                    if (self.off && !(r && r.ok))
                        self.setState({ refused: (r && r.reason) || "The room refused it." });
                });
            }

            render(props, state) {
                var self = this;
                var els = self.els;
                var view = state.view;
                if (!view)
                    return h("div", { className: "mp-hub-page" }, h(Kit.Title, { size: "xl" }, "You are in no room"));
                var large = view.players.length <= ROWS_LARGE;
                return h("div", { className: "mp-hub-page" },
                    h("div", { className: "mp-hub-main" },
                        h("div", { className: "mp-hub-top", ref: self.nowRef || (self.nowRef = function (el) { els.now = el; }) },
                            h(Kit.Title, { size: "xl", over: view.over, sub: view.now.note || null, tone: view.now.tone === "text" ? null : view.now.tone }, view.now.title)),
                        h("div", { className: "mp-hub-actions" },
                            place("hub.continue"),
                            view.goOn ? h(Kit.Button, { key: "goon", kind: "quiet", label: view.goOn.label, disabled: view.busy, focus: true, onSelect: function () { self.goOn(view.goOn.without); } }) : null),
                        state.refused ? h(Kit.Text, { size: "s", tone: "lost" }, state.refused) : null,
                        h("div", { className: "mp-hub-list", ref: self.playersRef || (self.playersRef = function (el) { els.players = el; }) },
                            h("div", { className: "mp-hub-head" }, "Players"),
                            view.players.map(function (p) {
                                return h(Kit.Row, {
                                    key: p.id, team: p.team, size: large ? "l" : "s", state: p.tone, stateText: p.text || null, dim: p.away,
                                    title: h(Kit.PlayerName, { name: p.name, me: p.me, host: p.host, size: large ? "m" : "s" }),
                                    note: large ? p.teamName : null, end: large ? null : p.teamName
                                });
                            })),
                        place("hub.compare")),
                    h("div", { className: "mp-hub-side", ref: self.sideRef || (self.sideRef = function (el) { els.side = el; }) },
                        h("div", { className: "mp-hub-events" },
                            h("div", { className: "mp-hub-head" }, "Latest"),
                            view.events.length ? view.events.slice(0, fills["hub.chat"] ? EVENTS / 2 : EVENTS).map(function (e, i) {
                                return h("div", { key: e.id, className: Kit.cls("mp-hub-event", i === 0 && "mp-hub-event-first"), ref: i === 0 ? function (el) { if (el) els.newest = el; } : undefined },
                                    h("div", { className: "mp-hub-when" }, clock(e.at)),
                                    h("div", { className: "mp-hub-what" }, e.text));
                            }) : h(Kit.Text, { size: "s", dim: true }, "Nothing has happened yet.")),
                        place("hub.chat")));
            }
        }

        function patchHeader(Header) {
            var proto = Header.prototype;
            var original = proto.render;
            var on = true;
            var mine = function () {
                var tree = original.apply(this, arguments);
                if (!on || !fits(this.props))
                    return tree;
                try {
                    var content = tree && tree.children && tree.children[0];
                    if (content && content.children) {
                        var light = !/(?:^|\s)whiteText(?:\s|$)/.test(String(this.props.modifiers || ""));
                        // The game lays this row out from right to left, so the first child stands after the title.
                        content.children = [h(Line, { key: "mp-hub", light: light })].concat(content.children);
                    }
                } catch (e) {
                    on = false;
                    fail("header", e);
                }
                return tree;
            };
            proto.render = mine;
            undo.push(function () {
                on = false;
                if (proto.render === mine)
                    proto.render = original;
            });
        }

        // The page is a screen of the hub with its own tab. The game's code outside the interface never hears its id.
        function addScreen(Nav, Data, Header) {
            var showing = false;
            var on = true;
            var original = Nav.set;
            class RoomScreen extends Component {
                render() {
                    try {
                        return h("div", { className: "mp-hub-screen" },
                            h(Header, { breadcrumbs: [{ label: TITLE, descr: "" }], modifiers: "whiteText", f1mRoomPage: true }),
                            h(RoomPage, {}));
                    } catch (e) {
                        fail("page", e);
                        return h("div", null);
                    }
                }
            }
            var entry = {
                id: SCREEN, parent: 0, label: TITLE, descr: "", icon: "/img/icons/team.svg", isMenu: true,
                hasUIBackground: true, useDarkUIBackground: true, uiBackgroundModifier: "teamManagement", component: RoomScreen
            };
            var heard = function (request) { showing = !!request && request.screenID === SCREEN; };
            var mine = function (screenID, extraProps, parentOverride) {
                if (on && screenID === SCREEN) {
                    if (!showing)
                        Nav.onChange.dispatch({ screenID: SCREEN, extraProps: {}, parentOverride: 0 });
                    return undefined;
                }
                // The game still believes it is on the screen before ours, and would ignore a way back to it.
                if (on && showing && screenID === (Nav.get() || HOME)) {
                    Nav.onChange.dispatch({ screenID: screenID, extraProps: Array.isArray(extraProps) ? { context: extraProps } : extraProps || {}, parentOverride: parentOverride || 0 });
                    return undefined;
                }
                return original.apply(this, arguments);
            };
            Data.screens.push(entry);
            Data.screensLUT[SCREEN] = entry;
            Nav.onChange.add(heard);
            Nav.set = mine;
            nav = Nav;
            undo.push(function () {
                if (showing)
                    Nav.set(Nav.get() || HOME);
                on = false;
                nav = null;
                if (Nav.set === mine)
                    Nav.set = original;
                Nav.onChange.remove(heard);
                var i = Data.screens.indexOf(entry);
                if (i >= 0)
                    Data.screens.splice(i, 1);
                delete Data.screensLUT[SCREEN];
            });
        }

        // The hub draws its header and tabs again only when it changes screen. On Home it can do that at once.
        function redraw(Nav) {
            if (Nav && Nav.onChange && (Nav.get() || HOME) === HOME)
                Nav.onChange.dispatch({ screenID: HOME, extraProps: {}, parentOverride: 0 });
        }

        function alone() {
            fallback = std.ui.mount("hub.top", Line, { alone: true }, { live: false });
        }

        var game = std.game && typeof std.game.require === "function"
            ? Promise.all([HEADER, NAV, SCREENS].map(function (id) { return std.game.require(id).then(null, function () { return null; }); }))
            : Promise.resolve([]);
        game.then(function (found) {
            if (!alive)
                return;
            var Header = found[0] && found[0].TeamManagementHeader;
            var Nav = found[1];
            var Data = found[2];
            if (Header && Nav && Nav.onChange && Data && Data.screens && Data.screensLUT)
                addScreen(Nav, Data, Header);
            if (Header)
                patchHeader(Header);
            else
                alone();
            undo.push(function () { redraw(Nav); });
            redraw(Nav);
        }).then(null, function (e) { fail("start", e); });

        return function () {
            if (!alive)
                return;
            alive = false;
            undo.splice(0).forEach(function (fn) { tidy("stop", fn); });
            if (fallback)
                fallback.remove();
            fallback = null;
            release();
        };
    }

    return {
        id: "hub",
        model: { placeOf: placeOf, playerState: playerState, now: now, line: line, page: page, fold: fold, goOn: goOn, changes: changes, clock: clock, fits: fits },
        SCREEN: SCREEN,
        PLACES: PLACES,
        fill: fill,
        mount: mount
    };
});
