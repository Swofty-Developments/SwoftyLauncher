define(["./kit", "./motion", "./store", "./native", "./teams"], function (Kit, Motion, Store, Native, Teams) {
    "use strict";

    var S = Store.model;
    var SCREEN = 9001;
    var HOME = 1;
    var STATUS = "project/modules/teamManagement/TeamManagementStatusBar";
    var HEADER = "project/modules/teamManagement/TeamManagementHeader";
    var NAV = "project/utils/TeamManagementNavigation";
    var SCREENS = "project/data/TeamManagementData";
    // The parts the game's Standings screen is made of. The page is laid out like that screen.
    var PARTS = {
        Panel: ["project/components/PanelWithFocusableChildren", "PanelWithFocusAppearance"],
        Info: ["project/components/InfoPanel", "InfoPanel"],
        Heading: ["project/components/InfoPanelSubTitle", "InfoPanelSubTitle"],
        TeamLabel: ["project/components/TeamLabel", "TeamLabel"],
        Table: ["project/components/dataTable/DSCollectionTable", "DSCollectionTable"],
        Tile: ["project/modules/standings/TeamManagementStandingsTeam", "TeamManagementStandingsTeam"]
    };
    var TITLE = "Multiplayer Career";
    var LINE_MAX = 4;
    var LINE_NAMES = 2;
    var PAGE_NAMES = 3;
    var EVENTS = 4;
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
            return { text: "Can't play", tone: "warning", ready: false };
        if (m.spectator)
            return { text: "Watching", tone: "idle", ready: false };
        if (gate) {
            if (asksForParts(gate, m.id))
                return { text: "Needs parts", tone: "waiting", ready: false };
            if (has(gate.waiting_for, m.id))
                return { text: "Setting up", tone: "waiting", ready: false };
            var own = S.live(state).me === m.id;
            if (own && gate.ready === false)
                return { text: "Setting up", tone: "waiting", ready: false };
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

    // The room's one state, with at most max names. What is wrong with the link or the host's game stays two words
    // here: the link screen explains it. The game's Continue stays at the top right of the page.
    function now(state, max) {
        var me = S.me(state);
        var names = S.waitingFor(state).filter(function (m) { return !me || m.id !== me.id; }).map(function (m) { return m.name || "A player"; });
        var waiting = function (list, note) {
            return { title: "Waiting for " + Kit.names(list, max || PAGE_NAMES), note: note, tone: "text" };
        };
        switch (S.situation(state)) {
            case "no_launcher":
            case "asking":
            case "no_room":
                return null;
            case "closed":
                return { title: "Room closed", note: "", tone: "lost" };
            case "reconnecting":
                return { title: "Reconnecting", note: "", tone: "warning" };
            case "no_career":
                return { title: "Waiting for the career", note: "It starts when the career is in the room.", tone: "text" };
            case "host_left":
                return { title: "Host away", note: "", tone: "warning" };
            case "not_live":
                return { title: "Not live", note: "", tone: "warning" };
            case "paused":
                return { title: "Paused", note: "", tone: "warning" };
            case "session_start":
                if (has(S.gate(state).waiting_for, S.live(state).me))
                    names.unshift("you");
                return names.length ? waiting(names, "The session starts when everyone is ready.") : { title: "Session starting", note: "", tone: "live" };
            case "session":
                return { title: S.race(state).session + " is on", note: "The session runs in the host's game.", tone: "live" };
            case "advancing":
                return { title: "Moving to " + (S.day(state).next ? dayText(S.day(state).next) : "the next day"), note: "", tone: "live" };
            case "ready":
                return names.length ? waiting(names, "You're ready. The day moves on when everyone is.") : { title: "Everyone is ready", note: "The day moves on.", tone: "ready", all: true };
            case "working":
                if (me && me.spectator)
                    return names.length ? waiting(names, "You're watching. You don't need to do anything.") : { title: "Everyone is ready", note: "The day moves on.", tone: "text" };
                var others = S.members(state).filter(function (m) { return m.connected && !m.spectator && (!me || m.id !== me.id); });
                if (!others.length)
                    return { title: "Only you are here", note: "Press Continue, top right, when you're done.", tone: "text" };
                var busy = others.filter(function (m) { return !m.ready; }).map(function (m) { return m.name || "A player"; });
                return waiting(["you"].concat(busy), (busy.length ? "" : "Everyone else is ready. ") + "Press Continue, top right, when you're done.");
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
            watching: !!m.spectator, text: st.text, tone: st.tone, ready: st.ready
        };
    }

    // The players the line names: everyone in seat order while they fit, else first those the room waits for.
    function fold(players, max) {
        if (players.length <= max)
            return { shown: players, more: 0 };
        var first = players.filter(function (p) { return p.awaited; }).concat(players.filter(function (p) { return !p.awaited; })).slice(0, max - 1);
        return { shown: players.filter(function (p) { return first.indexOf(p) >= 0; }), more: players.length - first.length };
    }

    function line(state) {
        var at = now(state, LINE_NAMES);
        if (!at)
            return null;
        var f = fold(S.members(state).map(function (m) { return player(state, m); }), LINE_MAX);
        return { players: f.shown, more: f.more, title: at.title, tone: at.tone, all: !!at.all };
    }

    // Those the room waits for stand first, those who are away last.
    function order(players) {
        var rank = function (p) { return p.away ? 2 : p.awaited ? 0 : 1; };
        return [0, 1, 2].reduce(function (all, n) { return all.concat(players.filter(function (p) { return rank(p) === n; })); }, []);
    }

    // The teams nobody has yet. Empty when the room has no career to read them from.
    function free(state) {
        var seats = Teams.model.seats(state);
        return seats ? Teams.model.grid(seats).free : [];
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
            players: order(S.members(state).map(function (m) { return player(state, m); })),
            free: free(state),
            names: (state.room && state.room.team_names) || {},
            events: notices.slice().sort(function (a, b) { return b.at - a.at; }).slice(0, EVENTS).map(function (n) {
                return { id: String(n.id), text: String(n.text || ""), at: n.at };
            }).filter(function (e) { return e.text; })
        };
    }

    // What changed between two lines, so only that moves.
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

    function mount(std, store) {
        if (!std.screen || std.screen.view !== "TeamManagement")
            return function () { };
        var h = Kit.h;
        var Component = std.preact.Component;
        var alive = true;
        var undo = [];
        var entered = false;
        var fallback = null;
        var nav = null;
        var bar = null;
        var showing = false;
        var parts = {};
        var native = Native.create(std);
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
                // The status bar's own classes: its panel, corner, type size and the tinted field behind each value.
                return h("div", { className: Kit.cls("mp-hub-row", props.alone && "mp-hub-alone") }, h("div", { className: "StatusBar_root teamManagement relativePosition mp-hub-line", onClick: openPage },
                    view.players.map(function (p) {
                        return h("div", { key: p.id, className: Kit.cls("StatusBar_column", p.away && "mp-hub-away"), ref: self.keep("p" + p.id) },
                            p.team ? h(Kit.TeamMark, { team: p.team, size: "s", className: "mp-hub-logo" }) : null,
                            h("div", { className: "StatusBar_label mp-hub-name" }, p.name),
                            p.text ? h("div", { className: Kit.cls("StatusBar_label", p.ready ? "mp-tone-ready" : "mp-hub-state"), ref: self.keep("s" + p.id) }, p.text) : null);
                    }),
                    view.more ? h("div", { key: "more", className: "StatusBar_column" }, h("div", { className: "StatusBar_label" }, "+" + view.more)) : null,
                    h("div", { key: "now", className: "StatusBar_column tmRightMargin" }, h("div", { className: "StatusBar_label mp-hub-now", ref: self.keep("title") }, view.title))));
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
                this.els = {};
            }

            componentDidMount() {
                var self = this;
                super.componentDidMount();
                self.last = self.state.view;
                self.redraw = function () { if (self.off) self.forceUpdate(); };
                self.drivers = Teams.model.lineups(std, self.redraw);
                self.words = Teams.model.words(std, self.redraw);
                self.follow();
                fillWatchers.push(self.redraw);
                Kit.ready().then(self.redraw);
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
                if (this.drivers)
                    this.drivers.stop();
                this.drivers = null;
            }

            follow() {
                var view = this.state.view;
                if (this.drivers)
                    this.drivers.follow(view ? view.players.filter(function (p) { return p.team; }).map(function (p) { return p.team; }) : []);
            }

            componentDidUpdate() {
                var before = this.last;
                var view = this.state.view;
                if (view === before)
                    return;
                this.last = view;
                this.follow();
                if (!before || !view)
                    return;
                if (before.now.title !== view.now.title && this.els.now)
                    Motion.swap(this.els.now);
                var seen = before.events.map(function (e) { return e.id; });
                if (view.events.length && seen.indexOf(view.events[0].id) < 0 && this.els.newest)
                    Motion.enter(this.els.newest, "drop", { sound: false });
            }

            team(p) {
                if (p.team && parts.TeamLabel)
                    return h(parts.TeamLabel, { showIcon: true, showIconBackground: true, teamID: p.team, modifiers: "constructorStandings constructor header-18 large noIconBackground" });
                return h("div", { className: "mp-hub-team" },
                    p.team ? h(Kit.TeamMark, { team: p.team, size: "s" }) : null,
                    h("div", { className: "mp-hub-team-name" }, p.team ? this.teamName(p.team) : p.watching ? "Watching" : "No team yet"));
            }

            teamName(team) {
                return Teams.model.teamName(this.state.view.names, team, this.words);
            }

            row(p) {
                var cars = p.team && this.drivers ? this.drivers.of(p.team).filter(Boolean) : [];
                var self = this;
                return h("div", { key: p.id, className: Kit.cls("DSCollectionTable_row indented", p.me && "highlightedRow", p.away && "faded") },
                    p.me ? h("div", { key: "bar", className: "DSCollectionTable_rowLeftBar highlightedRow" }) : null,
                    h("div", { key: "team", className: "DSCollectionTable_cell constructorStandings constructor mp-hub-cell-team" }, self.team(p)),
                    h("div", { key: "player", className: "DSCollectionTable_cell mp-hub-cell-player" }, h(Kit.PlayerName, { name: p.name, me: p.me, host: p.host })),
                    h("div", { key: "cars", className: "DSCollectionTable_cell mp-hub-cell-cars" }, h("div", { className: "mp-hub-cut" }, cars.map(function (name) { return self.words ? self.words.person(name) : name; }).join(", "))),
                    h("div", { key: "does", className: "DSCollectionTable_cell mp-hub-cell-does lastColumn" }, h("div", { className: p.tone === "idle" ? null : "mp-tone-" + p.tone }, p.text)));
            }

            render(props, state) {
                var self = this;
                var els = self.els;
                var view = state.view;
                var Panel = parts.Panel || "div";
                var Info = parts.Info || "div";
                var Heading = function (label) {
                    return parts.Heading ? h(parts.Heading, { label: Kit.model.gameText(label), modifiers: "unfocusablePanel" }) : h("div", { className: "mp-hub-head" }, label);
                };
                if (!view)
                    return h("div", { className: "mp-hub-page" }, h(Panel, { key: "main", rootClassName: "mp-hub-main" }, h("div", { className: "mp-hub-title" }, "You are in no room")));
                var mine = view.players.filter(function (p) { return p.me; })[0];
                var free = view.free.map(function (t) { return self.teamName(t); });
                var tile = mine && mine.team && parts.Tile && !fills["hub.compare"];
                var column = ["Team", "Player", "Drivers", "Status"].map(function (label, i) {
                    return h("div", { key: label, className: Kit.cls("DSCollectionTable_headerCell mp-hub-cell-" + ["team", "player", "cars", "does"][i], i === 3 && "endRow") }, label);
                });
                return h("div", { className: "mp-hub-page" },
                    h("div", { key: "main", className: "mp-hub-main" }, h(Panel, null,
                        h("div", { key: "top", className: "mp-hub-top", ref: self.nowRef || (self.nowRef = function (el) { els.now = el; }) },
                            h("div", { className: Kit.cls("mp-hub-title", view.now.tone !== "text" && "mp-tone-" + view.now.tone) }, view.now.title),
                            h("div", { className: "mp-hub-note" }, view.now.note || view.over)),
                        h("div", { key: "table", className: "DSCollectionTable_root", ref: self.playersRef || (self.playersRef = function (el) { els.players = el; }) },
                            h("div", { className: "DSCollectionTable_header" }, column),
                            view.players.map(function (p) { return self.row(p); })))),
                    h("div", { key: "side", className: "mp-hub-side", ref: self.sideRef || (self.sideRef = function (el) { els.side = el; }) },
                        h(Info, { modifiers: "width-600 noAnimate" },
                            tile ? h("div", { key: "tile", className: "TeamManagementStandingsTeam_logoTile mp-hub-tile" },
                                h("div", { className: "TeamManagementStandingsTeam_outline" }),
                                h(Kit.TeamMark, { team: mine.team, size: "full", className: "mp-hub-own" })) : null,
                            place("hub.compare"),
                            h("div", { key: "room", className: "mp-hub-block" }, Heading("Room"), h("div", { className: "mp-hub-line-text" }, view.over)),
                            free.length ? h("div", { key: "free", className: "mp-hub-block" }, Heading("Free teams"), h("div", { className: "mp-hub-line-text" }, free.join(", "))) : null,
                            view.events.length ? h("div", { key: "events", className: "mp-hub-block" }, Heading("Latest"),
                                view.events.map(function (e, i) {
                                    return h("div", { key: e.id, className: "mp-hub-event", ref: i === 0 ? function (el) { if (el) els.newest = el; } : undefined },
                                        h("div", { className: "mp-hub-when" }, clock(e.at)),
                                        h("div", { className: "mp-hub-what" }, e.text));
                                })) : null,
                            place("hub.chat")),
                        fills["hub.continue"] ? h("div", { key: "acts", className: "mp-hub-actions" }, place("hub.continue")) : null));
            }
        }

        // One more row on top of the game's status bar (next race, date, money), on every hub screen that has it.
        function joinStatusBar() {
            bar = native.wrap(STATUS, "TeamManagementStatusBar", {
                when: function (props) { return !showing && !props.modifiers && !props.options; },
                render: function (vnode) { return Native.append(vnode, h(Line, { key: "mp-hub" })); }
            });
            bar.ready.then(function (there) {
                if (alive && !there)
                    fallback = std.ui.mount("hub.bottom-right", Line, { alone: true }, { live: false });
            });
        }

        // The page is a screen of the hub with its own tab. The game's code outside the interface never hears its id.
        function addScreen(Nav, Data, Header) {
            var on = true;
            var original = Nav.set;
            class RoomScreen extends Component {
                render() {
                    try {
                        return h("div", { className: "mp-hub-screen" },
                            h(Header, { key: "header", breadcrumbs: [{ label: TITLE, descr: "" }] }),
                            h(RoomPage, { key: "page" }));
                    } catch (e) {
                        fail("page", e);
                        return h("div", null);
                    }
                }
            }
            var entry = {
                id: SCREEN, parent: 0, label: TITLE, descr: "", icon: "/img/icons/team.svg", isMenu: true,
                hasUIBackground: true, uiBackgroundModifier: "teamManagement finances", component: RoomScreen
            };
            var heard = function (request) {
                var was = showing;
                showing = !!request && request.screenID === SCREEN;
                if (was !== showing && bar)
                    bar.redraw();
            };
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

        // The hub draws its tabs again only when it changes screen. On Home it can do that at once.
        function redraw(Nav) {
            if (Nav && Nav.onChange && (Nav.get() || HOME) === HOME)
                Nav.onChange.dispatch({ screenID: HOME, extraProps: {}, parentOverride: 0 });
        }

        function load(id) {
            return std.game.require(id).then(null, function () { return null; });
        }

        function loadParts() {
            return Promise.all(Object.keys(PARTS).map(function (name) {
                return load(PARTS[name][0]).then(function (m) { parts[name] = (m && m[PARTS[name][1]]) || null; });
            })).then(function () { fillWatchers.slice().forEach(function (fn) { fn(); }); });
        }

        var game = std.game && typeof std.game.require === "function"
            ? Promise.all([HEADER, NAV, SCREENS].map(load))
            : Promise.resolve([]);
        joinStatusBar();
        game.then(function (found) {
            if (!alive)
                return;
            var Header = found[0] && found[0].TeamManagementHeader;
            var Nav = found[1];
            var Data = found[2];
            if (!Header || !Nav || !Nav.onChange || !Data || !Data.screens || !Data.screensLUT)
                return fail("page", "this game version has other hub screens, so the room page has no tab");
            undo.push(function () { redraw(Nav); });
            addScreen(Nav, Data, Header);
            loadParts();
            redraw(Nav);
        }).then(null, function (e) { fail("start", e); });

        return function () {
            if (!alive)
                return;
            alive = false;
            undo.splice(0).reverse().forEach(function (fn) { tidy("stop", fn); });
            if (fallback)
                fallback.remove();
            fallback = null;
            native.remove();
            release();
        };
    }

    return {
        id: "hub",
        model: { placeOf: placeOf, playerState: playerState, now: now, line: line, page: page, fold: fold, order: order, changes: changes, clock: clock },
        SCREEN: SCREEN,
        PLACES: PLACES,
        fill: fill,
        mount: mount
    };
});
