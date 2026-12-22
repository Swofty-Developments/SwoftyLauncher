define(["./kit", "./motion"], function (Kit, Motion) {
    "use strict";

    var ROW = "project/modules/raceWeekend/raceStandings/RaceStandingsRow";
    var AREA = "weekend.bottom";
    var OTHER_VIEW = ".DataViewContent_root, .StrategyView_root";
    var CONTROLS = ".ControlPanel_container";
    var AWAY = /(^|\s)(hideUI|collapsedUI|dilemma|hidden)(\s|$)/;

    var SHOW_MS = 2800;
    var GAP_MS = 1500;
    var SETTLE_MS = 1000;
    var LATEST_SETTLES = 4;
    var STALE_MS = 6000;
    var FASTEST_AGAIN_MS = 20000;
    var FAST_RATE = 8;
    var NAMES_MS = 5000;
    var PEOPLE_MS = 8000;
    var RANK = { places: 1, pit: 2, fastest: 3, out: 4 };
    var OVER = ["chequered", "finishing", "finished"];

    function list(v) {
        return Array.isArray(v) ? v : [];
    }

    function liveOf(state) {
        return (state && state.room && state.live) || null;
    }

    function hasTeam(m) {
        return typeof m.team === "number" && m.team > 0 && !m.spectator;
    }

    function owners(state) {
        var live = liveOf(state);
        var out = {};
        list(live && live.members).forEach(function (m) {
            if (hasTeam(m))
                out[m.team] = { id: m.id, name: m.name || "Player", me: m.id === live.me, away: m.connected === false };
        });
        return out;
    }

    function names(all) {
        if (all.length > 3)
            return all.slice(0, 2).join(", ") + " and " + (all.length - 2) + " more";
        return all.length < 2 ? all.join("") : all.slice(0, -1).join(", ") + " and " + all[all.length - 1];
    }

    function speed(rate) {
        return typeof rate === "number" && rate > 0 ? Math.round(rate * 10) / 10 + "x" : null;
    }

    function isRace(kind) {
        return kind === "race" || kind === "sprint";
    }

    function sees(live, me, noun, short) {
        var showing = live.race.showing;
        if (me && me.host)
            return { on: true, text: "Your game runs it", tone: null };
        if (live.not_live || (showing && showing.shows === false))
            return { on: false, text: "Your game doesn't show the host's " + noun + " right now", tone: "warning" };
        if (showing && showing.shows === true && live.race.frames_stale === true)
            return { on: true, text: "Waiting for the host's game", tone: "waiting" };
        if (showing && showing.shows === true)
            return { on: true, text: short ? "Live" : "You see the host's " + noun + " live", tone: "live" };
        return { on: true, text: "The host's game runs it", tone: null };
    }

    function status(state, kind) {
        var live = liveOf(state);
        if (!live || !live.race || live.race.gate || live.host_left)
            return null;
        var members = list(live.members);
        var find = function (test) { return members.filter(test)[0] || null; };
        var me = find(function (m) { return m.id === live.me; });
        var noun = isRace(kind) ? "race" : "session";
        var call = function (m) { return m.id === live.me ? "You" : m.name || "Player"; };
        var own = function (m) { return m.id === live.me; };
        var here = members.filter(function (m) { return m.connected !== false; });
        here = here.filter(own).concat(here.filter(function (m) { return !own(m); }));
        var racing = here.filter(hasTeam);
        var watching = here.filter(function (m) { return m.spectator; });
        var away = members.filter(function (m) { return m.connected === false && hasTeam(m); });
        var people = [];
        if (racing.length)
            people.push(names(racing.map(call)) + (racing.length === 1 && !own(racing[0]) ? " races" : " race"));
        if (watching.length)
            people.push(names(watching.map(call)) + (watching.length === 1 && !own(watching[0]) ? " watches" : " watch"));
        if (away.length)
            people.push(names(away.map(call)) + (away.length === 1 && !own(away[0]) ? " is away" : " are away"));
        var by = live.race.rate_by && live.race.rate_by.member;
        var setter = by ? find(function (m) { return m.id === by; }) : null;
        return {
            title: "Shared " + noun,
            rate: speed(live.race.rate),
            by: setter ? "set by " + (own(setter) ? "you" : setter.name) : null,
            sees: sees(live, me, noun, !!setter && !!setter.host),
            people: people.join(". ")
        };
    }

    function lapTime(s) {
        if (typeof s !== "number" || !(s > 0))
            return "";
        var ms = Math.round(s * 1000);
        var rest = ms % 60000;
        var text = Math.floor(rest / 1000) + "." + ("00" + rest % 1000).slice(-3);
        return ms < 60000 ? text : Math.floor(ms / 60000) + ":" + (rest < 10000 ? "0" : "") + text;
    }

    function momentText(m) {
        var n = Math.abs(m.delta || 0);
        switch (m.kind) {
            case "places": return m.code + (m.delta > 0 ? " gains " : " loses ") + (n === 1 ? "a place" : n + " places") + ", now P" + m.position;
            case "pit": return m.code + " pits" + (m.position ? " from P" + m.position : "");
            case "fastest": return m.code + " sets the fastest lap" + (m.time ? ", " + lapTime(m.time) : "");
            default: return m.code + " is out";
        }
    }

    // Turns the cars of players into at most one moment at a time. All waits are real seconds, so it reads the same at 16x.
    function createMoments() {
        var known = {};
        var queue = [];
        var current = null;
        var quiet = 0;
        var key = null;
        var clock = null;
        var fastest;
        var fastestAt = {};

        function reset() {
            known = {};
            queue = [];
            current = null;
            quiet = 0;
            fastest = undefined;
            fastestAt = {};
        }

        function add(now, car, kind, more) {
            var m = Object.assign({ kind: kind, carId: car.carId, teamId: car.teamId, code: (car.driver && car.driver.code) || "Car", at: now, position: car.position }, more);
            queue = queue.filter(function (q) {
                if (q.carId !== m.carId)
                    return true;
                if (q.kind === kind && kind === "places")
                    m.delta += q.delta;
                return q.kind !== kind && kind !== "out";
            });
            if (kind !== "places" || m.delta)
                queue.push(m);
        }

        function track(now, car, racing, calm, settle) {
            var k = known[car.carId];
            var out = car.status === "dnf";
            var pit = !!(car.inPit || car.inGarage);
            if (!k) {
                known[car.carId] = { from: car.position, at: car.position, since: now, moved: now, pit: pit, out: out };
                return;
            }
            if (out && !k.out)
                add(now, car, "out");
            k.out = out;
            if (out || car.finished || !racing)
                return;
            if (car.inPit && !k.pit && !calm && car.lap > 0)
                add(now, car, "pit", { position: k.from || car.position });
            if (pit || calm || k.pit)
                k.from = null;
            k.pit = pit;
            if (car.position !== k.at) {
                if (k.at === k.from)
                    k.moved = now;
                k.at = car.position;
                k.since = now;
            }
            if (pit || calm || car.position === null || !(car.lap > 1))
                return;
            if (now - k.since < settle && (k.from === null || now - k.moved < settle * LATEST_SETTLES))
                return;
            if (k.from !== null && k.at !== k.from)
                add(now, car, "places", { delta: k.from - k.at });
            k.from = k.at;
        }

        function step(now, input) {
            var s = input.session;
            var time = typeof s.raceTime === "number" ? s.raceTime : null;
            if (key !== s.stageName || (time !== null && clock !== null && time < clock - 1))
                reset();
            key = s.stageName;
            clock = time;
            if (!s.inSession || OVER.indexOf(s.state) >= 0) {
                queue = [];
                current = null;
                return null;
            }
            var racing = isRace(s.kind);
            var calm = !!(s.safetyCar || s.vsc || s.redFlag);
            var fast = input.rate >= FAST_RATE;
            list(input.cars).forEach(function (car) {
                if (!input.owners[car.teamId])
                    return;
                track(now, car, racing, calm, fast ? SETTLE_MS * 1.8 : SETTLE_MS);
                var f = s.fastestLap;
                if (!f || fastest === undefined || f.driverId !== car.driverId || calm || (racing && !(car.lap > 2)))
                    return;
                if ((fastest && fastest.driverId === f.driverId && fastest.time === f.time) || now - (fastestAt[car.carId] || -FASTEST_AGAIN_MS) < FASTEST_AGAIN_MS)
                    return;
                fastestAt[car.carId] = now;
                add(now, car, "fastest", { time: f.time });
            });
            fastest = s.fastestLap || null;
            queue = queue.filter(function (m) { return now - m.at < STALE_MS && (!calm || m.kind === "out"); });
            if (current && now < current.until && (!calm || current.kind === "out"))
                return current;
            current = null;
            var ready = queue.filter(function (m) { return m.kind !== "places" || known[m.carId].at === m.position; });
            if (now < quiet || !ready.length)
                return null;
            var next = ready.reduce(function (a, b) { return RANK[b.kind] > RANK[a.kind] ? b : a; });
            queue = queue.filter(function (m) { return m !== next; });
            var owner = input.owners[next.teamId];
            current = Object.assign({}, next, { until: now + SHOW_MS, name: owner.me ? "You" : owner.name, text: momentText(next) });
            quiet = current.until + (fast ? GAP_MS * 2 : GAP_MS);
            return current;
        }

        return { step: step, reset: reset };
    }

    function rowMarks(owner, how) {
        if (!owner)
            return null;
        return { edge: !owner.me, name: how.now || how.names || how.hover ? "on" : how.camera ? "brief" : null };
    }

    function mapCss(teams) {
        return teams.map(function (t) {
            return ".MinimapDot_dot.small.team" + t + " { width: 1.1111111111rem; height: 1.1111111111rem; border-width: 0.1666666667rem; }";
        }).join("\n");
    }

    function mountMap(std, store) {
        var sheet = null;
        function paint(teams) {
            if (sheet)
                sheet.remove();
            sheet = teams ? std.game.cssText(mapCss(teams.split(","))) : null;
        }
        var off = store.watch(function (state) { return Object.keys(owners(state)).join(","); }, paint, { now: true });
        return function () {
            off();
            paint("");
        };
    }

    // Wraps the tower's row: one or two children more on a player's car, the game's own row when anything goes wrong.
    function patchRows(Row, marks, log) {
        var proto = Row.prototype;
        var render = proto.render;
        var ownUnmount = Object.prototype.hasOwnProperty.call(proto, "componentWillUnmount");
        var unmount = proto.componentWillUnmount;
        var rows = new Set();
        var on = true;

        function patchedRender() {
            var tree = render.apply(this, arguments);
            if (!on || !tree)
                return tree;
            try {
                rows.add(this);
                var more = marks(this);
                return more.length ? Object.assign({}, tree, { children: [].concat(tree.children || [], more) }) : tree;
            } catch (e) {
                on = false;
                log(e);
                return tree;
            }
        }

        function patchedUnmount() {
            rows.delete(this);
            return unmount ? unmount.apply(this, arguments) : undefined;
        }

        proto.render = patchedRender;
        proto.componentWillUnmount = patchedUnmount;

        function redraw(test) {
            rows.forEach(function (row) {
                if (!test || test(row))
                    row.enqueueForceUpdate();
            });
        }

        // Rows that were drawn before the wrap, and may not change for minutes: Preact keeps the component on its element.
        function redrawOld(found) {
            for (var i = 0; i < found.length; i++) {
                var row = found[i]._component;
                if (row && row instanceof Row)
                    row.enqueueForceUpdate();
            }
        }

        return {
            redraw: redraw,
            redrawOld: redrawOld,
            remove: function () {
                on = false;
                if (proto.render === patchedRender)
                    proto.render = render;
                if (proto.componentWillUnmount === patchedUnmount) {
                    if (ownUnmount)
                        proto.componentWillUnmount = unmount;
                    else
                        delete proto.componentWillUnmount;
                }
                redraw();
                rows.clear();
            }
        };
    }

    function buildLine(std) {
        var h = std.h;

        return class LiveLine extends std.preact.Component {
            componentDidMount() {
                this.moved();
            }

            componentDidUpdate() {
                this.moved();
            }

            componentWillUnmount() {
                if (this.root)
                    Motion.stop(this.root);
                this.root = null;
            }

            moved() {
                var view = this.props.view;
                var what = !view.shown ? null : view.moment || "status";
                var rate = view.status && view.status.rate;
                if (what !== this.what && what && this.root)
                    Motion.enter(this.root, view.moment ? "rise" : "fade", { sound: false });
                else if (what === "status" && this.rate && rate && rate !== this.rate && this.rateEl)
                    Motion.enter(this.rateEl, "pulse", { sound: false });
                this.what = what;
                this.rate = rate;
            }

            render() {
                var self = this;
                var view = self.props.view;
                var s = view.status;
                var m = view.moment;
                if (!view.shown || !s)
                    return null;
                return h("div", { className: Kit.cls("mp-live-line", view.raised && "mp-live-line-raised") },
                    h("div", { className: "mp-live-body", ref: function (el) { self.root = el; } },
                        m ? h("div", { key: "moment", className: "mp-live-moment" },
                            h("div", { className: "mp-live-mark", style: { backgroundColor: Kit.teamVar(m.teamId) } }),
                            h("div", { className: "mp-live-player" }, m.name),
                            h("div", { className: "mp-live-text" }, m.text))
                            : h("div", { key: "status", className: "mp-live-status" },
                                h("div", { className: "mp-live-title" }, s.title),
                                s.rate ? h("div", { className: "mp-live-rate", ref: function (el) { self.rateEl = el; } }, s.rate) : null,
                                s.by ? h("div", { className: "mp-live-by" }, s.by) : null,
                                h("div", { className: Kit.cls("mp-live-sees", s.sees.tone && "mp-tone-" + s.sees.tone) }, s.sees.text)),
                        !m && view.people && s.people ? h("div", { key: "people", className: "mp-live-people" }, s.people) : null));
            }
        };
    }

    function mountHud(std, store) {
        var h = std.h;
        var release = Kit.use(std);
        var moments = createMoments();
        var alive = true;
        var rows = null;
        var teams = {};
        var stage = null;
        var namesUntil = 0;
        var namesOn = false;
        var peopleUntil = 0;
        var view = { shown: false, raised: false, people: false, moment: null, status: null };
        var line = std.ui.mount(AREA, buildLine(std), { view: view }, { live: false });

        function warn(e) {
            std.log.error("live tower: " + ((e && e.message) || e));
        }

        function marks(row) {
            var owner = teams[row.state.teamID];
            var standing = row.props.standing;
            var now = !!view.moment && view.moment.carId === standing.carID;
            var camera = row.props.selectedDriverID === standing.driverID;
            var mark = rowMarks(owner, { now: now, names: namesOn, hover: !!row.state.hover, camera: camera });
            var out = [];
            if (!mark)
                return out;
            if (mark.edge)
                out.push(h("div", { key: "mp-live-edge", className: Kit.cls("mp-live-edge", now && "mp-live-edge-now"), style: { backgroundColor: Kit.teamVar(row.state.teamID) } }));
            if (mark.name)
                out.push(h("div", { key: "mp-live-who", className: Kit.cls("mp-live-who", "mp-live-who-" + mark.name, camera && "mp-live-who-camera", owner.away && "mp-live-who-away") },
                    h("div", { className: "mp-live-who-name" }, owner.me ? "You" : owner.name)));
            return out;
        }

        function draw(next) {
            var changed = Object.keys(next).some(function (k) { return next[k] !== view[k]; });
            if (!changed)
                return;
            var before = view;
            view = Object.assign({}, view, next);
            line.update({ view: view });
            if (rows && before.moment !== view.moment)
                rows.redraw(function (row) {
                    var id = row.props.standing.carID;
                    return (before.moment && before.moment.carId === id) || (view.moment && view.moment.carId === id);
                });
        }

        function onScreen() {
            var controls = document.querySelector(CONTROLS);
            return !!controls && !AWAY.test(String(controls.className || "")) && !document.querySelector(OTHER_VIEW);
        }

        function restate(kind) {
            var next = status(store.get(), kind);
            if (next && view.status && next.people !== view.status.people)
                peopleUntil = Date.now() + PEOPLE_MS;
            draw({ status: next });
        }

        function poll() {
            if (!std.screen.is("weekend"))
                return draw({ shown: false, moment: null });
            var now = Date.now();
            var s = std.race.session;
            if (s.stageName !== stage) {
                stage = s.stageName;
                restate(s.kind);
                if (s.inSession) {
                    namesUntil = now + NAMES_MS;
                    peopleUntil = now + PEOPLE_MS;
                }
            }
            var names = now < namesUntil;
            if (names !== namesOn) {
                namesOn = names;
                if (rows)
                    rows.redraw(function (row) { return !!teams[row.state.teamID]; });
            }
            var shared = !!view.status && view.status.sees.on;
            var moment = null;
            if (shared)
                moment = moments.step(now, { session: s, cars: std.race.cars, owners: teams, rate: store.get().live.race.rate });
            else
                moments.reset();
            draw({ shown: !!view.status && s.inSession && onScreen(), raised: !!s.paused, people: now < peopleUntil, moment: moment });
        }

        var offTeams = store.watch(owners, function (next) {
            teams = next || {};
            if (rows)
                rows.redraw();
        }, { now: true });
        var offStatus = store.watch("live", function () { restate(std.race.session.kind); }, { now: true });
        var sub = std.events.on("poll", poll);

        std.game.require(ROW).then(function (m) {
            var Row = m && m.RaceStandingsRow;
            if (!alive || !Row || !Row.prototype || typeof Row.prototype.render !== "function")
                return;
            rows = patchRows(Row, marks, warn);
            rows.redrawOld(document.querySelectorAll(".RaceStandingsRow_root"));
        }).then(null, warn);

        return function () {
            alive = false;
            sub.remove();
            offTeams();
            offStatus();
            if (rows)
                rows.remove();
            rows = null;
            line.remove();
            release();
        };
    }

    return {
        id: "live",
        model: {
            owners: owners, names: names, speed: speed, status: status, lapTime: lapTime, momentText: momentText,
            createMoments: createMoments, rowMarks: rowMarks, mapCss: mapCss, patchRows: patchRows
        },
        mount: function (std, store) {
            var where = std.screen.view;
            if (where === "MinimapContent")
                return mountMap(std, store);
            return where === "RaceWeekend" ? mountHud(std, store) : function () { };
        }
    };
});
