// The season as a contest between the room's players: names in the game's own standings, the season view on the room
// page, and one closing screen when the last race is done. Every figure comes from the career on this PC.
define(["./kit", "./motion", "./native"], function (Kit, Motion, Native) {
    "use strict";

    var F1 = "1";
    var STANDING = ["pos", "points", "thisSeasonWins", "thisSeasonPolePositions"];
    var RESULT = ["teamID", "finishPos", "pointsGained", "DNF"];
    var SETTLE_MS = 60;
    var RELEASE_MS = 400;
    var FADE_MS = 180;
    var DIALOG_MS = 3000;
    var DIALOG_TRIES = 40;
    var CHART_W = 84;
    // The room page gives the season this much height, next to its latest events, and cuts off the rest.
    var PAGE_H = 56;
    var SPLIT = 0.56;
    var DUEL_ROWS = 7;
    var ALL_NAMES = 7;
    var FINAL_TALL = 6;
    var FINAL_ROW = 4.4;
    var CHART_NAMES = 20;
    var CHART_NAMES_SMALL = 13;
    var CHART_SMALL = 60;
    var NAME_GAP = 2.6;
    var SEEN = "swofty.f1m.mp.season.seen";
    var CELLS = "project/components/dataTable/";
    var RACE_ROWS = "project/modules/raceWeekend/dataView/standings/";
    var DASHBOARD = "project/components/Standings";
    var BACKGROUND = "common/components/CircuitBackground";
    var INPUT = "common/core/Input";
    var INPUT_TYPES = "common/core/InputTypes";

    var shown = null;

    function number(v) {
        return typeof v === "number" && isFinite(v) ? v : null;
    }

    function digits(keys) {
        return (Array.isArray(keys) ? keys : []).map(String).filter(function (k) { return /^\d+$/.test(k); });
    }

    function join(names) {
        return names.length < 3 ? names.join(" and ") : names.slice(0, -1).join(", ") + " and " + names[names.length - 1];
    }

    function points(n) {
        return n === null || n === undefined ? "-" : String(Math.round(n * 100) / 100);
    }

    function ordinal(n) {
        var ten = n % 100;
        var end = ten > 10 && ten < 14 ? "th" : ["th", "st", "nd", "rd"][n % 10] || "th";
        return n + end;
    }

    // One entry per team that a player runs. Two players on one team share its line.
    function players(state) {
        var live = state && state.room && state.live;
        var names = (state && state.room && state.room.team_names) || {};
        var byTeam = {};
        var out = [];
        ((live && live.members) || []).forEach(function (m) {
            if (!m || typeof m.team !== "number" || m.team < 1 || m.spectator)
                return;
            var p = byTeam[m.team];
            if (!p) {
                p = byTeam[m.team] = { team: m.team, names: [], me: false, away: true, teamName: names[m.team] || null };
                out.push(p);
            }
            p.names.push(String(m.name || "").replace(/[[\]]/g, "") || "Player");
            p.me = p.me || m.id === live.me;
            p.away = p.away && m.connected === false;
        });
        return out.map(function (p) {
            return { team: p.team, name: join(p.names), me: p.me, away: p.away, teamName: p.teamName };
        });
    }

    // rows: what each driver did in one race, sprint: the same for its sprint, or an empty list.
    function raceTeams(rows, sprint) {
        var out = {};
        var of = function (team) {
            return out[team] || (out[team] = { race: 0, sprint: 0, best: null, dnf: 0 });
        };
        rows.forEach(function (r) {
            if (number(r.teamID) === null)
                return;
            var t = of(r.teamID);
            t.race += number(r.pointsGained) || 0;
            if (r.DNF)
                t.dnf += 1;
            else if (r.finishPos > 0 && (t.best === null || r.finishPos < t.best))
                t.best = r.finishPos;
        });
        sprint.forEach(function (r) {
            if (number(r.teamID) !== null)
                of(r.teamID).sprint += number(r.pointsGained) || 0;
        });
        return out;
    }

    // The race rows may or may not hold the sprint's points already: the official totals say which.
    function sprintIsApart(races, standings) {
        var off = [0, 0];
        Object.keys(standings).forEach(function (team) {
            var official = number(standings[team].points);
            if (official === null)
                return;
            var race = 0;
            var sprint = 0;
            races.forEach(function (r) {
                var t = r.teams[team];
                race += t ? t.race : 0;
                sprint += t ? t.sprint : 0;
            });
            off[0] += Math.abs(official - race - sprint);
            off[1] += Math.abs(official - race);
        });
        return off[0] <= off[1];
    }

    function summary(raw, list) {
        var races = raw.races || [];
        var standings = raw.standings || {};
        var apart = sprintIsApart(races, standings);
        var out = list.map(function (p) {
            var s = standings[p.team] || {};
            var line = [0];
            var finishes = [];
            var best = null;
            var wins = 0;
            var dnf = 0;
            races.forEach(function (r) {
                var t = r.teams[p.team] || { race: 0, sprint: 0, best: null, dnf: 0 };
                line.push(line[line.length - 1] + t.race + (apart ? t.sprint : 0));
                finishes.push(t.best);
                if (t.best !== null && (best === null || t.best < best))
                    best = t.best;
                wins += t.best === 1 ? 1 : 0;
                dnf += t.dnf;
            });
            return {
                team: p.team, name: p.name, me: p.me, away: p.away,
                teamName: p.teamName || (raw.names && raw.names[p.team]) || "Team " + p.team,
                pos: s.pos > 0 ? s.pos : null,
                points: number(s.points) === null ? line[line.length - 1] : s.points,
                wins: number(s.thisSeasonWins) === null ? wins : s.thisSeasonWins,
                poles: number(s.thisSeasonPolePositions),
                best: best, dnf: dnf, line: line, finishes: finishes
            };
        });
        out.sort(function (a, b) {
            if (a.pos !== null && b.pos !== null && a.pos !== b.pos)
                return a.pos - b.pos;
            return b.points - a.points || (a.name < b.name ? -1 : a.name > b.name ? 1 : 0);
        });
        out.forEach(function (p, i) { p.gap = i ? out[i - 1].points - p.points : null; });
        return {
            season: raw.season, finished: races.length, total: Math.max(raw.total || 0, races.length), over: !!raw.over,
            track: races.length ? races[races.length - 1].track : null, players: out
        };
    }

    function gapText(list, i, short) {
        if (list.length < 2)
            return "";
        var gap = i ? list[i].gap : list[1].gap;
        if (!(gap > 0))
            return short ? "Level" : "Level with " + list[i ? i - 1 : 1].name;
        return i ? points(gap) + " behind" + (short ? "" : " " + list[i - 1].name) : points(gap) + " ahead";
    }

    function progressText(s) {
        if (!s.finished)
            return "No race finished yet";
        if (s.over)
            return "All " + s.finished + " races finished";
        return "After race " + s.finished + (s.total > s.finished ? " of " + s.total : "");
    }

    function lead(a, b, low) {
        if (a === b || a === null && b === null)
            return null;
        if (a === null || b === null)
            return a === null ? "b" : "a";
        return (low ? a < b : a > b) ? "a" : "b";
    }

    function compare(a, b) {
        var ahead = [0, 0];
        a.finishes.forEach(function (x, i) {
            var who = lead(x, b.finishes[i], true);
            if (who)
                ahead[who === "a" ? 0 : 1] += 1;
        });
        var place = function (n) { return n === null ? "-" : "P" + n; };
        return [
            { label: "Points", a: points(a.points), b: points(b.points), better: lead(a.points, b.points) },
            { label: "Races ahead", a: String(ahead[0]), b: String(ahead[1]), better: lead(ahead[0], ahead[1]) },
            { label: "Best result", a: place(a.best), b: place(b.best), better: lead(a.best, b.best, true) },
            { label: "Wins", a: points(a.wins), b: points(b.wins), better: lead(a.wins, b.wins) },
            { label: "Poles", a: points(a.poles), b: points(b.poles), better: a.poles === null || b.poles === null ? null : lead(a.poles, b.poles) },
            { label: "Retirements", a: points(a.dnf), b: points(b.dnf), better: lead(a.dnf, b.dnf, true) }
        ];
    }

    // The pair to compare: the player here (or the first one), and the chosen team or the closest player.
    function pair(list, team) {
        if (list.length < 2)
            return null;
        var at = list.map(function (p) { return p.me; }).indexOf(true);
        if (at < 0)
            at = 0;
        var other = list.filter(function (p, i) { return i !== at && p.team === team; })[0];
        return [list[at], other || list[at ? at - 1 : 1]];
    }

    function step(max) {
        var rough = max / 4;
        var ten = Math.pow(10, Math.floor(Math.log(rough) / Math.LN10));
        var over = [1, 2, 5, 10].filter(function (n) { return n * ten >= rough; })[0] || 10;
        return Math.max(1, over * ten);
    }

    // Names at the line ends, pushed apart so that none covers another and all stay inside the height.
    function spread(tops, gap, height) {
        var order = tops.map(function (y, i) { return { y: y, i: i }; }).sort(function (a, b) { return a.y - b.y || a.i - b.i; });
        order.forEach(function (o, n) {
            o.y = Math.max(o.y, n ? order[n - 1].y + gap : 0);
        });
        for (var n = order.length - 1; n >= 0; n--)
            order[n].y = Math.min(order[n].y, n === order.length - 1 ? height : order[n + 1].y - gap);
        var out = [];
        order.forEach(function (o) { out[o.i] = o.y; });
        return out;
    }

    // Everything in vh, measured from the top left. A line is a row of straight pieces, each a turned thin box.
    function chart(s, width, height, shown) {
        var small = width < CHART_SMALL;
        // The names stand at the last race, so early in a season the races can use nearly the full width.
        var plot = Math.min(width - 1, (width - (small ? CHART_NAMES_SMALL : CHART_NAMES)) * Math.max(1, s.total) / Math.max(1, s.finished));
        var most = 1;
        s.players.forEach(function (p) { p.line.forEach(function (v) { most = Math.max(most, v); }); });
        var every = step(most);
        var top = Math.ceil(most / every) * every;
        var wide = plot / Math.max(1, s.total);
        var y = function (v) { return height - Math.max(0, v) / top * height; };
        var levels = [];
        for (var v = 0; v <= top; v += every)
            levels.push({ value: v, y: y(v) });
        var skip = Math.max(1, Math.ceil(s.total / (small ? 8 : 12)));
        var rounds = [];
        for (var r = 1; r <= s.total; r++)
            if (r % skip === 0)
                rounds.push({ round: r, x: r * wide, done: r <= s.finished });
        var lines = s.players.map(function (p) {
            var pieces = [];
            for (var i = 1; i < p.line.length; i++) {
                var dy = y(p.line[i]) - y(p.line[i - 1]);
                pieces.push({ x: (i - 1) * wide, y: y(p.line[i - 1]), length: Math.sqrt(wide * wide + dy * dy), angle: Math.atan2(dy, wide) * 180 / Math.PI });
            }
            return { team: p.team, name: p.name, me: p.me, pieces: pieces, x: s.finished * wide, y: y(p.line[p.line.length - 1]) };
        });
        var named = lines.filter(function (l) { return !shown || shown(l); });
        var names = spread(named.map(function (l) { return l.y; }), Math.min(NAME_GAP, (height - 0.8) / Math.max(1, named.length - 1)), height - 0.8);
        named.forEach(function (l, i) { l.nameY = names[i]; });
        return { width: width, height: height, plot: plot, levels: levels, rounds: rounds, lines: lines };
    }

    // Everything fits the page's height for any number of players: rows get lower first, then the chart and the comparison.
    function fit(count, over) {
        var head = over ? 5.6 : 4.4;
        var row = Math.max(2.8, Math.min(4.8, 28 / Math.max(1, count)));
        return { head: head, row: row, block: Math.min(29, PAGE_H - head - 2 - row * count) };
    }

    function closing(s) {
        var first = s.players[0];
        if (!first)
            return null;
        var second = s.players[1];
        var place = first.pos === null ? "" : first.pos === 1 ? first.teamName + " are constructors' champions."
            : first.teamName + " finished " + ordinal(first.pos) + " in the constructors' championship.";
        var won = !second ? "" : first.points > second.points ? "Beat " + second.name + " by " + points(first.points - second.points) + (first.points - second.points === 1 ? " point." : " points.")
            : "Level on points with " + second.name + ", placed ahead.";
        var most = function (key, one, many) {
            var top = Math.max.apply(null, s.players.map(function (p) { return p[key] || 0; }));
            if (!top || !second)
                return null;
            return { label: "Most " + many, value: join(s.players.filter(function (p) { return p[key] === top; }).map(function (p) { return p.name; })), count: top + " " + (top === 1 ? one : many) };
        };
        return {
            over: s.season + " season",
            title: second ? first.name + " wins" : first.name,
            sub: [won, place].filter(Boolean).join(" "),
            awards: [most("wins", "win", "wins"), most("poles", "pole", "poles")].filter(Boolean)
        };
    }

    function isF1Standings(context) {
        var c = Array.isArray(context) ? context.map(String) : [];
        return c[0] === "SeasonStandings" ? c[2] === F1 : c[0] === "Races" && c[2] === "SeasonalStandings" && c[4] === F1;
    }

    // Reads the season while someone looks at it. Finished races are kept, so a new race reads one race.
    function createReader(std, store) {
        var data = std.game.data;
        var users = [];
        var handles = [];
        var inner = [];
        var innerKey = null;
        var races = null;
        var teams = null;
        var drivers = null;
        var season = null;
        var kept = {};
        var keptFor = null;
        var timer = null;
        var last = null;

        function clear(list) {
            list.splice(0).forEach(function (r) {
                if (typeof r === "function")
                    r();
                else if (r && r.remove)
                    r.remove();
            });
        }

        function later(fn, ms) {
            clearTimeout(timer);
            timer = setTimeout(function () {
                timer = null;
                try {
                    fn();
                }
                catch (e) {
                    std.log.error("season: reading the standings failed: " + ((e && e.message) || e));
                }
            }, ms);
        }

        function soon() {
            if (users.length)
                later(begin, SETTLE_MS);
        }

        function rowsOf(context) {
            return drivers.map(function (id) { return data.getMany(context.concat(id), RESULT); })
                .filter(function (r) { return number(r.teamID) !== null; });
        }

        function follow(list) {
            var key = season + ":" + list.map(function (p) { return p.team; }).join(",");
            if (key === innerKey)
                return;
            clear(inner);
            if (!innerKey || innerKey.split(":")[0] !== String(season)) {
                teams = drivers = null;
            }
            innerKey = key;
            var base = ["SeasonStandings", String(season), F1];
            inner.push(data.watchChildren(base.concat("Teams"), function (keys) { teams = digits(keys); soon(); }));
            inner.push(data.watchChildren(base.concat("Drivers"), function (keys) { drivers = digits(keys); soon(); }));
            list.forEach(function (p) {
                inner.push(data.watch(base.concat("Teams", String(p.team)), "points", soon, { immediate: false }));
            });
        }

        function begin() {
            var state = store.get();
            var list = players(state);
            season = number(data.get(["SeasonStandings"], "currentSeasonID", null));
            if (season === null || !races)
                return;
            follow(list);
            if (!teams || !drivers)
                return;
            var room = (state.room && state.room.code) + ":" + season;
            if (keptFor !== room) {
                kept = {};
                keptFor = room;
            }
            var calendar = races.filter(function (id) { return data.get(["Races", id], "isF1Race", false); }).map(function (id) {
                var at = ["Races", id];
                return {
                    id: id, at: at.concat("SeasonalStandings", String(season), F1), day: number(data.get(at, "day", null)) || 0,
                    track: number(data.get(at, "trackID", null)), winner: number(data.get(at.concat("SeasonalStandings", String(season), F1), "winner", null))
                };
            }).sort(function (a, b) { return a.day - b.day || Number(a.id) - Number(b.id); });
            var done = calendar.filter(function (r) { return r.winner !== null && r.winner >= 0; });
            read(list, calendar, done, 0);
        }

        // One race for each turn of the timer, so that a long season never holds a frame. The last one is always read
        // again: its result can still change.
        function read(list, calendar, done, i) {
            while (i < done.length - 1 && kept[done[i].id] && kept[done[i].id].winner === done[i].winner)
                i += 1;
            if (i >= done.length)
                return finish(list, calendar, done);
            var r = done[i];
            var sprint = data.get(r.at.concat("Sprint"), "day", 0) > 0 ? rowsOf(r.at.concat("Sprint")) : [];
            var rows = rowsOf(r.at.concat("Race"));
            kept[r.id] = { winner: r.winner, track: r.track, any: rows.length > 0, teams: raceTeams(rows, sprint) };
            later(function () { read(list, calendar, done, i + 1); }, 0);
        }

        function finish(list, calendar, done) {
            var standings = {};
            var names = {};
            teams.forEach(function (id) {
                standings[id] = data.getMany(["SeasonStandings", String(season), F1, "Teams", id], STANDING);
            });
            list.forEach(function (p) { names[p.team] = data.get(["Teams", "TeamsList", String(p.team)], "teamName", null); });
            var next = data.get(["Races"], "nextRaceID", null);
            last = summary({
                season: season, total: calendar.length, standings: standings, names: names,
                over: done.length > 0 && (next === -1 || done.length === calendar.length),
                races: done.map(function (r) { return kept[r.id]; }).filter(function (r) { return r.any; })
            }, list);
            users.slice().forEach(function (fn) { fn(last); });
        }

        function start() {
            ["prevRaceID", "nextRaceID"].forEach(function (p) { handles.push(data.watch(["Races"], p, soon, { immediate: false })); });
            handles.push(data.watch(["SeasonStandings"], "currentSeasonID", soon, { immediate: false }));
            handles.push(data.watchChildren(["Races"], function (keys) { races = digits(keys); soon(); }));
            handles.push(store.watch(players, soon));
            soon();
        }

        function stop() {
            clearTimeout(timer);
            timer = null;
            clear(handles);
            clear(inner);
            innerKey = races = teams = drivers = last = null;
        }

        return {
            open: function (fn) {
                var on = true;
                users.push(fn);
                if (users.length === 1)
                    start();
                else if (last)
                    fn(last);
                return function () {
                    if (!on)
                        return;
                    on = false;
                    users.splice(users.indexOf(fn), 1);
                    if (!users.length)
                        stop();
                };
            },
            stop: function () {
                users = [];
                stop();
            }
        };
    }

    // The game draws its rows as always; the player's name is added to what it drew.
    function createMarks(std, store) {
        var learnt = {};
        var wraps = [];
        var owners = {};
        // The rows of the hub's small table are private classes. The component around each one gives it away when it draws.
        var native = Native.create({
            log: std.log, h: std.h, screen: std.screen,
            game: { require: function (id) { return learnt[id] ? Promise.resolve(learnt[id]) : std.game.require(id); } }
        });

        function wrap(id, name, spec) {
            wraps.push(native.wrap(id, name, spec));
        }

        function learn(name, vnode, spec) {
            if (!vnode || typeof vnode.nodeName !== "function" || learnt[name])
                return;
            learnt[name] = {};
            learnt[name][name] = vnode.nodeName;
            wrap(name, name, spec);
        }

        function withProp(vnode, prop) {
            var hit = null;
            var look = function (v, depth) {
                if (hit || !v || typeof v !== "object" || depth > 8)
                    return;
                if (typeof v.nodeName === "function" && v.attributes && v.attributes[prop] !== undefined)
                    hit = v;
                else
                    (v.children || []).forEach(function (c) { look(c, depth + 1); });
            };
            look(vnode, 0);
            return hit;
        }

        function name(team, focused) {
            var p = owners[team];
            return Kit.h("div", {
                key: "mp-season-owner",
                className: Kit.cls("mp-season-owner", focused && "mp-season-owner-focused", p.away && "mp-season-owner-away"),
                style: focused ? {} : { color: Kit.teamColour(team).text }
            }, p.me ? "You" : p.name);
        }

        function raceRow(id) {
            wrap(RACE_ROWS + id, id, {
                inner: true,
                when: function (props) { return !!props.item && !!owners[props.item.teamID]; },
                render: function (vnode, at) {
                    return Native.inside(vnode, "constructors", function (v) { return Native.append(v, name(at.props.item.teamID, at.props.focused)); });
                }
            });
        }

        function own(list) {
            owners = {};
            list.forEach(function (p) { owners[p.team] = p; });
        }

        own(players(store.get()));
        if (std.screen.view === "RaceWeekend") {
            raceRow("DataViewStandingsDriversRow");
            raceRow("DataViewStandingsConstructorsRow");
        }
        else if (std.screen.view === "TeamManagement") {
            wrap(CELLS + "DSCollectionTableCellTeam", "DSCollectionTableCellTeam", {
                when: function (props) { return isF1Standings(props.context); },
                render: function (vnode, at) {
                    // The team it drew: a driver with two contracts is shown at another team than the table's value.
                    var drawn = withProp(vnode, "teamID");
                    var team = drawn && drawn.attributes.teamID;
                    return owners[team] ? Native.append(vnode, name(team, / focused /.test(" " + (at.props.modifiers || "") + " "))) : vnode;
                }
            });
            wrap(CELLS + "DSCollectionTableCellDriverLink", "DSCollectionTableCellDriverName", {
                when: function (props, self) { return !!(self.state && owners[self.state.teamID]) && isF1Standings(props.context); },
                render: function (vnode) { return Native.addClass(vnode, "mp-season-driver"); }
            });
            wrap(DASHBOARD, "Standings", {
                inner: true,
                render: function (vnode) {
                    learn("StandingsContent", withProp(vnode, "sortedTeams"), {
                        render: function (content) {
                            learn("StandingsRow", withProp(content, "points"), {
                                when: function (props) { return !!owners[props.teamID]; },
                                render: function (row, at) {
                                    return Native.inside(row, "StandingsRow_leftSideBox", function (v) { return Native.append(v, name(at.props.teamID, false)); });
                                }
                            });
                            return content;
                        }
                    });
                    return vnode;
                }
            });
        }
        var unwatch = store.watch(players, function (list) {
            own(list);
            wraps.forEach(function (w) { w.redraw(); });
        });

        return {
            dialogOpen: native.dialogOpen,
            remove: function () {
                unwatch();
                native.remove();
            }
        };
    }

    function Chart(props) {
        var h = Kit.h;
        var bright = props.pair ? [props.pair[0].team, props.pair[1].team] : null;
        var all = !bright || props.season.players.length <= ALL_NAMES;
        var c = chart(props.season, props.width, props.height, function (l) { return all || l.me || bright.indexOf(l.team) >= 0; });
        return h("div", { className: "mp-season-chart", style: { width: c.width + "vh", height: c.height + 3 + "vh" } },
            c.levels.map(function (l) {
                return h("div", { key: "l" + l.value, className: "mp-season-level", style: { top: l.y + "vh", width: c.plot + "vh" } },
                    l.value ? h("div", { className: "mp-season-value" }, points(l.value)) : null);
            }),
            c.rounds.map(function (r) {
                return h("div", { key: "r" + r.round, className: Kit.cls("mp-season-round", !r.done && "mp-season-ahead"), style: { left: r.x - 2 + "vh", top: c.height + 0.6 + "vh" } }, String(r.round));
            }),
            c.lines.map(function (l) {
                var thick = l.me ? 0.5 : 0.3;
                var fill = Kit.teamVar(l.team);
                return h("div", { key: "t" + l.team, className: "mp-season-line" },
                    h("div", { className: Kit.cls("mp-season-line", bright && bright.indexOf(l.team) < 0 && "mp-season-back") }, l.pieces.map(function (p, i) {
                        return h("div", { key: i, className: "mp-season-piece", style: { left: p.x + "vh", top: p.y - thick / 2 + "vh", width: p.length + thick / 2 + "vh", height: thick + "vh", backgroundColor: fill, transform: "rotate(" + p.angle.toFixed(3) + "deg)" } });
                    }), h("div", { className: "mp-season-end", style: { left: l.x - 0.45 + "vh", top: l.y - 0.45 + "vh", backgroundColor: fill } })),
                    l.nameY === undefined ? null : h("div", { className: Kit.cls("mp-season-name", l.me && "mp-season-name-me"), style: { left: l.x + 1.2 + "vh", top: l.nameY - 1.2 + "vh", maxWidth: c.width - l.x - 1.2 + "vh", color: Kit.teamColour(l.team).text } }, l.name));
            }));
    }

    function Duel(props) {
        var h = Kit.h;
        var a = props.pair[0];
        var b = props.pair[1];
        var row = { height: props.height / DUEL_ROWS + "vh" };
        return h("div", { className: "mp-season-duel" },
            h("div", { className: "mp-season-heads", style: row },
                h("div", { className: "mp-season-left", style: { color: Kit.teamColour(a.team).text } }, a.name),
                h("div", { className: "mp-season-right", style: { color: Kit.teamColour(b.team).text } }, b.name)),
            compare(a, b).map(function (f) {
                return h("div", { key: f.label, className: "mp-season-duel-row", style: row },
                    h("div", { className: Kit.cls("mp-season-left", f.better === "b" && "mp-season-less") }, f.a),
                    h("div", { className: "mp-season-figure" }, f.label),
                    h("div", { className: Kit.cls("mp-season-right", f.better === "a" && "mp-season-less") }, f.b));
            }));
    }

    // One line a player on the room page; two on the closing screen, which has the room for it.
    function order(s, chosen, choose, height) {
        var h = Kit.h;
        return s.players.map(function (p, i) {
            var gap = s.finished && s.players.length > 1 ? gapText(s.players, i, !!height) : "";
            var place = p.pos !== null && s.finished ? ordinal(p.pos) : "";
            var name = h(Kit.PlayerName, { name: p.name, team: p.team, mark: true, me: p.me, away: p.away, size: height ? "s" : "m" });
            return h(Kit.Row, {
                key: p.team, team: p.team, size: height ? "s" : "m", style: height ? { height: height + "vh" } : undefined, className: height ? "mp-season-row" : undefined,
                lead: h("div", { className: "mp-season-pos" }, String(i + 1)), title: name,
                note: height ? undefined : p.teamName + (place ? ", " + place + " in the constructors' championship" : ""),
                end: height ? h("div", { className: "mp-season-cells" },
                    h("div", { className: "mp-season-team" }, p.teamName + (place ? ", " + place + " overall" : "")),
                    h("div", { className: "mp-season-behind" }, gap),
                    h("div", { className: "mp-season-points" }, points(p.points)))
                    : h("div", { className: "mp-season-score" },
                        h("div", { className: "mp-season-points" }, points(p.points)),
                        gap ? h("div", { className: "mp-season-gap" }, gap) : null),
                selected: chosen === p.team, userData: p.team, onSelect: choose && !p.me ? choose : undefined
            });
        });
    }

    function buildPage(std, reader, finale) {
        var h = Kit.h;

        return class SeasonPage extends std.preact.Component {
            constructor(props) {
                super(props);
                var self = this;
                self.state = { season: null, chosen: null };
                self.compareEl = null;
                self.keepCompare = function (el) { self.compareEl = el; };
                self.choose = function (team) {
                    self.setState({ chosen: team });
                    if (self.compareEl)
                        Motion.enter(self.compareEl, "fade", { sound: false });
                };
            }

            componentDidMount() {
                var self = this;
                self.close = reader.open(function (season) { self.setState({ season: season }); });
            }

            componentDidUpdate(_props, before) {
                var was = before && before.season;
                var is = this.state.season;
                if (is && this.base && (!was || was.finished < is.finished))
                    Motion.enter(this.base, "rise", { sound: false });
            }

            componentWillUnmount() {
                if (this.close)
                    this.close();
                if (this.base)
                    Motion.stop(this.base);
            }

            render(props, state) {
                var s = state.season;
                if (!s)
                    return h("div", { className: "mp-season" }, h(Kit.Title, { size: "m" }, "Season"), h(Kit.Text, { dim: true }, "The standings show here once your career is open."));
                var many = s.players.length > 2;
                var two = pair(s.players, state.chosen);
                var room = fit(s.players.length, s.over);
                var width = props.width || CHART_W;
                var charted = two ? width * SPLIT : width;
                return h("div", { className: "mp-season", style: { width: width + "vh" } },
                    h("div", { className: "mp-season-top", style: { height: room.head + "vh" } },
                        h(Kit.Title, { size: "m" }, s.season + " season"),
                        s.over && s.players.length ? h(Kit.Button, { kind: "quiet", label: "See the final result", onSelect: function () { finale.show(s); } })
                            : h("div", { className: "mp-season-progress" }, progressText(s))),
                    s.players.length ? order(s, two && many ? two[1].team : null, many ? this.choose : null, room.row)
                        : h(Kit.Text, { dim: true }, "No player has a team yet."),
                    s.finished && s.players.length ? h("div", { className: "mp-season-block", style: { height: room.block + "vh" } },
                        h(Chart, { season: s, pair: many ? two : null, width: charted, height: room.block - 5 }),
                        two ? h("div", { className: "mp-season-side", ref: this.keepCompare }, h(Duel, { pair: two, height: room.block })) : null) : null);
            }
        };
    }

    // The closing screen. It covers the hub until the player closes it, and never holds the room.
    function createFinale(std, store, reader, dialogOpen, act) {
        var data = std.game.data;
        var open = null;
        var closeReader = null;
        var circuit = null;
        var input = null;
        var names = null;
        var block = null;
        var release = null;
        var leaving = null;
        var fading = null;
        var stopped = false;
        var offs = [];
        var retry = null;
        var tries = 0;

        function seenKey(season) {
            var room = store.get() && store.get().room;
            return (room ? room.code : "") + ":" + season;
        }

        function seen(season, mark) {
            var room = store.get() && store.get().room;
            if (mark && act && typeof act.seasonSeen === "function")
                act.seasonSeen({ season: season });
            else if (!mark && room && typeof room.season_seen === "number" && room.season_seen >= season)
                return true;
            try {
                if (mark)
                    window.localStorage.setItem(SEEN, seenKey(season));
                return window.localStorage.getItem(SEEN) === seenKey(season);
            }
            catch (e) {
                return seen.last === seenKey(season) || (mark && !(seen.last = seenKey(season)));
            }
        }

        function unblock() {
            clearTimeout(release);
            release = null;
            if (input && block)
                input.onShouldBlockInput.remove(block);
            block = null;
        }

        // Cancel or Select closes it from a controller or the keyboard. Both stay held for a moment, so the same press
        // doesn't also reach the hub underneath.
        function listen() {
            if (block || !input || !names)
                return;
            block = function (e) {
                if (!e || (e.inputName !== names.Cancel && e.inputName !== names.Select))
                    return false;
                if (open)
                    hide();
                return true;
            };
            input.onShouldBlockInput.add(block);
        }

        function takeOut() {
            clearTimeout(fading);
            fading = null;
            if (leaving)
                leaving.remove();
            leaving = null;
        }

        // The press that closes it is still being handled by its own button, so it fades first and goes after that.
        function hide() {
            if (!open)
                return;
            leaving = open;
            open = null;
            Motion.leave(leaving.element, "fade");
            fading = setTimeout(takeOut, FADE_MS);
            clearTimeout(release);
            release = setTimeout(unblock, RELEASE_MS);
        }

        class Finale extends std.preact.Component {
            constructor(props) {
                super(props);
                var self = this;
                self.els = {};
                self.keep = {};
                ["title", "body"].forEach(function (k) { self.keep[k] = function (el) { self.els[k] = el; }; });
            }

            componentDidMount() {
                Motion.enter(this.els.title, "finish", { colour: Kit.teamVar(this.props.season.players[0].team) });
                Motion.enter(this.els.body, "rise", { order: 6, sound: false });
            }

            componentWillUnmount() {
                if (this.base)
                    Motion.stop(this.base);
            }

            render(props) {
                var h = Kit.h;
                var s = props.season;
                var c = closing(s);
                var first = s.players[0];
                return h("div", { className: "mp-season-final" },
                    circuit && s.track !== null ? h("div", { className: "mp-season-final-image" }, h(circuit, { trackID: s.track, modifiers: "teamManagement standingsGrandPrix" })) : null,
                    h("div", { className: "mp-season-final-shade" }),
                    h("div", { className: "mp-season-final-edge", style: { backgroundColor: Kit.teamVar(first.team) } }),
                    h("div", { className: "mp-season-final-content" },
                        h("div", { ref: this.keep.title, className: "mp-season-final-title" },
                            h(Kit.TeamMark, { team: first.team, size: "xl" }),
                            h(Kit.Title, { size: "hero", team: first.team, over: c.over, sub: c.sub }, c.title)),
                        h("div", { ref: this.keep.body, className: "mp-season-final-body" },
                            h("div", { className: "mp-season-final-order" }, order(s, null, null, s.players.length > FINAL_TALL ? FINAL_ROW : 0)),
                            h("div", { className: "mp-season-final-side" },
                                h(Chart, { season: s, width: 66, height: 22 }),
                                h("div", { className: "mp-season-awards" }, c.awards.map(function (a) {
                                    return h(Kit.Row, { key: a.label, size: "s", title: a.label, end: a.value + ", " + a.count });
                                })))),
                        h(Kit.Button, { label: "Continue", size: "l", onSelect: hide })));
            }
        }

        function show(season) {
            if (stopped || open || !season.players.length || !std.screen.is("hub"))
                return;
            seen(season.season, true);
            done();
            takeOut();
            unblock();
            listen();
            open = std.ui.mount("hub", Finale, { season: season }, { live: false });
        }

        function done() {
            if (closeReader)
                closeReader();
            closeReader = null;
        }

        function again() {
            if (retry || ++tries > DIALOG_TRIES)
                return;
            retry = setTimeout(function () {
                retry = null;
                check();
            }, DIALOG_MS);
        }

        function check() {
            if (stopped || open || closeReader || !std.screen.is("hub") || !players(store.get()).length)
                return;
            var next = data.get(["Races"], "nextRaceID", null);
            var season = data.get(["SeasonStandings"], "currentSeasonID", null);
            if (season === null || next === null || (next !== -1 && data.get(["Races", String(next)], "isF1Race", null) !== false) || seen(season))
                return;
            // The game's own end-of-season screens come first.
            if (dialogOpen())
                return again();
            closeReader = reader.open(function (s) {
                if (!s.over || !s.finished || !s.players.length || seen(s.season))
                    return;
                show(s);
            });
            if (open)
                done();
        }

        if (std.screen.view === "TeamManagement") {
            offs.push(data.watch(["Races"], "nextRaceID", check));
            offs.push(std.events.on("screen", function (e) {
                tries = 0;
                if (e && e.id === "hub")
                    return check();
                if (open) {
                    open.remove();
                    open = null;
                    unblock();
                }
                takeOut();
                done();
            }));
            offs.push(store.watch(players, check));
            std.game.require(BACKGROUND).then(function (m) { circuit = (m && m.CircuitBackground) || null; }, function () { return null; });
            Promise.all([std.game.require(INPUT), std.game.require(INPUT_TYPES)]).then(function (m) {
                if (stopped || !m[0] || !m[0].onShouldBlockInput || !m[1] || !m[1].InputName)
                    return;
                input = m[0];
                names = m[1].InputName;
                if (open)
                    listen();
            }, function () { return null; });
        }

        return {
            show: show,
            stop: function () {
                stopped = true;
                clearTimeout(retry);
                takeOut();
                done();
                unblock();
                offs.forEach(function (o) {
                    if (typeof o === "function")
                        o();
                    else if (o && o.remove)
                        o.remove();
                });
                if (open)
                    open.remove();
                open = null;
            }
        };
    }

    return {
        id: "season",
        model: {
            players: players, raceTeams: raceTeams, sprintIsApart: sprintIsApart, summary: summary, gapText: gapText, fit: fit,
            progressText: progressText, compare: compare, pair: pair, spread: spread, chart: chart, closing: closing,
            isF1Standings: isF1Standings, points: points, ordinal: ordinal
        },
        // For the room page: Kit.h(Season.Page, { width: 84 }), width in vh. Draws nothing without a room.
        Page: function (props) {
            return shown ? Kit.h(shown, { width: props && props.width }) : null;
        },
        mount: function (std, store, act) {
            var on = true;
            var release = Kit.use(std);
            var reader = createReader(std, store);
            var marks = createMarks(std, store);
            var finale = createFinale(std, store, reader, marks.dialogOpen, act);
            shown = buildPage(std, reader, finale);
            return function () {
                if (!on)
                    return;
                on = false;
                shown = null;
                finale.stop();
                reader.stop();
                marks.remove();
                release();
            };
        }
    };
});
