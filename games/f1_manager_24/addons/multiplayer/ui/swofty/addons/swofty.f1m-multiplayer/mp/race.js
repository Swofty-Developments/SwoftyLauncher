// Race control for a room: messages in the game's own race control banner, and the host's race control page.
// The game's message queue belongs to its engine and is never written to. A message of ours waits until the game's own
// place is empty, and leaves at once when the game has something to say.
define(["./kit", "./motion"], function (Kit, Motion) {
    "use strict";

    var RW = "project/modules/raceWeekend/";
    var USER_PAUSE = 2;
    var RATES = [1, 2, 4, 8, 16];

    // Lower goes first. `ms` is the time on screen (the game's own: 5000, long ones 6500), `ttl` how long it may wait.
    var KINDS = {
        decision: { rank: 0, ms: 6500, ttl: 120000 },
        fia: { rank: 1, ms: 6500, ttl: 120000 },
        pause: { rank: 2, ms: 5000, ttl: 15000 },
        stands: { rank: 2, ms: 5000, ttl: 15000 },
        lost: { rank: 3, ms: 5000, ttl: 30000 },
        report: { rank: 4, ms: 5000, ttl: 60000 },
        ask: { rank: 4, ms: 5000, ttl: 20000 },
        ending: { rank: 5, ms: 5000, ttl: 20000 },
        rate: { rank: 6, ms: 3500, ttl: 6000 },
        back: { rank: 7, ms: 4000, ttl: 20000 },
        joined: { rank: 7, ms: 4000, ttl: 20000 },
        left: { rank: 7, ms: 4000, ttl: 20000 }
    };
    var OFFICIAL_RANK = 1;
    var QUEUE_MAX = 12;
    var UNROLL_MS = 600;
    var HIDE_MS = 400;
    var GAP_MS = 400;
    var RETRY_MS = 500;
    var SEEN_MS = 3000;
    var TEXT_MAX = 90;
    var NAME_MAX = 20;

    var REASONS = { contact: "contact", track_limits: "track limits", pit_lane: "a pit lane incident", unsafe: "unsafe driving", other: "an incident" };
    var RULINGS = [
        { id: "none", decision: "none", label: "No further action" },
        { id: "warning", decision: "warning", label: "Warning" },
        { id: "time5", decision: "time_penalty", label: "5 seconds", seconds: 5, career: true },
        { id: "time10", decision: "time_penalty", label: "10 seconds", seconds: 10, career: true },
        { id: "drive", decision: "drive_through", label: "Drive-through", career: true },
        { id: "stopgo", decision: "stop_go", label: "Stop-go", career: true },
        { id: "grid3", decision: "position_drop", label: "3 places", grid_places: 3, career: true },
        { id: "grid5", decision: "position_drop", label: "5 places", grid_places: 5, career: true },
        { id: "lap", decision: "lap_deleted", label: "Delete the lap", lap: true, career: true },
        { id: "dsq", decision: "disqualified", label: "Disqualify", career: true }
    ];

    function list(v) {
        return Array.isArray(v) ? v : [];
    }

    // The game reads [..] in a text as a key of its own.
    function clean(text, max) {
        var s = String(text === null || text === undefined ? "" : text).replace(/[\[\]]/g, "").replace(/\s+/g, " ").trim();
        return s.length > max ? s.slice(0, max - 1).trim() + "…" : s;
    }

    function joined(names) {
        if (names.length > 3)
            return names.length + " players";
        return names.length < 2 ? names.join("") : names.slice(0, -1).join(", ") + " and " + names[names.length - 1];
    }

    function plural(n, one, many) {
        return n + " " + (n === 1 ? one : many);
    }

    function facts(state) {
        var live = (state && state.room && state.live) || null;
        if (!live)
            return null;
        var people = {};
        var host = null;
        list(live.members).forEach(function (m) {
            people[m.id] = { id: m.id, name: clean(m.name, NAME_MAX) || "A player", team: typeof m.team === "number" ? m.team : null, on: m.connected !== false, watching: !!m.spectator, host: !!m.host };
            if (m.host)
                host = m.id;
        });
        var race = live.race || null;
        return {
            me: live.me,
            host: host,
            isHost: !!(people[live.me] && people[live.me].host),
            gate: !!(race && race.gate),
            racing: !!(race && race.session !== null && race.session !== undefined),
            people: people,
            rate: race && typeof race.rate === "number" ? race.rate : null,
            myAsk: race && typeof race.my_ask === "number" ? race.my_ask : null,
            asks: race ? list(race.asks) : [],
            pausedBy: race && race.paused && race.paused.by !== undefined ? race.paused.by : null,
            stands: live.paused ? live.paused.member || live.paused.name || "?" : null,
            standsName: live.paused ? clean(live.paused.name, NAME_MAX) : null
        };
    }

    // What changed between two looks at the room, as messages for this player.
    function changes(prev, next) {
        var out = [];
        if (!prev || !next || prev.me !== next.me)
            return out;
        var who = function (id) { return next.people[id] || prev.people[id] || { name: "A player", team: null }; };
        var say = function (kind, id, more) {
            var p = who(id);
            out.push(Object.assign({ kind: kind, person: id, name: p.name, team: p.team, watching: p.watching, host: p.host }, more || {}));
        };
        Object.keys(next.people).forEach(function (id) {
            var now = next.people[id];
            var was = prev.people[id];
            if (id === String(next.me))
                return;
            if (!was) {
                if (now.on)
                    say("joined", id);
            }
            else if (was.on && !now.on)
                say("lost", id);
            else if (!was.on && now.on)
                say("back", id);
        });
        Object.keys(prev.people).forEach(function (id) {
            if (!next.people[id] && id !== String(next.me))
                say("left", id);
        });
        if (next.host !== null && !next.isHost && prev.rate !== null && next.rate !== null && prev.rate !== next.rate)
            say("rate", next.host, { rate: next.rate, from: prev.rate, asked: prev.myAsk === next.rate });
        if (prev.pausedBy !== next.pausedBy) {
            var by = next.pausedBy !== null ? next.pausedBy : prev.pausedBy;
            if (by !== next.me)
                say("pause", by, { paused: next.pausedBy !== null });
        }
        if (next.stands !== null && prev.stands !== next.stands && next.stands !== next.me)
            say("stands", next.stands, next.people[next.stands] ? null : { name: next.standsName || "A player" });
        if (next.isHost)
            next.asks.forEach(function (a) {
                var same = prev.asks.some(function (b) { return b.member === a.member && b.rate === a.rate; });
                if (!same && a.rate !== next.rate)
                    say("ask", a.member, { rate: a.rate });
            });
        return out;
    }

    function rulingText(body, driver) {
        var name = clean(driver, NAME_MAX) || (body.car >= 0 ? "Car " + body.car : "The driver");
        var said = {
            none: "no further action",
            warning: "warning",
            time_penalty: (body.seconds || 0) + " second penalty",
            drive_through: "drive-through penalty",
            stop_go: "stop-go penalty",
            position_drop: "grid drop, " + plural(body.grid_places || 0, "place", "places"),
            lap_deleted: "lap " + (body.lap || "") + " deleted" + (body.strikes ? ", strike " + body.strikes : ""),
            disqualified: "disqualified"
        }[body.decision];
        return name + ": " + (said || "a decision was made");
    }

    function rulingOffer(body, driver) {
        var name = clean(driver, NAME_MAX) || "Car " + body.car;
        return {
            none: "No further action for " + name,
            warning: "Warn " + name,
            time_penalty: "Give " + name + " a " + body.seconds + " second penalty",
            drive_through: "Give " + name + " a drive-through penalty",
            stop_go: "Give " + name + " a stop-go penalty",
            position_drop: "Drop " + name + " " + plural(body.grid_places || 0, "place", "places") + " on the grid",
            lap_deleted: "Delete lap " + body.lap + " of " + name,
            disqualified: "Disqualify " + name
        }[body.decision];
    }

    function topicMessage(t, isHost, driverOf) {
        var body = (t && t.body) || {};
        var id = "topic-" + (t && t.id);
        switch (t && t.topic) {
            case "racecontrol.decision":
                return { kind: "decision", id: id, text: rulingText(body, driverOf(body)) };
            case "racecontrol.fia":
                return body.text ? { kind: "fia", id: id, text: body.text } : null;
            case "racecontrol.proposal":
                return isHost ? { kind: "report", id: id, text: body.text || "A penalty is proposed" } : null;
            case "racecontrol.report":
                return isHost ? { kind: "report", id: id, text: clean(t.from, NAME_MAX) + " reports " + (REASONS[body.kind] || REASONS.other) + (body.lap ? ", lap " + body.lap : "") } : null;
            default:
                return null;
        }
    }

    // One message per session, when little is left. `s` is std.race.session.
    function ending(s) {
        if (!s || !s.inSession || s.state !== "active" || s.redFlag)
            return null;
        if (s.kind === "race" || s.kind === "sprint") {
            var left = s.totalLaps && s.lap ? s.totalLaps - s.lap + 1 : null;
            return left !== null && left > 1 && left <= 3 && s.totalLaps > 5 ? { kind: "ending", text: left + " laps to go" } : null;
        }
        var t = s.timeRemaining;
        if (typeof t !== "number" || t <= 20 || t > 120)
            return null;
        var min = Math.ceil(t / 60);
        return { kind: "ending", text: (clean(s.acronym || s.label, 24) || "Session") + " ends in " + plural(min, "minute", "minutes") };
    }

    var OPPOSITE = { lost: "back", back: "lost" };
    var CROWD = { lost: 1, back: 1, joined: 1, left: 1 };

    function createQueue() {
        var items = [];
        var serial = 0;

        function find(kind) {
            return items.filter(function (x) { return x.kind === kind; })[0] || null;
        }

        function drop(item) {
            items = items.filter(function (x) { return x !== item; });
        }

        function pushPerson(m, now) {
            var other = OPPOSITE[m.kind] && find(OPPOSITE[m.kind]);
            if (other && other.people.some(function (p) { return p.id === m.person; })) {
                other.people = other.people.filter(function (p) { return p.id !== m.person; });
                if (!other.people.length)
                    drop(other);
                return false;
            }
            var same = find(m.kind);
            var person = { id: m.person, name: m.name, team: m.team, host: m.host, watching: m.watching };
            if (!same)
                items.push({ n: ++serial, kind: m.kind, people: [person], at: now });
            else if (!same.people.some(function (p) { return p.id === m.person; }))
                same.people.push(person);
            return true;
        }

        return {
            // False when the message cancels one that nobody has seen yet, or repeats one.
            push: function (m, now) {
                if (!KINDS[m.kind])
                    return false;
                if (CROWD[m.kind])
                    return pushPerson(m, now);
                var old = find(m.kind);
                if (m.kind === "pause" && old) {
                    drop(old);
                    if (old.paused !== m.paused)
                        return false;
                }
                if (m.kind === "rate" && old) {
                    drop(old);
                    if (old.from === m.rate)
                        return false;
                    m = Object.assign({}, m, { from: old.from });
                }
                if (m.kind === "ask")
                    items = items.filter(function (x) { return x.kind !== "ask" || x.person !== m.person; });
                if (m.kind === "report" && old) {
                    old.count = (old.count || 1) + 1;
                    return true;
                }
                if (m.kind === "ending" || m.kind === "stands")
                    drop(old);
                if (m.id && items.some(function (x) { return x.id === m.id; }))
                    return false;
                items.push(Object.assign({}, m, { n: ++serial, at: now }));
                if (items.length > QUEUE_MAX)
                    drop(items.slice().sort(function (a, b) { return KINDS[b.kind].rank - KINDS[a.kind].rank || a.n - b.n; })[0]);
                return true;
            },
            again: function (item) {
                items.push(item);
            },
            next: function (now) {
                items = items.filter(function (x) { return now - x.at <= KINDS[x.kind].ttl; });
                var best = items.slice().sort(function (a, b) { return KINDS[a.kind].rank - KINDS[b.kind].rank || a.n - b.n; })[0] || null;
                drop(best);
                return best;
            },
            size: function () { return items.length; },
            clear: function () { items = []; }
        };
    }

    // The two parts of the banner. `team` null and `official` true: the game's own race control look.
    function compose(item) {
        var official = { title: null, official: true, team: null };
        if (CROWD[item.kind]) {
            var one = item.people.length === 1 ? item.people[0] : null;
            var text = {
                lost: one && one.host ? "Lost the connection. The room waits" : one && one.watching ? "Lost the connection" : "Lost the connection. The AI drives on",
                back: one && one.watching ? "Is watching again" : one ? "Is back" : "Are back",
                joined: one && one.watching ? "Is watching" : "Joined the room",
                left: "Left the room"
            }[item.kind];
            return { title: joined(item.people.map(function (p) { return p.name; })), team: one ? one.team : null, official: false, text: text };
        }
        if (item.kind === "pause")
            return { title: item.name, team: item.team, official: false, text: item.paused ? "Paused the race for everyone" : "Started the race again" };
        if (item.kind === "stands")
            return { title: item.name, team: item.team, official: false, text: "Their game isn't ready. The room waits" };
        if (item.kind === "rate")
            return { title: item.name, team: item.team, official: false, text: "Speed " + item.rate + "x" + (item.asked ? ", as you asked" : "") };
        if (item.kind === "ask")
            return { title: item.name, team: item.team, official: false, text: "Asks for " + item.rate + "x" };
        if (item.kind === "report" && item.count > 1)
            return Object.assign(official, { text: item.count + " new cases for the stewards" });
        return Object.assign(official, { text: clean(item.text, TEXT_MAX) });
    }

    // Shows one message at a time. io: now(), later(ms, fn) -> cancel, busy() (the game shows its own), draw(shown|null).
    function createStage(queue, io) {
        var current = null;
        var timers = [];
        var wait = null;
        var stopped = false;

        function later(ms, fn) {
            timers.push(io.later(ms, fn));
        }

        function clearTimers() {
            timers.forEach(function (cancel) { cancel(); });
            timers = [];
        }

        function rest(ms) {
            if (wait)
                wait();
            wait = io.later(ms, function () { wait = null; poke(); });
        }

        function phase(name) {
            current.phase = name;
            io.draw(current);
        }

        function leave() {
            clearTimers();
            current = null;
            io.draw(null);
            if (queue.size())
                rest(GAP_MS);
        }

        function hide() {
            clearTimers();
            phase("hide");
            later(HIDE_MS, leave);
        }

        function poke() {
            if (stopped || current || wait || !queue.size())
                return;
            if (io.busy())
                return rest(RETRY_MS);
            var item = queue.next(io.now());
            if (!item)
                return;
            current = { item: item, view: compose(item), since: io.now(), phase: "show" };
            io.draw(current);
            later(UNROLL_MS, function () { phase("unroll"); });
            later(KINDS[item.kind].ms - HIDE_MS, hide);
        }

        return {
            say: function (m) {
                if (stopped || !queue.push(m, io.now()))
                    return;
                var shown = current && current.phase !== "hide" ? current.item : null;
                if (shown && (shown.kind === m.kind && (m.kind === "pause" || m.kind === "rate") || KINDS[m.kind].rank <= OFFICIAL_RANK && KINDS[shown.kind].rank > KINDS.lost.rank))
                    hide();
                poke();
            },
            // The game has a message: ours goes now. A ruling cut short comes back once.
            yieldNow: function () {
                if (current) {
                    var item = current.item;
                    var cut = io.now() - current.since < SEEN_MS && KINDS[item.kind].rank <= KINDS.lost.rank && !item.again;
                    clearTimers();
                    current = null;
                    io.draw(null);
                    if (cut)
                        queue.again(Object.assign(item, { again: true }));
                }
                if (queue.size())
                    rest(RETRY_MS);
            },
            poke: poke,
            stop: function () {
                stopped = true;
                clearTimers();
                if (wait)
                    wait();
                wait = null;
                queue.clear();
                if (current) {
                    current = null;
                    io.draw(null);
                }
            }
        };
    }

    // The incidents the host has not ruled on, oldest first.
    function openCases(topics, dismissed) {
        var out = [];
        list(topics).forEach(function (t) {
            var b = t.body || {};
            if (t.topic === "racecontrol.report")
                out.push({ key: "r" + t.id, topic: t.id, report: b.id, car: b.car, lap: b.lap || null, driver: null, text: clean(t.from, NAME_MAX) + " reports " + (REASONS[b.kind] || REASONS.other), note: clean(b.text, 200) });
            else if (t.topic === "racecontrol.proposal")
                out.push({ key: "p" + t.id, topic: t.id, report: null, car: null, lap: null, driver: b.driver, race: b.race, text: clean(b.text, 120) || "A penalty is proposed", note: "", pick: b.seconds === 10 ? "time10" : "time5" });
            else if (t.topic === "racecontrol.decision")
                out = out.filter(function (c) {
                    if (c.report !== null)
                        return !(b.report === c.report && b.car === c.car);
                    return !(b.driver === c.driver && b.decision === "time_penalty");
                });
        });
        return out.filter(function (c) { return !(dismissed && dismissed[c.key]); });
    }

    // A ruling that changes the results needs the career's race and driver ids; without them only words are left.
    function rulingsFor(target, race) {
        var career = !!target && target.driver !== null && target.driver !== undefined && race !== null && race !== undefined;
        return RULINGS.filter(function (r) { return (!r.career || career) && (!r.lap || !!(target && target.lap)); });
    }

    function rulingBody(target, ruling, race) {
        var body = { report: target.report === undefined ? null : target.report, car: target.car, decision: ruling.decision };
        if (ruling.career) {
            body.race = race;
            body.driver = target.driver;
        }
        if (ruling.seconds)
            body.seconds = ruling.seconds;
        if (ruling.grid_places)
            body.grid_places = ruling.grid_places;
        if (ruling.lap)
            body.lap = target.lap;
        return body;
    }

    function playerRows(state) {
        var live = (state && state.live) || {};
        var gate = (live.race && live.race.gate) || null;
        var waiting = gate ? list(gate.waiting_for) : [];
        var parts = gate ? list(gate.parts).map(function (p) { return p.member; }) : [];
        var asks = {};
        list(live.race && live.race.asks).forEach(function (a) { asks[a.member] = a.rate; });
        return list(live.members).map(function (m) {
            var s = m.connected === false ? ["lost", "Not connected"]
                : m.spectator ? ["idle", "Watching"]
                    : m.blocked || (m.live && list(m.live.missing).length) ? ["warning", "Game not ready"]
                        : parts.indexOf(m.id) >= 0 ? ["warning", "Needs parts"]
                            : waiting.indexOf(m.id) >= 0 ? ["waiting", "Not ready yet"]
                                : gate ? ["ready", "Ready"] : ["live", "Racing"];
            var ask = asks[m.id];
            return { id: m.id, name: clean(m.name, 28) || "Player", team: m.team, me: m.id === live.me, host: !!m.host, tone: s[0], text: s[1], ask: ask !== undefined && ask !== live.race.rate ? ask : null };
        });
    }

    function pageModel(state, session) {
        var live = (state && state.live) || {};
        var race = live.race || {};
        var gate = race.gate || null;
        var running = !!(session && session.inSession);
        var paused = running && !!session.paused;
        var laps = running && session.totalLaps ? "Lap " + (session.lap || 0) + " of " + session.totalLaps : null;
        return {
            running: running,
            paused: paused,
            title: gate ? "Waiting to start" : paused ? "Paused" : running ? "Running" : "No session",
            over: running ? [clean(session.label || session.stageName, 30), laps].filter(Boolean).join(", ") : "Race control",
            rate: typeof race.rate === "number" ? race.rate : null,
            canPause: running,
            canRate: running,
            players: playerRows(state),
            without: gate ? list(gate.can_start_without) : []
        };
    }

    var model = {
        KINDS: KINDS, RULINGS: RULINGS, facts: facts, changes: changes, topicMessage: topicMessage, ending: ending,
        createQueue: createQueue, compose: compose, createStage: createStage, openCases: openCases, rulingsFor: rulingsFor,
        rulingBody: rulingBody, rulingText: rulingText, rulingOffer: rulingOffer, playerRows: playerRows, pageModel: pageModel, clean: clean
    };

    function Banner(props) {
        var h = props.std.h;
        var shown = props.shown;
        if (!shown)
            return null;
        var v = shown.view;
        var mod = "accent " + shown.phase;
        var c = function (part) { return "RaceControlNotification_" + part + " " + mod; };
        var colour = v.team ? Kit.teamColour(v.team) : null;
        var fill = colour ? { backgroundColor: colour.fill } : undefined;
        var Texture = props.Texture;
        return h("div", { className: "mp-rc-place" },
            h("div", { key: shown.item.n, className: c("root") },
                h("div", { className: c("glassBorder") }),
                h("div", { className: c("container") },
                    h("div", { className: c("right") },
                        h("div", { className: c("rightBackgroundColor") }),
                        h("div", { className: c("rightBackground") }),
                        h("div", { className: c("label") }, v.text)),
                    h("div", { className: c("left"), style: fill },
                        h("div", { className: c("leftBackground"), style: fill }),
                        h("div", { className: "RaceControlNotification_titleContainer" },
                            h("div", { className: c("title"), style: { color: colour ? colour.ink : "#F7F4F1" } }, v.official ? props.official : v.title))),
                    v.official || v.team ? h("div", { className: c("iconFrame"), style: fill },
                        v.official
                            ? Texture ? h(Texture, { rootClassName: c("icon"), src: "Logos/FIA" }) : null
                            : h(Kit.TeamMark, { team: v.team, size: "s", onTeam: true })) : null)));
    }

    function Entry(props) {
        var h = props.std.h;
        if (!props.on)
            return null;
        return h("div", { className: "mp-rc-entry", onClick: props.open },
            h("div", { className: "mp-rc-entry-text" }, props.count ? "Race control, " + props.count + " open" : "Race control"),
            h("div", { className: "mp-rc-entry-line" }));
    }

    function buildPage(std, store, act, tools) {
        var h = std.h;

        class RaceControlPage extends std.preact.Component {
            constructor(props) {
                super(props);
                this.state = { target: null, ruling: null, sending: null, said: null, dismissed: {} };
            }

            componentDidMount() {
                if (this.base)
                    Motion.enter(this.base, "fade");
            }

            componentWillUnmount() {
                this.gone = true;
                if (this.base)
                    Motion.stop(this.base);
            }

            send(what, promise, done) {
                var self = this;
                self.setState({ sending: what, said: null });
                Promise.resolve(promise).then(null, function () { return { ok: false, reason: null }; }).then(function (r) {
                    if (self.gone)
                        return;
                    var ok = !!(r && r.ok);
                    self.setState(Object.assign({ sending: null, said: ok ? null : (r && r.reason) || "That didn't work. Try again." }, ok && done ? done : {}));
                });
            }

            targets() {
                return list(std.race.cars).map(function (car) {
                    var d = car.driver || {};
                    return { key: "c" + car.carId, report: null, car: car.carId, team: car.teamId, lap: null, code: clean(d.code, 4) || String(car.carId), name: clean(d.lastName || d.fullName, NAME_MAX), driver: d.staffId === undefined ? null : d.staffId };
                });
            }

            choose(target, ruling) {
                this.setState({ target: target, ruling: ruling || null, said: null });
            }

            chooseCase(c, cars) {
                var car = cars.filter(function (x) { return c.car !== null ? x.car === c.car : x.driver === c.driver; })[0];
                if (!car)
                    return this.setState({ said: "That car isn't in this session.", target: null, ruling: null });
                this.choose(Object.assign({}, car, { key: c.key, report: c.report, lap: c.lap, race: c.race, proposed: c.report === null }), c.pick);
            }

            controls(m) {
                var self = this;
                var busy = !!self.state.sending;
                return h("div", { className: "mp-rc-controls" },
                    h(Kit.Title, { size: "hero", over: m.over, tone: m.paused ? "waiting" : null }, m.title),
                    m.canPause ? h("div", { className: "mp-rc-pause" },
                        h(Kit.Button, { size: "l", icon: m.paused ? "live" : "pause", label: m.paused ? "Resume for everyone" : "Pause for everyone",
                            onSelect: function () { self.setState({ said: tools.pause(!m.paused) ? null : "The game's pause can't be reached. Use its own pause button." }); } })) : null,
                    m.canRate ? h("div", { className: "mp-rc-rates" }, RATES.map(function (r) {
                        var on = m.rate === r;
                        return h("div", { key: "x" + r, className: Kit.cls("mp-rc-rate", on && "mp-rc-rate-on", busy && "mp-dim"),
                            onClick: function () { if (!busy && !on) self.send("rate", act.rate({ rate: r })); } },
                            h("div", { className: "mp-rc-rate-text" }, r + "x"),
                            h("div", { className: "mp-rc-rate-line" }));
                    })) : null);
            }

            players(m) {
                var self = this;
                var busy = !!self.state.sending;
                return h("div", { className: "mp-rc-players" },
                    h(Kit.Title, { size: "m" }, "Players"),
                    m.players.map(function (p) {
                        return h(Kit.Row, { key: p.id, team: p.team, title: h(Kit.PlayerName, { name: p.name, me: p.me, host: p.host, away: p.tone === "lost" }),
                            state: p.tone, stateText: p.ask && m.canRate || m.paused && p.tone === "live" ? null : p.text, note: p.ask ? "Asks for " + p.ask + "x" : null,
                            end: p.ask && m.canRate ? h(Kit.Button, { label: "Set " + p.ask + "x", disabled: busy, onSelect: function () { self.send("rate", act.rate({ rate: p.ask })); } }) : null });
                    }),
                    m.without.length ? h("div", { className: "mp-rc-without" },
                        h(Kit.Button, { label: "Start without them", disabled: busy, onSelect: function () { self.send("advance", act.advance({ without: m.without })); } })) : null);
            }

            stewards(session) {
                var self = this;
                var st = self.state;
                var busy = !!st.sending;
                var state = store.get();
                var cars = self.targets();
                var cases = openCases(state.topics, st.dismissed);
                var entrants = state.racecontrol && state.racecontrol.entrants;
                var target = st.target;
                var race = target && target.race !== undefined ? target.race : entrants && entrants.race !== undefined ? entrants.race : null;
                var rulings = target ? rulingsFor(target, race) : [];
                var chosen = rulings.filter(function (r) { return r.id === st.ruling; })[0] || null;
                if (!cars.length || !session.inSession)
                    return h("div", { className: "mp-rc-stewards" },
                        h(Kit.Title, { size: "m" }, "Decisions"),
                        h(Kit.Text, { dim: true }, "You can decide on incidents while a session runs."));
                return h("div", { className: "mp-rc-stewards" },
                    h(Kit.Title, { key: "title", size: "m" }, "Decisions"),
                    cases.length ? h("div", { key: "reports", className: "mp-rc-label" }, "Reports") : null,
                    cases.length ? h("div", { key: "cases", className: "mp-rc-cases" }, cases.map(function (c) {
                        return h(Kit.Row, { key: c.key, size: "l", title: c.text + (c.lap ? ", lap " + c.lap : ""), note: c.note || null, selected: !!target && target.key === c.key,
                            onSelect: function () { self.chooseCase(c, cars); } });
                    })) : null,
                    h("div", { key: "choose", className: "mp-rc-label" }, "Choose a driver"),
                    h("div", { key: "cars", className: "mp-rc-cars" }, cars.map(function (c) {
                        return h("div", { key: c.key, className: Kit.cls("mp-rc-car", target && target.car === c.car && "mp-rc-car-on"), onClick: function () { self.choose(c); } },
                            h("div", { className: "mp-rc-car-edge", style: { backgroundColor: Kit.teamVar(c.team) } }),
                            h("div", { className: "mp-rc-car-code" }, c.code));
                    })),
                    target ? h("div", { key: "ruling", className: "mp-rc-ruling" },
                        h(Kit.Title, { size: "l", team: target.team }, target.name || target.code),
                        h("div", { className: "mp-rc-choices" }, rulings.map(function (r) {
                            return h("div", { key: r.id, className: Kit.cls("mp-rc-choice", chosen === r && "mp-rc-choice-on"), onClick: function () { self.setState({ ruling: r.id, said: null }); } }, r.label);
                        })),
                        chosen ? h(Kit.Button, { size: "l", kind: chosen.decision === "disqualified" ? "danger" : "main", disabled: busy, label: rulingOffer(rulingBody(target, chosen, race), target.name),
                            onSelect: function () {
                                self.send("decision", act.topic({ topic: "racecontrol.decision", body: rulingBody(target, chosen, race) }), { target: null, ruling: null });
                            } }) : null,
                        target.proposed ? h(Kit.Button, { kind: "quiet", label: "Dismiss the proposal", onSelect: function () {
                            var gone = Object.assign({}, st.dismissed);
                            gone[target.key] = true;
                            self.setState({ dismissed: gone, target: null, ruling: null });
                        } }) : null,
                        chosen && chosen.career ? h(Kit.Text, { size: "s", dim: true }, "Everyone sees it now. The results change when the room goes to the next day.") : null) : null);
            }

            render() {
                var state = store.get();
                var session = std.race.session || {};
                var m = pageModel(state, session);
                return h("div", { className: "mp-rc-page" },
                    h("div", { className: "mp-rc-head" },
                        h("div", { className: "mp-rc-head-text" }, "Race control"),
                        h("div", { className: "mp-rc-head-mark" }, tools.Texture() ? h(tools.Texture(), { rootClassName: "mp-rc-head-logo", src: "Logos/FIA" }) : null),
                        h("div", { className: "mp-rc-head-close" }, h(Kit.Button, { kind: "quiet", label: "Back to the race", onSelect: tools.close }))),
                    h("div", { className: "mp-rc-body" },
                        h("div", { className: "mp-rc-side" }, this.controls(m), this.players(m)),
                        this.stewards(session)),
                    this.state.said ? h("div", { className: "mp-rc-said" }, h(Kit.Text, { size: "l", tone: "lost" }, this.state.said)) : null);
            }
        }

        return RaceControlPage;
    }

    function mount(std, store, act) {
        if (!std.screen || std.screen.view !== "RaceWeekend")
            return function () { };
        var release = Kit.use(std);
        var alive = true;
        var undo = [];
        var Texture = null;
        var events = null;
        var hiddenUi = false;
        var official = "Race control";
        var gameUntil = 0;
        var before = facts(store.get());
        var endingFor = null;
        var page = null;
        var Page = null;
        var asked = null;

        function off(handle) {
            undo.push(function () {
                if (typeof handle === "function")
                    handle();
                else if (handle && handle.remove)
                    handle.remove();
            });
        }

        // Only game scripts that are already loaded. Asking for one that isn't, such as RaceView, loads hundreds more, and when one of
        // them is missing the game's require.js sends the error around its circular imports until the stack is full.
        var wanted = [];
        function late(paths, fn) {
            wanted.push({ paths: [].concat(paths), fn: fn });
        }

        function meet() {
            if (!wanted.length || !std.game || typeof std.game.peek !== "function")
                return;
            wanted = wanted.filter(function (w) {
                try {
                    var got = w.paths.map(function (path) { return std.game.peek(path); });
                    if (!got.every(Boolean))
                        return true;
                    w.fn.apply(null, got);
                }
                catch (e) { std.log.warn("race control: " + w.paths[0] + ": " + e); }
                return false;
            });
        }

        // The game draws an empty div while it has nothing to say.
        function gameSpeaks() {
            if (Date.now() < gameUntil || hiddenUi)
                return true;
            var root = document.querySelector(".NotificationsContainer_root");
            var first = root && root.firstElementChild;
            return !!(first && (first.className || first.firstElementChild)) || !!document.querySelector(".PitOptionsRedFlagModal_content");
        }

        var banner = std.ui.mount("raceweekend", Banner, { shown: null, Texture: null, official: official }, { live: false });
        off(banner);
        var stage = createStage(createQueue(), {
            now: function () { return Date.now(); },
            later: function (ms, fn) {
                var t = setTimeout(function () {
                    if (!alive)
                        return;
                    try { fn(); }
                    catch (e) { std.log.error("race control banner", e); }
                }, ms);
                return function () { clearTimeout(t); };
            },
            busy: gameSpeaks,
            draw: function (shown) {
                banner.update({ shown: shown ? Object.assign({}, shown) : null, Texture: Texture, official: official });
                if (shown && shown.phase === "show")
                    sound("fadeIn");
                else if (shown && shown.phase === "unroll")
                    sound("unroll");
                else if (shown && shown.phase === "hide")
                    sound("fadeOut");
            }
        });
        undo.push(stage.stop);

        // The sound of the game's own race control banner.
        function sound(outcome) {
            var audio = std.game && std.game.peek ? std.game.peek("common/core/Audio") : null;
            try {
                if (audio && audio.sendEvent)
                    audio.sendEvent(outcome === "fadeOut" ? "hide" : "show", "DRSEnabledNotification", outcome);
            }
            catch (e) { }
        }

        function inSession(f) {
            var s = std.race && std.race.session;
            return !!(f && f.racing) || !!(s && s.inSession);
        }

        var engine = std.game && std.game.engine;
        if (engine) {
            off(engine.on("OnNotificationChanged", function (context) {
                if (!context)
                    return;
                gameUntil = Date.now() + RETRY_MS;
                stage.yieldNow();
            }));
            off(engine.on("NotificationEnded", function () { stage.poke(); }));
        }

        off(store.watch(facts, function (next) {
            var said = changes(before, next);
            before = next;
            if (inSession(next))
                said.forEach(stage.say);
            entry.update(entryProps());
        }));
        if (store.on)
            off(store.on("topic", function (t, info) {
                if (info && info.old)
                    return;
                var m = topicMessage(t, !!(before && before.isHost), driverOf);
                if (m)
                    stage.say(m);
                entry.update(entryProps());
            }));

        function driverOf(body) {
            var car = null;
            list(std.race && std.race.cars).forEach(function (c) {
                var staff = c.driver ? c.driver.staffId : null;
                if (body.driver !== undefined && body.driver !== null ? staff === body.driver : c.carId === body.car)
                    car = c;
            });
            return car && car.driver ? car.driver.lastName || car.driver.fullName : null;
        }

        off(std.events.on("screen", function () { close(); }));

        var looks = 0;
        off(std.events.on("poll", function () {
            looks += 1;
            if (looks % 4)
                return;
            meet();
            var s = std.race && std.race.session;
            var on = !!(s && s.inSession);
            if (page && !on && !(before && before.gate))
                close();
            if (!on)
                endingFor = null;
            else if (endingFor !== s.stage) {
                var m = before ? ending(s) : null;
                if (m) {
                    endingFor = s.stage;
                    stage.say(m);
                }
            }
            if (on !== asked) {
                asked = on;
                entry.update(entryProps());
            }
        }));

        late("project/components/Texture", function (m) { Texture = m.Texture || null; });
        late("common/core/Localisation", function (m) {
            var text = m.translate ? m.translate("[NOTIFICATIONS_RACE_CONTROL]") : null;
            if (text && text.indexOf("NOTIFICATIONS_") < 0)
                official = text;
        });
        late(RW + "RaceWeekendEvents", function (m) { events = m; });
        late(RW + "RaceView", function (m) {
            var signal = m.onRaceScreenshotView;
            if (!signal || !signal.add)
                return;
            var seen = function (hide) {
                hiddenUi = !!hide;
                if (hiddenUi)
                    stage.yieldNow();
                entry.update(entryProps());
            };
            signal.add(seen);
            off(function () { signal.remove(seen); });
        });
        var heard = false;
        if (std.wayOut)
            std.wayOut(function () { return !!page && !heard; }, close);
        late(["common/core/Input", "common/core/InputTypes"], function (input, types) {
            var signal = input.onShouldBlockInput;
            var cancel = types.InputName && types.InputName.Cancel;
            if (!signal || cancel === undefined)
                return;
            heard = true;
            var back = function (e) {
                if (!page || !e || e.inputName !== cancel)
                    return false;
                if (!e.button || !e.button.isPressed || e.button.isPressed())
                    close();
                return true;
            };
            signal.add(back);
            off(function () { signal.remove(back); });
        });

        function pause(on) {
            if (!events || typeof events.SimPauseChange !== "function")
                return false;
            events.SimPauseChange(!!on, USER_PAUSE);
            return true;
        }

        function open() {
            if (page || !before || !before.isHost || !(before.gate || inSession(before)))
                return;
            if (!Page)
                Page = buildPage(std, store, act, { pause: pause, close: close, Texture: function () { return Texture; } });
            if (act.entrants)
                Promise.resolve(act.entrants()).then(null, function () { return null; });
            meet();
            page = std.ui.mount("raceweekend", Page, {}, { every: 500 });
            entry.update(entryProps());
        }

        function close() {
            if (!page)
                return;
            page.remove();
            page = null;
            entry.update(entryProps());
        }

        function entryProps() {
            var state = store.get();
            var host = !!(before && before.isHost);
            var s = std.race && std.race.session;
            return { on: host && !page && !hiddenUi && !!(s && s.inSession), count: host ? openCases(state && state.topics).length + before.asks.length : 0, open: open };
        }

        var entry = std.ui.mount("weekend", Entry, entryProps(), { live: false });
        off(entry);
        meet();

        function remove() {
            if (!alive)
                return;
            alive = false;
            if (page)
                page.remove();
            page = null;
            undo.reverse().forEach(function (fn) {
                try { fn(); }
                catch (e) { std.log.warn("race control: " + e); }
            });
            release();
        }

        // For a screen that has no way in of its own, such as the one before a session.
        remove.open = open;
        return remove;
    }

    return { id: "race", model: model, mount: mount };
});
