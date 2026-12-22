define(["./kit", "./motion"], function (Kit, Motion) {
    "use strict";

    var TABLE = "project/modules/raceWeekend/postRaceSummary/PostRaceTable";
    var FEED = "race.puppet_feed";
    var HOLD_CLASS = "f1m-finish-hold";
    var MOMENT_MS = 2400;
    var MOMENT_SHORT_MS = 1100;
    var QUEUE_MAX = 6;
    var COUNT_MS = 900;
    var ROOMY = 5;
    var CARS_MAX = 40;
    // The game's own numbers: PostRaceTableType (key) and EWeekendStage (stage).
    var TABLES = {
        0: { stage: 9, kind: "race" },
        3: { stage: 12, kind: "sprint" },
        4: { stage: 1, kind: "practice", part: 1 },
        5: { stage: 2, kind: "practice", part: 2 },
        6: { stage: 4, kind: "practice", part: 3 },
        7: { stage: 5, kind: "qualifying", part: 1 },
        8: { stage: 6, kind: "qualifying", part: 2 },
        9: { stage: 7, kind: "qualifying", part: 3 },
        10: { stage: 14, kind: "sprint-qualifying", part: 1 },
        11: { stage: 15, kind: "sprint-qualifying", part: 2 },
        12: { stage: 16, kind: "sprint-qualifying", part: 3 }
    };
    var CHAMPIONSHIP = [1, 2];
    var STAGES = {
        1: "Practice 1", 2: "Practice 2", 4: "Practice 3", 5: "Qualifying 1", 6: "Qualifying 2", 7: "Qualifying 3", 9: "the race",
        12: "the sprint", 14: "Sprint Qualifying 1", 15: "Sprint Qualifying 2", 16: "Sprint Qualifying 3"
    };
    var ORDER = [1, 2, 4, 5, 6, 7, 9];
    var ORDER_SPRINT = [1, 14, 15, 16, 12, 5, 6, 7, 9];
    var OVER = ["chequered", "finishing", "finished"];
    var RACES = ["race", "sprint"];

    function list(v) {
        return Array.isArray(v) ? v : [];
    }

    function num(v) {
        return typeof v === "number" && isFinite(v) ? v : null;
    }

    function above0(v) {
        var n = num(v);
        return n !== null && n > 0 ? n : null;
    }

    function names(all) {
        return all.length < 3 ? all.join(" and ") : all.slice(0, -1).join(", ") + " and " + all[all.length - 1];
    }

    function lapText(seconds) {
        var s = above0(seconds);
        if (s === null)
            return "No time";
        var ms = Math.round(s * 1000);
        var rest = ms % 60000;
        return Math.floor(ms / 60000) + ":" + ("0" + Math.floor(rest / 1000)).slice(-2) + "." + ("00" + rest % 1000).slice(-3);
    }

    function live(state) {
        return (state && state.room && state.live) || null;
    }

    function members(state) {
        var l = live(state);
        return l ? list(l.members) : [];
    }

    function me(state) {
        var l = live(state);
        return l ? members(state).filter(function (m) { return m.id === l.me; })[0] || null : null;
    }

    function nameOf(m) {
        return (m && m.name) || "Player";
    }

    function drives(m) {
        return !m.spectator && typeof m.team === "number" && m.team > 0;
    }

    // Start places of the whole field, counted from 1. The game counts them from 0 in some lists and from 1 in others:
    // the lowest one tells. A field without a 0 or a 1 says nothing.
    function startPlaces(cars) {
        var out = {};
        var all = cars.map(function (c) { return num(c.start); });
        var low = Math.min.apply(null, all.filter(function (v) { return v !== null; }));
        if (low !== 0 && low !== 1)
            return out;
        cars.forEach(function (c, i) {
            if (all[i] !== null)
                out[c.driverId] = all[i] + 1 - low;
        });
        return out;
    }

    // Places by order, not by the number in the list, for the same reason.
    function placed(cars) {
        var starts = startPlaces(cars);
        return cars.filter(function (c) { return num(c.order) !== null; })
            .sort(function (a, b) { return a.order - b.order; })
            .map(function (c, i) {
                var start = starts[c.driverId];
                return Object.assign({}, c, { place: i + 1, change: start === undefined || c.out ? null : start - (i + 1) });
            });
    }

    function least(cars, key) {
        return cars.reduce(function (best, c) {
            return c[key] !== null && c[key] !== undefined && (best === null || c[key] < best) ? c[key] : best;
        }, null);
    }

    function compare(a, b, racing) {
        if (racing && (a.points || 0) !== (b.points || 0))
            return (b.points || 0) - (a.points || 0);
        if (a.best === b.best)
            return 0;
        if (a.best === null || b.best === null)
            return a.best === null ? 1 : -1;
        return a.best - b.best;
    }

    // Best of the room first. Points count in a race, then the better finish, as in the championship. Two players with
    // the same points and no car at the finish share a rank.
    function result(kind, cars, state) {
        var racing = RACES.indexOf(kind) >= 0;
        var field = placed(cars);
        var own = me(state);
        var absent = [];
        var players = [];
        members(state).forEach(function (m) {
            var mine = drives(m) ? field.filter(function (c) { return c.teamId === m.team; }) : [];
            if (!mine.length) {
                absent.push({ id: m.id, name: nameOf(m), why: m.spectator ? "spectating" : racing ? "no car in this race" : "no car in this session" });
                return;
            }
            var counted = mine.filter(function (c) { return racing ? !c.out : c.lap !== null; });
            var scored = mine.filter(function (c) { return c.points !== null; });
            players.push({
                id: m.id, name: nameOf(m), team: m.team, me: !!own && own.id === m.id, host: !!m.host, away: m.connected === false,
                cars: mine, best: least(counted, "place"), lap: least(mine, "lap"),
                points: racing && scored.length ? scored.reduce(function (sum, c) { return sum + c.points; }, 0) : null
            });
        });
        players = players.map(function (p, i) { return { p: p, i: i }; })
            .sort(function (a, b) { return compare(a.p, b.p, racing) || a.i - b.i; })
            .map(function (x) { return x.p; });
        var level = false;
        players.forEach(function (p, i) {
            var before = players[i - 1];
            p.rank = !racing && p.best === null ? null : before && compare(before, p, racing) === 0 ? before.rank : i + 1;
            if (racing && before && p.points && p.points === before.points)
                level = true;
        });
        var quickest = least(players, "lap");
        var first = players[0] && players[0].cars.filter(function (c) { return c.place === players[0].best; })[0];
        players.forEach(function (p) {
            p.cars = p.cars.map(function (c) {
                var gap = !racing && first && first.lap !== null && c.lap !== null && c !== first && c.part === first.part ? c.lap - first.lap : null;
                return Object.assign({}, c, { quickest: racing && c.lap !== null && c.lap === quickest, gap: gap !== null && gap >= 0 ? gap : null });
            });
        });
        return { racing: racing, players: players, absent: absent, level: level, scored: players.some(function (p) { return p.points !== null; }) };
    }

    function outText(c) {
        if (c.out === "disqualified")
            return "Disqualified";
        return "Retired" + (above0(c.laps) ? ", lap " + c.laps : "");
    }

    // What the player may call final. The host's own game decides; a guest's needs the host's order, which the room's
    // `final` or the feed of this game's own core says for one stage.
    function verdict(state, stage, order) {
        var own = me(state);
        if (!own || own.host)
            return "final";
        var told = live(state).final;
        if (told && told.stage === stage)
            return told.state === "final" ? "final" : told.state === "none" ? "missing" : "waiting";
        var o = order || {};
        if (stage === null || stage === undefined)
            return "waiting";
        if (o.final === stage)
            return "final";
        if (o.missing === stage)
            return "missing";
        return o.quiet ? "paused" : "waiting";
    }

    var HELD = {
        waiting: ["Waiting for the host's result", "The final order comes from the host's game. It isn't here yet."],
        paused: ["Waiting for the host's result", "The host's game stands still. The final order comes when it goes on."],
        missing: ["No final order from the host", "It didn't arrive. The host's result counts and comes with the next career update."]
    };

    // One step of the core's feed: which stage has its final order, which will get none, and whether the host stands still.
    function follow(order, feed, stage) {
        var o = Object.assign({ final: null, missing: null, quiet: false }, order || {});
        if (!feed)
            return o;
        o.quiet = feed.quiet === true && feed.state === "showing";
        if (stage === null || stage === undefined)
            return o;
        if (feed.state === "ended") {
            o.final = stage;
            o.missing = null;
        } else if ((feed.state === "failed" || feed.state === "holding") && o.final !== stage)
            o.missing = stage;
        else if (feed.state === "showing" || feed.state === "waiting") {
            if (o.final === stage) o.final = null;
            if (o.missing === stage) o.missing = null;
        }
        return o;
    }

    function trackLine(state, session, stage, order) {
        var own = me(state);
        if (!own || !session || !session.kind || OVER.indexOf(session.state) < 0)
            return null;
        if (own.host) {
            var guests = members(state).filter(function (m) { return !m.host && m.connected !== false; });
            return session.paused && guests.length ? { tone: "waiting", text: "Your game is paused. " + names(guests.map(nameOf)) + (guests.length > 1 ? " wait" : " waits") + " for the final order." } : null;
        }
        var v = verdict(state, stage, order);
        if (v === "final")
            return null;
        if (v !== "waiting")
            return { tone: v === "missing" ? "lost" : "waiting", text: v === "missing" ? HELD.missing[0] + ". " + HELD.missing[1] : HELD.paused[1] };
        return { tone: "waiting", text: session.state === "finished" ? "Waiting for the host's final order." : "Not final yet. The host's game sends the order when the last car is home." };
    }

    // Player cars that crossed the line since the last look. `seen` is null for a session that was already over when we
    // first saw it: its finishers are not news.
    function crossings(seen, cars, state, over) {
        var done = cars.filter(function (c) { return c.finished && c.status !== "dnf"; });
        var next = {};
        done.forEach(function (c) { next[c.carId] = true; });
        if (!seen)
            return { seen: over ? next : {}, fresh: [] };
        var own = me(state);
        var byTeam = {};
        members(state).forEach(function (m) { if (drives(m)) byTeam[m.team] = m; });
        var starts = startPlaces(cars.map(function (c) { return { driverId: c.driverId, start: c.startPosition }; }));
        var fresh = done.filter(function (c) { return !seen[c.carId] && byTeam[c.teamId]; }).map(function (c) {
            var m = byTeam[c.teamId];
            var start = starts[c.driverId];
            return {
                key: String(c.carId), name: nameOf(m), me: !!own && own.id === m.id, team: m.team, place: num(c.position),
                driver: (c.driver && (c.driver.lastName || c.driver.code)) || "", change: start === undefined || num(c.position) === null ? null : start - c.position
            };
        });
        return { seen: Object.assign({}, seen, next), fresh: fresh };
    }

    // Your own cars never drop out of the queue and go before the others that wait.
    function enqueue(queue, fresh) {
        var all = queue.concat(fresh);
        var own = all.filter(function (x) { return x.me; });
        var others = all.filter(function (x) { return !x.me; });
        return own.concat(others.slice(0, Math.max(0, QUEUE_MAX - own.length)));
    }

    function changeText(n) {
        if (n === null || n === undefined)
            return "";
        if (n === 0)
            return "same place as on the grid";
        return Math.abs(n) + (Math.abs(n) === 1 ? " place " : " places ") + (n > 0 ? "won" : "lost");
    }

    function nextStage(stage, order, sprint) {
        var known = list(order).filter(function (s) { return !!STAGES[s]; });
        if (known.indexOf(stage) < 0)
            known = sprint ? ORDER_SPRINT : ORDER;
        var at = known.indexOf(stage);
        return at >= 0 && at + 1 < known.length ? known[at + 1] : null;
    }

    // Who the others still wait for. The room says it for the results (`looking`) or while a session start is held.
    function lookingLine(state) {
        var l = live(state);
        if (!l)
            return null;
        var own = l.me;
        var pick = function (ids) {
            return members(state).filter(function (m) { return m.id !== own && m.connected !== false && ids.indexOf(m.id) >= 0; }).map(nameOf);
        };
        if (Array.isArray(l.looking)) {
            var still = pick(l.looking);
            return still.length ? "Still looking: " + names(still) + "." : "Nobody else is still looking.";
        }
        var gate = l.race && l.race.gate;
        var held = gate ? pick(list(gate.waiting_for)) : [];
        return held.length ? "The next session waits for " + names(held) + "." : null;
    }

    function readResult(std, table) {
        var data = std.game.data;
        var post = ["RaceSim", "PostRace"];
        var rows = function (path, props) {
            var at = post.concat(path);
            return list(data.children(at, { prop: "driverID", limit: CARS_MAX })).map(function (key) {
                return data.getMany(at.concat(String(key)), props);
            }).filter(function (v) { return num(v.driverID) !== null; });
        };
        var car = function (v, extra) {
            var d = std.race.driver(v.driverID);
            return Object.assign({
                driverId: v.driverID, teamId: d ? d.teamId : null, code: (d && (d.code || d.lastName)) || "", driver: (d && (d.lastName || d.code)) || "",
                order: null, start: null, lap: null, laps: num(v.lapCount), points: null, out: null, part: table.part || 0, eliminated: null
            }, extra);
        };
        if (table.kind === "practice")
            return rows(["PracticeStandings", "P" + table.part], ["driverID", "position", "bestLapTime", "lapCount"]).map(function (v) {
                return car(v, { order: num(v.position), lap: above0(v.lapCount) ? above0(v.bestLapTime) : null });
            });
        if (table.kind === "qualifying" || table.kind === "sprint-qualifying")
            return rows([table.kind === "qualifying" ? "QualifyingStandings" : "SprintQualifyingStandings", "Standings"],
                ["driverID", "position", "lapCount", "eliminationStatus", "q1FastestLap", "q2FastestLap", "q3FastestLap"]).map(function (v) {
                var gone = num(v.eliminationStatus) || 0;
                var part = gone > 0 && gone < table.part ? gone : table.part;
                return car(v, { order: num(v.position), lap: above0(v["q" + part + "FastestLap"]), part: part, eliminated: gone > 0 && gone <= table.part ? gone : null });
            });
        var shown = function (id) { return std.race.carOfDriver(id) || {}; };
        if (table.kind === "sprint")
            return rows(["SprintStandings"], ["driverID", "position", "bestLapTime", "lapCount", "retired", "pointGain"]).map(function (v) {
                var c = shown(v.driverID);
                return car(v, { order: num(v.position), start: num(c.startPosition), lap: above0(v.bestLapTime), out: v.retired === true ? "retired" : null,
                    points: num(v.pointGain) !== null ? v.pointGain : num(c.points) });
            });
        var standings = {};
        rows(["DriverStandings"], ["driverID", "pointGain", "retiredFromRace"]).forEach(function (v) { standings[v.driverID] = v; });
        return rows(["PostRaceStandings"], ["driverID", "racePosition", "startingPosition", "bestLapTime", "lapCount", "isDisqualified", "pointGain"]).map(function (v) {
            var s = standings[v.driverID] || {};
            var points = [v.pointGain, s.pointGain, shown(v.driverID).points].map(num).filter(function (n) { return n !== null; });
            return car(v, { order: num(v.racePosition), start: num(v.startingPosition), lap: above0(v.bestLapTime), points: points.length ? points[0] : null,
                out: v.isDisqualified === true ? "disqualified" : s.retiredFromRace === true ? "retired" : null });
        });
    }

    function carCell(h, c, racing, roomy, sprint) {
        var bits = [];
        if (c.out)
            bits.push(h("div", { className: "f1m-finish-out" }, outText(c)));
        else {
            bits.push(h("div", { className: "f1m-finish-place" }, !racing && c.lap === null ? "-" : "P" + c.place));
            bits.push(h("div", { className: "f1m-finish-change" }, c.change ? [
                h(Kit.Icon, { name: c.change > 0 ? "increase" : "decrease", tone: c.change > 0 ? "ready" : "lost" }),
                h("div", { className: c.change > 0 ? "mp-tone-ready" : "mp-tone-lost" }, String(Math.abs(c.change)))
            ] : null));
        }
        var lap = racing && c.lap === null ? "No lap time" : lapText(c.lap);
        if (c.gap !== null)
            lap += "  +" + c.gap.toFixed(3);
        if (c.eliminated)
            lap += "  out in " + (sprint ? "SQ" : "Q") + c.eliminated;
        return h("div", { key: "car-" + c.driverId, className: "f1m-finish-car" },
            h("div", { className: "f1m-finish-car-line" }, h("div", { className: "f1m-finish-driver" }, roomy ? c.driver : c.code), bits),
            h("div", { className: "f1m-finish-lap" + (c.quickest ? " f1m-finish-quickest" : "") },
                lap + (c.quickest && roomy ? "  best of the room" : "") + (racing && roomy && c.points ? "  " + c.points + (c.points === 1 ? " point" : " points") : "")));
    }

    function mount(std, store) {
        var h = Kit.h;
        var release = Kit.use(std);
        var on = true;
        var undo = [];
        var boards = [];
        var order = { final: null, missing: null, quiet: false };
        var counted = {};
        var showCars = {};
        var queue = [];
        var current = null;
        var line = null;
        var seen = null;
        var seenStage = null;
        var holdTimer = null;
        var fed = false;
        var played = false;
        var layer = null;
        var momentEl = null;

        function stageNow() {
            var from = std.race.carsFrom;
            return from ? from.stage : null;
        }

        function redraw() {
            boards.slice().forEach(function (b) { b.setState({ turn: (b.state.turn || 0) + 1 }); });
        }

        function stageText(stage) {
            var loc = std.game.peek("common/core/Localisation");
            var key = "[WEEKEND_STAGE_" + stage + (std.race.session.weekendType === "rqf" && stage >= 5 && stage <= 7 ? "_RQF" : "") + "]";
            var text = loc && typeof loc.translate === "function" ? loc.translate(key) : null;
            return text && text !== key && text.charAt(0) !== "[" ? text : STAGES[stage];
        }

        function nextText(stage) {
            var next = nextStage(stage, std.game.data.get(["Weekend"], "weekendStageOrder", null), std.race.session.weekendType === "sprint");
            return next === null ? "Next: back to the team." : "Next: " + stageText(next) + ".";
        }

        class Board extends std.preact.Component {
            componentWillMount() {
                boards.push(this);
                this.read(this.props);
            }

            componentWillReceiveProps(props) {
                if (props.items !== this.props.items || props.type !== this.props.type)
                    this.read(props);
            }

            read(props) {
                this.cars = [];
                this.broken = false;
                try {
                    if (TABLES[props.type])
                        this.cars = readResult(std, TABLES[props.type]);
                }
                catch (e) {
                    this.fail(e);
                }
            }

            fail(e) {
                if (!this.broken)
                    std.log.error("room result: " + ((e && e.stack) || e));
                this.broken = true;
            }

            componentDidMount() {
                this.settle();
            }

            componentDidUpdate() {
                this.settle();
            }

            componentWillUnmount() {
                boards = boards.filter(function (b) { return b !== this; }, this);
                if (this.base)
                    Motion.stop(this.base);
                hold();
            }

            settle() {
                hold();
                var key = this.fresh;
                this.fresh = null;
                if (!key || counted[key])
                    return;
                counted[key] = true;
                (this.rows || []).forEach(function (r, i) {
                    if (r.el)
                        Motion.enter(r.el, "rise", { order: i, sound: false });
                    if (r.total && r.points)
                        Motion.count(r.total, r.points, { from: 0, ms: COUNT_MS });
                });
            }

            render(props) {
                this.view = "game";
                if (!on || this.broken)
                    return props.game();
                try {
                    return this.draw(props) || props.game();
                }
                catch (e) {
                    this.fail(e);
                    this.view = "game";
                    return props.game();
                }
            }

            draw(props) {
                var self = this;
                var state = store.get();
                var table = TABLES[props.type];
                var stage = table ? table.stage : stageNow();
                var v = verdict(state, stage, order);
                var turn = function (cars) {
                    return function () {
                        showCars[stage] = cars;
                        redraw();
                    };
                };
                var root = Kit.cls("f1m-finish", props.rootClassName);
                if (v !== "final") {
                    if (showCars[stage] === true)
                        return h("div", { className: root },
                            h("div", { className: "f1m-finish-bar" },
                                h(Kit.State, { tone: "waiting", icon: true, text: "This game's own order, not the final one" }),
                                h(Kit.Button, { key: "back", kind: "quiet", label: "Back", focus: true, onSelect: turn(false) })),
                            props.game());
                    this.view = "held";
                    return h("div", { className: root + " f1m-finish-held" },
                        h(Kit.Title, { size: "l", tone: v === "missing" ? "lost" : "waiting" }, HELD[v][0]),
                        h(Kit.Text, { size: "l" }, HELD[v][1]),
                        h(Kit.Button, { kind: "quiet", label: "Show this game's own order", focus: true, defaultFocus: true, onSelect: turn(true) }));
                }
                if (!table || !this.cars.length)
                    return null;
                var r = result(table.kind, this.cars, state);
                if (!r.players.length)
                    return null;
                if (showCars[stage] === true)
                    return h("div", { className: root },
                        h("div", { className: "f1m-finish-bar" }, h(Kit.Button, { key: "players", kind: "quiet", label: "Show the players", focus: true, onSelect: turn(false) })),
                        props.game());
                this.view = "players";
                this.fresh = String(props.type);
                var roomy = r.players.length <= ROOMY;
                this.rows = [];
                var rows = r.players.map(function (p) {
                    var refs = { el: null, total: null, points: p.points };
                    self.rows.push(refs);
                    return h("div", { key: p.id, className: Kit.cls("f1m-finish-row", roomy ? "f1m-finish-roomy" : "f1m-finish-tight", p.me && "f1m-finish-me"), ref: function (el) { refs.el = el; } },
                        h("div", { className: "f1m-finish-edge", style: { backgroundColor: Kit.teamVar(p.team) } }),
                        h("div", { className: "f1m-finish-rank" }, p.rank === null ? "-" : String(p.rank)),
                        h("div", { className: "f1m-finish-who" }, h(Kit.PlayerName, { name: p.name, me: p.me, away: p.away, team: p.team, mark: true, size: roomy ? "m" : "s" })),
                        p.cars.slice(0, 2).map(function (c) { return carCell(h, c, r.racing, roomy, table.kind === "sprint-qualifying"); }),
                        p.cars.length < 2 ? h("div", { key: "none", className: "f1m-finish-car" }) : null,
                        r.scored ? h("div", { className: "f1m-finish-points" },
                            h("div", { className: "f1m-finish-total", ref: function (el) { refs.total = el; } }, p.points === null ? "-" : String(p.points)),
                            h("div", { className: "f1m-finish-unit" }, p.points === 1 ? "point" : "points")) : null);
                });
                var under = [];
                if (r.level)
                    under.push("Level on points: the better finish goes first.");
                r.absent.forEach(function (a) { under.push(a.name + ": " + a.why + "."); });
                var looking = lookingLine(state);
                return h("div", { className: root },
                    h("div", { className: "f1m-finish-bar" },
                        h(Kit.Title, { size: "m", over: stageText(stage) }, r.racing ? "Result of the room" : "The players compared"),
                        h(Kit.Button, { kind: "quiet", label: "Show all cars", focus: true, defaultFocus: true, onSelect: turn(true) })),
                    h("div", { className: "f1m-finish-rows" }, rows),
                    under.length ? h(Kit.Text, { size: "s", dim: true, className: "f1m-finish-under" }, under.join("  ")) : null,
                    h("div", { className: "f1m-finish-next" },
                        h(Kit.Text, { size: "m" }, nextText(stage)),
                        looking ? h(Kit.Text, { size: "m", dim: true, className: "f1m-finish-looking" }, looking) : null));
            }
        }

        // The winner's portrait and the fastest lap beside the table give the result away as well.
        function hold() {
            var body = typeof document !== "undefined" ? document.body : null;
            var yes = on && boards.some(function (b) { return b.view === "held"; });
            if (body && body.classList)
                body.classList[yes ? "add" : "remove"](HOLD_CLASS);
        }

        // The table of the game's own practice, qualifying and race results. The overview before a session uses it too
        // (qualifyTitle): that one stays the game's.
        function patch(module) {
            var proto = on && module && module.PostRaceTable && module.PostRaceTable.prototype;
            if (!proto || typeof proto.render !== "function")
                return;
            var original = proto.render;
            var wrapped = function (props, state) {
                var self = this;
                var game = function () { return original.call(self, self.props, self.state); };
                try {
                    var room = on && me(store.get());
                    var type = props && props.tableType;
                    var ours = room && (TABLES[type] || (CHAMPIONSHIP.indexOf(type) >= 0 && verdict(store.get(), stageNow(), order) !== "final"));
                    if (ours && !/qualifyTitle/.test(String(props.modifiers || "")))
                        return h(Board, { type: type, items: props.tableItems, rootClassName: props.rootClassName, game: game });
                }
                catch (e) {
                    std.log.error("room result: " + ((e && e.stack) || e));
                }
                return original.call(self, props, state);
            };
            proto.render = wrapped;
            undo.push(function () { if (proto.render === wrapped) proto.render = original; });
        }

        class Moment extends std.preact.Component {
            componentDidMount() {
                momentEl = this.base;
                var m = this.props.moment;
                Motion.enter(this.base, "finish", { colour: Kit.teamColour(m.team).fill, sound: m.me });
            }

            componentWillUnmount() {
                if (this.base)
                    Motion.stop(this.base);
            }

            render(props) {
                var m = props.moment;
                var c = Kit.teamColour(m.team);
                return h("div", { className: Kit.cls("f1m-finish-moment", m.me && "f1m-finish-moment-me") },
                    h("div", { className: "f1m-finish-moment-place", style: { backgroundColor: c.fill, color: c.ink } }, m.place === null ? "" : "P" + m.place),
                    h("div", { className: "f1m-finish-moment-words" },
                        h("div", { className: "f1m-finish-moment-over" }, "Across the line"),
                        h("div", { className: "f1m-finish-moment-name", style: { color: c.text } }, m.name),
                        h("div", { className: "f1m-finish-moment-sub" }, [m.driver, changeText(m.change)].filter(Boolean).join(", ")),
                        h("div", { className: "f1m-finish-moment-road" }, "Order on the road, not the final result")));
            }
        }

        function Track(props) {
            return h("div", { className: "f1m-finish-track" },
                props.moment ? h(Moment, { key: props.moment.key, moment: props.moment }) : null,
                props.line ? h("div", { key: "line", className: "f1m-finish-line" }, h(Kit.State, { tone: props.line.tone, icon: true, text: props.line.text })) : null);
        }

        function show() {
            if (!layer && (current || line))
                layer = std.ui.mount("weekend", Track, { moment: current, line: line }, { live: false });
            else if (layer && !current && !line) {
                layer.remove();
                layer = null;
            } else if (layer)
                layer.update({ moment: current, line: line });
        }

        function skip() {
            if (current)
                advance();
        }

        function listen(yes) {
            if (typeof window === "undefined" || !window.addEventListener)
                return;
            ["keydown", "mousedown"].forEach(function (e) { window[yes ? "addEventListener" : "removeEventListener"](e, skip, true); });
        }

        function fadeOut() {
            var leaving = current;
            Motion.leave(momentEl, "fade").then(function () {
                if (on && leaving && current === leaving)
                    advance();
            });
        }

        function advance() {
            clearTimeout(holdTimer);
            holdTimer = null;
            var had = !!current;
            current = queue.shift() || null;
            if (current) {
                if (!had)
                    listen(true);
                holdTimer = setTimeout(fadeOut, queue.length ? MOMENT_SHORT_MS : MOMENT_MS);
            } else if (had)
                listen(false);
            show();
        }

        function clear() {
            queue = [];
            if (current)
                advance();
        }

        // A new session: what is known of the last one, or of the same stage a weekend ago, no longer counts.
        function forget() {
            counted = {};
            showCars = {};
            order = { final: null, missing: null, quiet: order.quiet };
        }

        function look() {
            var session = std.race.session;
            var stage = session.inSession ? session.stage : null;
            if (stage !== seenStage) {
                seenStage = stage;
                seen = null;
                clear();
                if (stage !== null) {
                    if (played)
                        forget();
                    played = true;
                }
            }
            var over = OVER.indexOf(session.state) >= 0;
            if (stage !== null && RACES.indexOf(session.kind) >= 0 && (over || !seen)) {
                var cars = std.race.cars;
                if (cars.length) {
                    var c = crossings(seen, cars, store.get(), over);
                    seen = c.seen;
                    if (c.fresh.length) {
                        queue = enqueue(queue, c.fresh);
                        if (!current)
                            advance();
                    }
                }
            }
            var next = over ? trackLine(store.get(), session, stage, order) : null;
            if ((next && next.text) !== (line && line.text)) {
                line = next;
                show();
            }
        }

        function feed(data) {
            if (!on || !data)
                return;
            fed = true;
            order = follow(order, data, stageNow());
            redraw();
        }

        if (std.screen.view === "RaceWeekend") {
            std.game.require(TABLE).then(patch, function () { return null; });
            var poll = std.events.on("poll", look);
            undo.push(function () { poll.remove(); });
            undo.push(store.watch(function (s) {
                var l = live(s) || {};
                return { members: l.members, gate: l.race && l.race.gate, looking: l.looking, final: l.final };
            }, redraw));
            if (std.native && std.native.on) {
                var heard = std.native.on(FEED, feed);
                undo.push(function () { heard.remove(); });
                // The feed only speaks when it changes: ask once for a view that opened after it did.
                std.native.call("race.puppet", "feed", null).then(function (r) {
                    if (!fed && r && r.status === "ok")
                        feed(r.result);
                }, function () { return null; });
            }
        }

        return function () {
            on = false;
            undo.forEach(function (f) { f(); });
            clear();
            clearTimeout(holdTimer);
            line = null;
            show();
            redraw();
            boards = [];
            hold();
            release();
        };
    }

    return {
        id: "finish",
        model: {
            lapText: lapText, placed: placed, result: result, outText: outText, verdict: verdict, follow: follow, trackLine: trackLine,
            crossings: crossings, enqueue: enqueue, changeText: changeText, nextStage: nextStage, lookingLine: lookingLine, readResult: readResult
        },
        mount: mount
    };
});
