// Who runs which team: the players as a starting grid for the room page, a moment on the career hub when a team changes
// hands, and a reason on the game's own "Switch team" button. Teams are picked in the launcher; nothing here picks one.
define(["./kit", "./motion", "./native"], function (Kit, Motion, Native) {
    "use strict";

    var CUSTOM_TEAM = 32;
    var F1_TEAMS = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10];
    var SHOW_MS = 3600;
    var SKIP_AFTER_MS = 700;
    var QUEUE = 3;
    var LOCALISATION = "common/core/Localisation";
    var NAMES = "project/utils/LocalisationUtil";
    var NEW_SEASON = "project/modules/fanfareModule/components/fanfares/FanfareNewSeasonTarget";
    var SWITCH_ICON = "img/icons/swap.svg";

    function list(v) {
        return Array.isArray(v) ? v : [];
    }

    function isTeam(team) {
        return typeof team === "number" && team > 0;
    }

    // The part of the room this lane reads: the live list, or the room's own before its career plays. Null while there
    // is neither, which is no change.
    function seats(state) {
        var room = state && state.room;
        var live = room && state.live;
        var members = live && Array.isArray(live.members) ? live.members : room && room.members;
        if (!Array.isArray(members))
            return null;
        return {
            code: String(room.code || ""),
            me: (live && live.me) || room.user,
            playing: !!live && !(state.link && state.link.state === "closed"),
            names: room.team_names || {},
            members: members.map(function (m) {
                return {
                    id: m.id || m.user, name: m.name || "A player", host: !!m.host, away: m.connected === false,
                    spectator: !!m.spectator, team: isTeam(m.team) && !m.spectator ? m.team : null
                };
            })
        };
    }

    function grid(room) {
        var all = room ? room.members : [];
        var seated = all.filter(function (m) { return m.team !== null; });
        var held = seated.map(function (m) { return m.team; });
        return {
            seated: seated.filter(function (m) { return m.host; }).concat(seated.filter(function (m) { return !m.host; })),
            unseated: all.filter(function (m) { return m.team === null && !m.spectator; }),
            watching: all.filter(function (m) { return m.spectator; }),
            free: F1_TEAMS.filter(function (t) { return held.indexOf(t) < 0; })
        };
    }

    function byId(room, id) {
        return room.members.filter(function (m) { return m.id === id; })[0] || null;
    }

    function holder(room, team) {
        return room.members.filter(function (m) { return m.team === team; })[0] || null;
    }

    // What changed between two reads of one room. A first read and a read of another room change nothing.
    function changes(before, after) {
        if (!before || !after || before.code !== after.code)
            return [];
        var out = [];
        after.members.forEach(function (m) {
            var was = byId(before, m.id);
            if (m.team === null || (was && was.team === m.team))
                return;
            var had = holder(before, m.team);
            var from = was ? was.team : null;
            out.push({
                kind: had ? "handed" : from !== null ? "moved" : "taken",
                id: m.id, name: m.name, me: m.id === after.me, team: m.team, from: from,
                fromFree: from !== null && !holder(after, from), had: had ? had.name : null
            });
        });
        before.members.forEach(function (m) {
            var now = byId(after, m.id);
            if (m.team === null || holder(after, m.team) || (now && now.team !== null))
                return;
            out.push({ kind: "freed", id: m.id, name: m.name, me: m.id === after.me, team: m.team, from: null, left: !now, had: null });
        });
        return out;
    }

    // Whether a change that waited to be shown is still how the room is.
    function holds(room, change) {
        var now = room && holder(room, change.team);
        return change.kind === "freed" ? !!room && !now : !!now && now.id === change.id;
    }

    function wording(change, team) {
        var who = change.me ? "You" : change.name;
        if (change.kind === "freed")
            return { title: team(change.team) + " is free", sub: change.left ? change.name + " left the room." : who + " no longer " + (change.me ? "run" : "runs") + " it." };
        var sub = null;
        if (change.kind === "handed")
            sub = change.had + " ran it before.";
        else if (change.kind === "moved")
            sub = who + " ran " + team(change.from) + " before." + (change.fromFree ? " That team is free now." : "");
        return { title: who + " " + (change.me ? "run " : "runs ") + team(change.team), sub: sub };
    }

    function bare(text) {
        return typeof text === "string" && text.trim() && text !== "undefined" && !/^\[.*\]$/.test(text) ? text : null;
    }

    // The game's own name first: the career's database keeps names the game no longer shows, such as AlphaTauri.
    function teamName(names, team, game) {
        return bare(game && game.team(team)) || (team === CUSTOM_TEAM ? "Created team" : bare(names && names[team])) || "Team " + team;
    }

    // Why this player can't switch team in the game. A room refuses a career that comes back with another team.
    function fixed(room, team) {
        var me = room && room.playing ? byId(room, room.me) : null;
        return me && me.team !== null ? "You keep " + team(me.team) + " in this room" : null;
    }

    function join(words) {
        return words.length < 2 ? words.join("") : words.slice(0, -1).join(", ") + " and " + words[words.length - 1];
    }

    function gameWords(std, ready) {
        var localisation = null;
        var util = null;
        var say = function (text) {
            try {
                return text && localisation ? localisation.translate(text) : null;
            } catch (e) {
                return null;
            }
        };
        if (std.game && typeof std.game.require === "function")
            Promise.all([std.game.require(LOCALISATION), std.game.require(NAMES)]).then(function (m) {
                localisation = m[0] && typeof m[0].translate === "function" ? m[0] : null;
                util = m[1] && typeof m[1].teamName === "function" ? m[1] : null;
                ready();
            }).then(null, function () { return null; });
        return {
            // A name typed by a player has no brackets, and the game's translate() only takes keys.
            person: function (text) { return /^\[.*\]$/.test(String(text || "")) ? bare(say(text)) : bare(text); },
            team: function (team) {
                if (!util)
                    return null;
                try {
                    var key = util.teamName(team, false);
                    return /^\[.*\]$/.test(String(key || "")) ? say(key) : key;
                } catch (e) {
                    return null;
                }
            }
        };
    }

    // The two race drivers of each team, from the game's own data. A car reads undefined until the game says who
    // drives it, and null when nobody does.
    function lineups(std, changed) {
        var data = std.game && std.game.data;
        var teams = {};

        function clear(watch) {
            if (watch && typeof watch.remove === "function")
                watch.remove();
        }

        function car(team, prop) {
            var it = { name: undefined, person: null, id: undefined, watch: null, over: false };
            it.watch = data.watch(["Teams", "TeamsList", String(team)], prop, function (id) {
                if (it.over || id === it.id)
                    return;
                it.id = id;
                clear(it.person);
                it.person = null;
                it.name = typeof id === "number" && id <= 0 ? null : undefined;
                if (typeof id === "number" && id > 0)
                    it.person = data.watch(["Staff", String(id)], "lastName", function (name) {
                        if (it.over || it.id !== id)
                            return;
                        it.name = name || undefined;
                        changed();
                    });
                changed();
            });
            return it;
        }

        function drop(team) {
            teams[team].forEach(function (it) {
                it.over = true;
                clear(it.person);
                clear(it.watch);
            });
            delete teams[team];
        }

        return {
            follow: function (wanted) {
                if (!data || typeof data.watch !== "function")
                    return;
                Object.keys(teams).forEach(function (t) { if (wanted.indexOf(Number(t)) < 0) drop(t); });
                wanted.forEach(function (t) { if (!teams[t]) teams[t] = [car(t, "driver1ID"), car(t, "driver2ID")]; });
            },
            of: function (team) { return (teams[team] || []).map(function (it) { return it.name; }); },
            stop: function () { Object.keys(teams).forEach(drop); }
        };
    }

    // The new season's target offers "Switch team"; the button stays, off, and says why.
    function lockSwitch(vnode, why) {
        var given = vnode && vnode.attributes;
        if (!why || !given || !Array.isArray(given.buttons))
            return vnode;
        return Object.assign({}, vnode, { attributes: Object.assign({}, given, {
            buttons: given.buttons.map(function (b) {
                if (!b || !b.attributes || b.attributes.icon !== SWITCH_ICON)
                    return b;
                return Object.assign({}, b, { attributes: Object.assign({}, b.attributes, {
                    label: Kit.model.gameText(why), icon: "img/icons/lock.svg", disabled: true
                }) });
            })
        }) });
    }

    function wash(team) {
        return "linear-gradient(90deg, " + Kit.teamColour(team).fill + "66, " + Kit.teamColour(team).fill + "00)";
    }

    function view(std, store) {
        var h = std.h;

        class TeamsGrid extends std.preact.Component {
            constructor(props) {
                super(props);
                this.state = { room: seats(store.get()), turn: 0 };
                this.rows = {};
                this.refs = {};
                this.off = null;
            }

            componentDidMount() {
                var self = this;
                self.gone = false;
                self.due = false;
                var again = function () {
                    if (self.gone || self.due)
                        return;
                    self.due = true;
                    Promise.resolve().then(function () {
                        self.due = false;
                        if (!self.gone)
                            self.setState({ turn: self.state.turn + 1 });
                    });
                };
                self.words = gameWords(std, again);
                self.drivers = lineups(std, again);
                self.last = self.state.room;
                self.off = store.watch(seats, function (room) { self.take(room); });
                self.follow(self.state.room);
                Kit.ready().then(again, again);
                grid(self.state.room).seated.forEach(function (m, i) {
                    Motion.enter(self.rows[m.id], "rise", { order: i, sound: false });
                });
            }

            componentWillUnmount() {
                this.gone = true;
                if (this.off)
                    this.off();
                if (this.drivers)
                    this.drivers.stop();
                Object.keys(this.rows).forEach(function (id) { if (this.rows[id]) Motion.stop(this.rows[id]); }, this);
                this.rows = {};
                this.refs = {};
            }

            follow(room) {
                this.drivers.follow(grid(room).seated.map(function (m) { return m.team; }));
            }

            take(room) {
                var self = this;
                if (self.gone || !room)
                    return;
                var news = changes(self.last, room);
                self.last = room;
                self.follow(room);
                self.setState({ room: room }, function () {
                    news.forEach(function (n) {
                        if (n.kind !== "freed" && !self.gone)
                            Motion.enter(self.rows[n.id], "join", { colour: Kit.teamColour(n.team).fill });
                    });
                });
            }

            hold(id) {
                var self = this;
                return self.refs[id] || (self.refs[id] = function (el) {
                    if (el)
                        self.rows[id] = el;
                    else
                        delete self.rows[id];
                });
            }

            name(team) {
                return teamName(this.state.room.names, team, this.words);
            }

            seat(m, me, low) {
                var self = this;
                var cars = self.drivers ? self.drivers.of(m.team) : [];
                return h("div", { key: m.id, className: "mp-teams-slot" + (low ? " mp-teams-low" : "") },
                    h("div", { className: "mp-teams-seat", ref: self.hold(m.id) },
                        h("div", { className: "mp-teams-wash", style: { backgroundImage: wash(m.team) } }),
                        h("div", { className: "mp-teams-block", style: { backgroundColor: Kit.teamVar(m.team) } },
                            h(Kit.TeamMark, { team: m.team, size: "l", onTeam: true })),
                        h("div", { className: "mp-teams-who" },
                            h(Kit.PlayerName, { name: m.name, me: m.id === me, host: m.host, away: m.away, size: "l" }),
                            h("div", { className: "mp-teams-team", style: { color: Kit.teamColour(m.team).text } },
                                self.name(m.team) + (m.team === CUSTOM_TEAM ? ", created by " + (m.id === me ? "you" : m.name) : ""))),
                        h("div", { className: "mp-teams-cars" }, cars.map(function (name, i) {
                            if (name === undefined)
                                return null;
                            return h("div", { key: i, className: "mp-teams-car" + (name === null ? " mp-dim" : "") },
                                name === null ? "No driver" : self.words.person(name));
                        }))));
            }

            render() {
                var self = this;
                var room = self.state.room;
                if (!room)
                    return null;
                var g = grid(room);
                var people = function (all) { return join(all.map(function (m) { return m.id === room.me ? "You" : m.name; })); };
                var one = function (all) { return all.length === 1 && all[0].id !== room.me; };
                return h("div", { className: "mp-teams" },
                    h("div", { className: "mp-teams-grid" }, g.seated.map(function (m, i) { return self.seat(m, room.me, i % 2 === 1); })),
                    g.unseated.length ? h(Kit.Text, { size: "m" }, people(g.unseated) + (one(g.unseated) ? " has" : " have") + " no team yet.") : null,
                    g.watching.length ? h(Kit.Text, { size: "m" }, people(g.watching) + (one(g.watching) ? " is" : " are") + " watching.") : null,
                    g.free.length && g.seated.length ? h("div", { className: "mp-teams-free" },
                        h(Kit.Text, { size: "s", dim: true }, "Free teams"),
                        h("div", { className: "mp-teams-names" }, g.free.map(function (t) { return h("div", { key: t, className: "mp-teams-name" }, self.name(t)); })),
                        h(Kit.Text, { size: "s", dim: true }, "New players pick one in the launcher when they join.")) : null);
            }
        }

        return TeamsGrid;
    }

    function Moment(props) {
        var h = props.std.h;
        var c = props.change;
        return h("div", { className: "mp-teams-moment", ref: props.hold },
            h("div", { className: "mp-teams-wash", style: { backgroundImage: wash(c.team) } }),
            h("div", { className: "mp-teams-block", style: { backgroundColor: Kit.teamVar(c.team) } },
                h(Kit.TeamMark, { team: c.team, size: "l", onTeam: true })),
            h(Kit.Title, { size: "l", text: props.words.title, sub: props.words.sub || undefined }));
    }

    function mount(std, store) {
        var release = Kit.use(std);
        var native = Native.create(std);
        var target = null;
        var words = gameWords(std, function () { if (target) target.redraw(); });
        var room = seats(store.get());
        var queue = [];
        var showing = null;
        var over = false;

        var name = function (team) { return teamName(room.names, team, words); };
        if (std.screen && std.screen.view === "TeamManagement")
            target = native.wrap(NEW_SEASON, "_FanfareNewSeasonObjectives", {
                render: function (vnode) { return lockSwitch(vnode, fixed(room, name)); }
            });

        function free() {
            return !!(std.screen && std.screen.is && std.screen.is("hub")) && !(std.menu && std.menu.isOpen) && !native.dialogOpen();
        }

        function next() {
            if (over || showing)
                return;
            if (!free()) {
                queue = [];
                return;
            }
            queue = queue.filter(function (c) { return holds(room, c); });
            if (queue.length)
                show(queue.shift());
        }

        function show(change) {
            var el = null;
            var began = Date.now();
            var it = { timer: null, handle: null, leaving: false, end: null };
            var skip = function () { if (Date.now() - began >= SKIP_AFTER_MS) leave(); };
            var leave = function () {
                if (it.leaving || showing !== it)
                    return;
                it.leaving = true;
                clearTimeout(it.timer);
                var done = function () {
                    if (showing === it) {
                        it.end();
                        next();
                    }
                };
                Promise.resolve(Motion.leave(el, "left")).then(done, done);
            };
            it.end = function () {
                clearTimeout(it.timer);
                window.removeEventListener("keydown", skip, true);
                window.removeEventListener("mousedown", skip, true);
                if (el)
                    Motion.stop(el);
                if (it.handle)
                    it.handle.remove();
                if (showing === it)
                    showing = null;
            };
            showing = it;
            window.addEventListener("keydown", skip, true);
            window.addEventListener("mousedown", skip, true);
            it.timer = setTimeout(leave, SHOW_MS);
            it.handle = std.ui.mount("hub", Moment, {
                std: std, change: change,
                words: wording(change, name),
                hold: function (node) { if (node) el = node; }
            }, { live: false });
            Kit.ready().then(function () { if (showing === it) it.handle.update({}); }, function () { return null; });
            Motion.enter(el, change.kind === "freed" ? "left" : "join", { colour: Kit.teamColour(change.team).fill });
        }

        var off = store.watch(seats, function (now) {
            if (!now)
                return;
            if (room && room.code !== now.code)
                queue = [];
            queue = queue.concat(changes(room, now)).slice(-QUEUE);
            room = now;
            if (target)
                target.redraw();
            next();
        });
        var screen = std.events && std.events.on ? std.events.on("screen", function () {
            if (showing && !free()) {
                queue = [];
                showing.end();
            }
        }) : null;

        return function () {
            if (over)
                return;
            over = true;
            queue = [];
            off();
            if (screen && typeof screen.remove === "function")
                screen.remove();
            if (showing)
                showing.end();
            native.remove();
            release();
        };
    }

    return {
        id: "teams",
        model: {
            seats: seats, grid: grid, changes: changes, holds: holds, wording: wording, teamName: teamName,
            fixed: fixed, lockSwitch: lockSwitch, join: join, lineups: lineups
        },
        view: view,
        mount: mount
    };
});
