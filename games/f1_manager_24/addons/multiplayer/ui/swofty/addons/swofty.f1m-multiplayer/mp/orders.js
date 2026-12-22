// What becomes of a guest's order, in the game's own driver panels. The order travels to the host's game; what the guest's
// panel shows of it comes back through the car's own values, which the game puts back when the host's car did not take
// them (native/f1m/core/orders.hpp, Echo). This file only says what those values and the room's answers prove.
define(["./kit", "./motion", "./native"], function (Kit, Motion, Native) {
    "use strict";

    var RW = "project/modules/raceWeekend/";
    var TICK_MS = 250;
    var STILL_MS = 3000;
    // Host seconds a value has to stay before it is the host's: the core gives up on it after 4 (Echo::PATIENCE).
    var HOLD_S = 5;
    var JUMP_S = 30;
    var RETURN_MS = 1500;
    var UNSEEN_S = 2;
    var OUT_S = 15;
    var QUIET_MS = 8000;
    var BLIND_MS = 10000;
    var FRESH_MS = 500;
    var SHOWN_MS = { taken: 3000, unconfirmed: 5000, refused: 9000, returned: 9000, noanswer: 9000, lost: 9000 };
    var NOT_CALLED = 0;
    var IN_GARAGE = 6;

    // kind: value = the car's own value comes back from the host; called / uncalled / out = the pit state does; none =
    // only a refusal does. quiet orders are choices on a screen that ends with one confirm: shown only when refused.
    var ORDERS = {
        pace: { group: "pace", kind: "value", prop: "tyreWearStrategy", title: "Pace" },
        lift_coast: { group: "fuel", kind: "value", prop: "liftAndCoastStrategy", title: "Fuel" },
        ers: { group: "ers", kind: "value", prop: "ersStrategy", title: "ERS" },
        ers_overtake: { group: "battle", kind: "value", prop: "ersOvertakeAssist", title: "ERS battle assist" },
        clear_air: { group: "air", kind: "value", prop: "avoidDirtyAir", title: "Clear air" },
        kerbs: { group: "kerbs", kind: "value", prop: "avoidKerbs", title: "Avoid kerbs" },
        defend: { group: "defend", kind: "value", prop: "defenceStrategy", title: "Defending" },
        attack: { group: "attack", kind: "value", prop: "overtakeStrategy", title: "Overtaking" },
        team_orders: { group: "team", kind: "value", prop: "allowTeamMatePast", title: "Let team mate past" },
        pit_request: { group: "pit", kind: "called", prop: "pitStopState", title: "Pit stop", say: "Box" },
        pit_call_in: { group: "pit", kind: "called", prop: "pitStopState", title: "Pit", say: "Come in" },
        pit_cancel: { group: "pit", kind: "uncalled", prop: "pitStopState", title: "Pit", say: "Stay out" },
        pit_release: { group: "out", kind: "out", prop: "pitStopState", title: "Send out", say: "" },
        delay_pit: { group: "later", kind: "none", title: "Pit stop", say: "One lap later", onlyOn: true },
        delay_pit_if_infront: { group: "later", kind: "none", title: "Pit stop", say: "Wait if the car ahead stops", onlyOn: true },
        pit_on_sc: { group: "safety", kind: "none", title: "Pit stop", say: "On a safety car", onlyOn: true },
        retire: { group: "retire", kind: "none", title: "Retire the car", say: "" },
        auto_stop: { group: "plan", kind: "none", title: "Run plan", say: "Stop" },
        setup_submit: { group: "setup", kind: "none", title: "Set-up", say: "" },
        car_setup: { group: "setup", kind: "none", title: "Set-up", say: "", quiet: true },
        setup_update: { group: "setup", kind: "none", title: "Set-up", say: "", quiet: true },
        setup_preview: { group: "setup", kind: "none", title: "Set-up", say: "", quiet: true },
        setup_cancel: { group: "setup", kind: "none", title: "Set-up", say: "", quiet: true },
        setup_best: { group: "setup", kind: "none", title: "Set-up", say: "", quiet: true },
        run_plan: { group: "setup", kind: "none", title: "Set-up", say: "", quiet: true },
        tyre_select: { group: "setup", kind: "none", title: "Tyres", say: "", quiet: true },
        fuel_load: { group: "setup", kind: "none", title: "Fuel load", say: "", quiet: true },
        quali_replace_part: { group: "parts", kind: "none", title: "New parts", say: "", quiet: true }
    };

    // The game's own names for its modes, by value.
    var LABELS = {
        pace: ["[PACE_ATTACK]", "[PACE_AGGRESSIVE]", "[PACE_STANDARD]", "[PACE_LIGHT]", "[PACE_CONSERVE]"],
        fuel: ["[LIFT_COAST_PUSH]", "[LIFT_COAST_BALANCED]", "[LIFT_COAST_CONSERVE]"]
    };

    // What the core and the room answer, in the player's words. First match wins.
    var REASONS = [
        [/retiring/, "This car is retiring."],
        [/already in the pits/, "The car is already in the pits."],
        [/no pit call to cancel/, "No stop was called."],
        [/pit release block|release hold/, "The car can't leave the garage yet."],
        [/race this weekend live/, "This weekend isn't raced together."],
        [/session is over/, "That session is over."],
        [/given in another session/, "It was meant for another session."],
        [/has not started/, "The session hasn't started yet."],
        [/had already started/, "The session had already started."],
        [/went on to another session/, "The host already moved on."],
        [/^car \d+ is not .+'s$/, "This is not your car."],
        [/does not say whose/, "The host's game can't tell the cars apart yet."],
        [/no race session/, "No session is running at the host."],
        [/is not in this session|not a car index/, "This car isn't in the session."],
        [/does not have that tyre set/, "The car doesn't have that tyre set."],
        [/another compound/, "That tyre set is another compound at the host."],
        [/do not change during a race/, "Fuel and set-up can't change in a race."],
        [/still being fitted/, "The last set-up is still being fitted."],
        [/not captured yet|not there yet|unavailable/, "The host's game isn't ready for orders."],
        [/did not take/, "The host's game didn't take it for this car."]
    ];
    var REFUSED = "The host's game refused it.";
    var NOTICE = /^The host's game refused your (\S*) order: ([\s\S]*)$/;

    function has(o, k) {
        return Object.prototype.hasOwnProperty.call(o, k);
    }

    function specOf(command) {
        return has(ORDERS, String(command)) ? ORDERS[command] : null;
    }

    function plainReason(reason) {
        var text = String(reason || "");
        for (var i = 0; i < REASONS.length; i++)
            if (REASONS[i][0].test(text))
                return REASONS[i][1];
        return REFUSED;
    }

    function refusalOf(notice) {
        var m = notice && notice.kind === "order_refused" ? NOTICE.exec(String(notice.text || "")) : null;
        if (!m)
            return null;
        var car = /\bcar (\d+)\b/.exec(m[2]);
        return { command: m[1], car: car ? Number(car[1]) : null, reason: m[2] };
    }

    function same(a, b) {
        return a !== undefined && a !== null && Number(a) === Number(b);
    }

    function matches(order, now) {
        if (order.kind === "value")
            return same(now, order.want);
        if (now === undefined || now === null)
            return false;
        if (order.kind === "uncalled")
            return now === NOT_CALLED;
        if (order.kind === "called")
            return now !== NOT_CALLED && now !== IN_GARAGE;
        return order.kind === "out" && now !== IN_GARAGE;
    }

    function open(order) {
        return order.state === "sent" || order.state === "waiting";
    }

    function failed(order) {
        return order.state === "refused" || order.state === "returned" || order.state === "noanswer" || order.state === "lost";
    }

    // opts: read(car, prop) the car's value on this screen, clock() the host's session second or null, paused() whether the
    // room says the host's game is paused (true, false, or null when it doesn't say), changed(orders that changed).
    function createTracker(opts) {
        var orders = [];
        var values = {};
        var clock = null;
        var movedAt = null;
        var gone = false;
        var changed = opts.changed || function () { };

        function put(order, state, now, why) {
            if (order.state === state && order.why === (why || null))
                return false;
            order.state = state;
            order.why = why || null;
            if (!open(order))
                order.settledAt = now;
            return true;
        }

        function tell(list) {
            if (list.length)
                changed(list);
        }

        function current(car, group) {
            return orders.filter(function (o) { return o.car === car && o.group === group; })[0] || null;
        }

        function still(now) {
            if (opts.paused && opts.paused() === true)
                return true;
            return clock !== null && movedAt !== null && now - movedAt >= STILL_MS;
        }

        // The host's seconds that went by since the last look. A jump is a new session or a catch-up, not time held.
        function advance(now) {
            var next = opts.clock();
            var by = 0;
            if (typeof next !== "number" || !isFinite(next)) {
                clock = null;
                return 0;
            }
            if (clock === null)
                movedAt = now;
            else if (next !== clock) {
                by = Math.abs(next - clock);
                by = by > JUMP_S ? 1 : by;
                movedAt = now;
            }
            clock = next;
            return by;
        }

        function look(order, now, by) {
            var waits = still(now);
            order.held += by;
            if (order.kind === "none") {
                if (waits)
                    return put(order, "waiting", now);
                put(order, "sent", now);
                return now - order.at >= QUIET_MS && put(order, "unconfirmed", now);
            }
            if (order.accepted)
                return put(order, waits ? "waiting" : "taken", now);
            var is = opts.read(order.car, order.prop);
            if (is === undefined || is === null)
                return now - order.at >= QUIET_MS && !waits ? put(order, "unconfirmed", now) : put(order, waits ? "waiting" : "sent", now);
            var match = matches(order, is);
            if (match && (order.leftAt !== null || order.kind === "out"))
                return put(order, "taken", now);
            if (match) {
                order.seen = true;
                if (order.held >= HOLD_S)
                    return put(order, "taken", now);
            } else if (order.kind === "out") {
                if (order.held >= OUT_S)
                    return put(order, "noanswer", now);
            } else if (order.seen || order.held >= UNSEEN_S) {
                order.leftAt = order.leftAt === null ? now : order.leftAt;
                if (now - order.leftAt >= RETURN_MS)
                    return put(order, "returned", now);
            }
            if (clock === null && now - order.at >= BLIND_MS && !waits)
                return put(order, "unconfirmed", now);
            if (order.leftAt !== null)
                return false;
            return put(order, waits ? "waiting" : "sent", now);
        }

        function valueOf(spec, args) {
            var a = args || {};
            if (spec.kind === "value")
                return Array.isArray(a.values) ? a.values[0] : a.value;
            return null;
        }

        function refuse(order, reason, now, unsure) {
            order.unsure = !!unsure;
            return put(order, "refused", now, plainReason(reason));
        }

        return {
            // A value changed on this screen: remembered, so a refused order can show the one before it.
            value: function (car, group, is, now) {
                var key = car + ":" + group;
                var was = values[key];
                if (!was || !same(was.is, is))
                    values[key] = { is: is, before: was ? was.is : undefined, at: now };
            },
            press: function (data, now) {
                var spec = data && specOf(data.command);
                if (!spec || typeof data.car !== "number")
                    return null;
                if (spec.onlyOn && !(data.args && data.args.value))
                    return null;
                var old = current(data.car, spec.group);
                if (old && spec.quiet && !old.quiet && open(old))
                    return null;
                var want = valueOf(spec, data.args);
                var known = values[data.car + ":" + spec.group];
                var order = {
                    car: data.car, command: data.command, group: spec.group, kind: spec.kind, prop: spec.prop || null,
                    title: spec.title, say: spec.say, quiet: !!spec.quiet, want: want, at: now, pressedAt: data.at || now,
                    before: known ? (same(known.is, want) && now - known.at <= FRESH_MS ? known.before : known.is) : undefined,
                    state: "sent", why: null, unsure: false, accepted: false, held: 0, seen: false, leftAt: null, settledAt: null
                };
                orders = orders.filter(function (o) { return o !== old; }).concat([order]);
                if (clock === null)
                    advance(now);
                if (gone)
                    put(order, "lost", now);
                else if (still(now))
                    put(order, "waiting", now);
                tell([order]);
                return order;
            },
            // Today's only answer: a notice with the order's name and the reason, but not the car.
            notice: function (notice, now) {
                var r = refusalOf(notice);
                var spec = r && specOf(r.command);
                if (!spec)
                    return [];
                var hit = orders.filter(function (o) {
                    return o.group === spec.group && (open(o) || o.state === "unconfirmed") && (r.car === null || o.car === r.car);
                });
                hit.forEach(function (o) { refuse(o, r.reason, now, hit.length > 1); });
                tell(hit);
                return hit;
            },
            // The room's own list of orders, once it has one: [{ car, command, pressed_at, state, reason }].
            answers: function (list, now) {
                var hit = [];
                (Array.isArray(list) ? list : []).forEach(function (a) {
                    var spec = a && specOf(a.command);
                    var o = spec && current(a.car, spec.group);
                    if (!o || !(open(o) || o.state === "unconfirmed") || o.pressedAt !== a.pressed_at)
                        return;
                    if (a.state === "refused" ? refuse(o, a.reason, now) : a.state === "ok" && !o.accepted) {
                        if (a.state === "ok") {
                            o.accepted = true;
                            put(o, still(now) ? "waiting" : "taken", now);
                        }
                        hit.push(o);
                    }
                });
                tell(hit);
                return hit;
            },
            hostGone: function (is, now) {
                gone = !!is;
                var hit = gone ? orders.filter(open) : [];
                hit.forEach(function (o) { put(o, "lost", now); });
                tell(hit);
            },
            tick: function (now) {
                var by = advance(now);
                var hit = orders.filter(function (o) { return open(o) && look(o, now, by); });
                orders = orders.filter(function (o) {
                    var over = !open(o) && now - o.settledAt >= SHOWN_MS[o.state];
                    if (over)
                        hit.push(o);
                    return !over;
                });
                tell(hit);
                return orders.length > 0;
            },
            busy: function () { return orders.length > 0; },
            // What a car's line shows: what went wrong first, then what is under way, then what is done; the newest of each.
            view: function (car) {
                var best = null;
                orders.forEach(function (o) {
                    if (o.car !== car || (o.quiet && !failed(o)))
                        return;
                    o.rank = failed(o) ? 3 : open(o) ? 2 : 1;
                    if (!best || o.rank > best.rank || (o.rank === best.rank && o.at >= best.at))
                        best = o;
                });
                return best;
            },
            order: current,
            clear: function () {
                orders = [];
                values = {};
                clock = null;
                movedAt = null;
            }
        };
    }

    // The value a mode list marks as chosen: the car's own, but the old one as soon as an order for it is known to have
    // failed, although the game puts its value back only some seconds later.
    function chosen(order, is) {
        return order && failed(order) && order.before !== undefined && same(is, order.want) ? order.before : is;
    }

    function possessive(name) {
        return /s$/i.test(name) ? name + "'" : name + "'s";
    }

    function lineOf(order, info) {
        var host = (info && info.host) || "The host";
        var label = (info && info.label) || function () { return ""; };
        if (!order)
            return { title: "", value: "", note: "Your orders go to " + possessive(host.replace(/^The/, "the")) + " game", word: "", tone: "idle" };
        var out = { title: order.title, value: order.kind === "value" ? label(order.group, order.want) : order.say || "", note: "", word: "Sent", tone: "waiting" };
        switch (order.state) {
            case "waiting":
                out.word = "Waiting";
                out.note = info && info.paused === true ? possessive(host) + " game is paused" : possessive(host) + " race stands still";
                break;
            case "taken":
                out.word = order.kind === "called" ? "Called" : "Done";
                out.tone = "ready";
                break;
            case "refused":
                out.word = "Refused";
                out.tone = "lost";
                out.note = order.why + (order.unsure ? " It may be your other car." : "");
                break;
            case "returned":
                var back = order.kind === "value" && order.before !== undefined ? label(order.group, order.before) : "";
                out.word = "Refused";
                out.tone = "lost";
                out.note = back ? "The car stays on " + back : "The car didn't take it. Try again.";
                break;
            case "noanswer":
                out.word = "No answer";
                out.tone = "warning";
                out.note = "Still in the garage. Send it out again.";
                break;
            case "lost":
                out.word = "Not sent";
                out.tone = "lost";
                out.note = host + " is away";
                break;
            case "unconfirmed":
                out.tone = "idle";
                out.note = "No confirmation comes for this one";
                break;
        }
        if (order.state === "refused" || order.state === "returned")
            out.value = "";
        return out;
    }

    // Whose car the camera is on, when it is not the player's own.
    function watched(live, ownTeam, driver) {
        if (!live || !driver || typeof driver.team !== "number" || driver.team === ownTeam)
            return null;
        var member = (live.members || []).filter(function (m) { return !m.spectator && m.team === driver.team; })[0];
        return { driver: driver.name || "This car", text: member ? possessive(member.name) + " car. Only " + member.name + " gives it orders." : "The game runs this car. It takes no orders." };
    }

    function guestIn(live) {
        var me = live ? (live.members || []).filter(function (m) { return m.id === live.me; })[0] : null;
        return !!(live && live.race && live.race.session && !live.not_live && me && !me.host && !me.spectator);
    }

    function mapRows(vnode, attr, fn) {
        if (!vnode || typeof vnode !== "object" || vnode.nodeName === undefined)
            return vnode;
        var a = vnode.attributes || {};
        if (a[attr] !== undefined && typeof a.onSelect === "function")
            return Object.assign({}, vnode, { attributes: Object.assign({}, a, fn(a[attr], a)) });
        var touched = false;
        var list = (vnode.children || []).map(function (c) {
            var next = mapRows(c, attr, fn);
            touched = touched || next !== c;
            return next;
        });
        return touched ? Object.assign({}, vnode, { children: list }) : vnode;
    }

    // The class that really draws behind the game's decorators. A DataStoreComponent keeps its render on each instance
    // and calls the class above it, so that one is the one to wrap.
    function drawing(Class) {
        for (var deep = 0; deep < 6 && typeof Class === "function"; deep++) {
            var name = String(Class.name);
            if (/ \(DataStoreComponent\)$/.test(name))
                Class = Object.getPrototypeOf(Class);
            else if (/ \(Focusable\)$/.test(name)) {
                var v = Class.prototype.render.call({ state: {}, props: {} }, {}, {});
                if (!v || typeof v.nodeName !== "function")
                    return null;
                Class = v.nodeName;
            } else
                return Class;
        }
        return null;
    }

    function carIn(context) {
        var m = Array.isArray(context) ? /^PlayerCar([12])$/.exec(String(context[context.length - 1])) : null;
        return m ? Number(m[1]) : null;
    }

    function mount(std, store) {
        if (!std.screen || std.screen.view !== "RaceWeekend")
            return function () { };
        var h = std.h;
        var data = std.game.data;
        var removed = false;
        var on = null;
        var labels = null;
        var release = Kit.use(std);
        var watching = std.ui.mount("weekend.bottom", Watching, {}, { every: 500 });
        std.game.require("common/core/Localisation").then(function (m) { labels = m; }, function () { return null; });

        function live() {
            var s = store.get();
            return (s && s.room && s.live) || null;
        }

        function hostName() {
            var l = live();
            var host = l ? (l.members || []).filter(function (m) { return m.host; })[0] : null;
            var name = host && host.name ? String(host.name) : "The host";
            return name.length > 16 ? name.slice(0, 15) + "…" : name;
        }

        function pausedByRoom() {
            var l = live();
            var is = l && l.race ? l.race.host_paused : undefined;
            return typeof is === "boolean" ? is : null;
        }

        function text(key) {
            return typeof key === "string" && labels && typeof labels.translate === "function" ? labels.translate(key) : "";
        }

        function labelOf(group, value) {
            if (group === "ers") {
                var util = std.game.peek("project/data/RaceWeekendUtil");
                var mark = util && util.getERSStrategyMarkup ? util.getERSStrategyMarkup(value) : null;
                return mark && mark.label ? text(mark.label) : "";
            }
            if (has(LABELS, group))
                return LABELS[group][Number(value)] ? text(LABELS[group][Number(value)]) : "";
            return typeof value === "boolean" ? (value ? "On" : "Off") : "";
        }

        function indexOf(slot) {
            return data.get(["RaceSim", "PlayerCar" + slot], "index", null);
        }

        function slotOf(car) {
            return indexOf(1) === car ? 1 : indexOf(2) === car ? 2 : null;
        }

        function read(car, prop) {
            var slot = slotOf(car);
            return slot ? data.get(["RaceSim", "PlayerCar" + slot, "CarInteraction"], prop, undefined) : undefined;
        }

        function clock() {
            var s = std.race.session;
            return s.kind === "race" || s.kind === "sprint" ? s.raceTime : s.timeRemaining;
        }

        function Watching() {
            var l = live();
            var s = std.race.session;
            if (!l || !s.inSession || s.focusedCar === null)
                return null;
            var at = ["DriverData", String(s.focusedCar)];
            var who = watched(l, s.playerTeamId, { team: data.get(at, "teamID", null), name: text(data.get(at, "driverLastName", "")) });
            return who ? Kit.h("div", { className: "f1m-orders-watching" },
                Kit.h("div", { className: "f1m-orders-watching-name" }, who.driver),
                Kit.h("div", { className: "f1m-orders-watching-text" }, who.text)) : null;
        }

        class OrderLine extends std.preact.Component {
            componentDidMount() {
                if (on)
                    on.lines.push(this);
            }

            componentWillUnmount() {
                var self = this;
                if (on)
                    on.lines = on.lines.filter(function (x) { return x !== self; });
                if (self.base)
                    Motion.stop(self.base);
            }

            shouldComponentUpdate() {
                return true;
            }

            componentDidUpdate() {
                var o = this.order;
                var key = o ? o.at + o.group + o.state : "";
                if (key === this.moved || !this.base)
                    return;
                this.moved = key;
                if (!o)
                    return;
                if (o.state === "sent" || o.state === "waiting")
                    Motion.enter(this.base, "order-sent");
                else if (o.state === "taken")
                    Motion.enter(this.base, "order-confirmed", { sound: false });
                else if (failed(o))
                    Motion.enter(this.base, "order-refused");
            }

            render(props) {
                if (!on)
                    return null;
                var car = indexOf(props.slot);
                this.order = on.tracker.view(car);
                var line = lineOf(this.order, { host: hostName(), paused: pausedByRoom(), label: labelOf });
                return h("div", { className: "f1m-orders-line f1m-orders-" + line.tone },
                    h("div", { className: "f1m-orders-title" }, line.title),
                    h("div", { className: "f1m-orders-value" }, line.value),
                    h("div", { className: "f1m-orders-note" }, line.note),
                    h("div", { className: "f1m-orders-word" }, line.word),
                    h("div", { className: "f1m-orders-rule" }));
            }
        }

        // The game's Native helper asks std for modules; it gets the drawing classes instead of the decorated ones.
        function plainStd() {
            return Object.create(std, { game: { value: { require: function (id) {
                return std.game.require(id).then(function (m) {
                    var out = {};
                    ["DriverPanel", "DriverCommandPit", "PaceOverview", "FuelOverview", "ErsOverview"].forEach(function (name) {
                        if (m && m[name])
                            out[name] = drawing(m[name]);
                    });
                    return out;
                });
            } } } });
        }

        function rows(attr, group, prop) {
            return function (vnode, it) {
                var slot = carIn(it.props.playerCarContext);
                var car = slot ? indexOf(slot) : null;
                var order = car === null ? null : on.tracker.order(car, group);
                var is = car === null ? undefined : read(car, prop);
                var pick = chosen(order, is);
                return mapRows(vnode, attr, function (value, a) {
                    var mark = order && same(value, order.want) ? " f1m-orders-row-" + (failed(order) ? "refused" : order.state) : "";
                    var root = String(a.rootClassName || "") + mark;
                    return pick === is ? { rootClassName: root } : { rootClassName: root, selected: same(value, pick) };
                });
            };
        }

        function start() {
            var native = Native.create(plainStd());
            var me = { lines: [], pits: {}, timer: null, watches: [], native: native, lists: [] };
            on = me;

            function run() {
                if (on === me && !me.timer)
                    me.timer = std.every(TICK_MS, function () {
                        if (!me.tracker.tick(Date.now()) && me.timer) {
                            me.timer.remove();
                            me.timer = null;
                        }
                    });
            }

            me.tracker = createTracker({
                read: read, clock: clock, paused: pausedByRoom,
                changed: function (list) {
                    if (on !== me)
                        return;
                    me.lines.slice().forEach(function (l) { l.enqueueForceUpdate(); });
                    if (list.some(function (o) { return o.group === "pace" || o.group === "fuel" || o.group === "ers"; }))
                        me.lists.forEach(function (w) { w.redraw(); });
                    // The game takes the button away on the press; a car that stays in the garage gets it back.
                    list.forEach(function (o) {
                        var pit = o.kind === "out" && failed(o) ? me.pits[slotOf(o.car)] : null;
                        if (pit && pit.base)
                            pit.setState({ pitStopState: read(o.car, "pitStopState") });
                    });
                    run();
                }
            });

            native.wrap(RW + "DriverPanel", "DriverPanel", {
                when: function (props) { return on === me && carIn(props.context) !== null; },
                render: function (vnode, it) {
                    return Native.inside(vnode, "DriverPanel_lowerPanel", function (panel) {
                        var list = Array.prototype.slice.call(panel.children || []);
                        list.splice(1, 0, h(OrderLine, { key: "f1m-orders", slot: carIn(it.props.context) }));
                        return Object.assign({}, panel, { children: list });
                    });
                }
            });
            native.wrap(RW + "driverPanel/pitting/DriverCommandPit", "DriverCommandPit", {
                when: function (props, self) {
                    var slot = carIn(props.context);
                    if (slot)
                        me.pits[slot] = self;
                    return false;
                }
            });
            [["pace/PaceOverview", "PaceOverview", "tyreWearStrategy", "pace", "tyreWearStrategy"],
                ["fuel/FuelOverview", "FuelOverview", "liftAndCoastStrategy", "fuel", "liftAndCoastStrategy"],
                ["ers/ErsOverview", "ErsOverview", "ersStrategy", "ers", "ersStrategy"]].forEach(function (p) {
                me.lists.push(native.wrap(RW + "driverPanel/" + p[0], p[1], { when: function () { return on === me; }, render: rows(p[2], p[3], p[4]) }));
                [1, 2].forEach(function (slot) {
                    me.watches.push(data.watch(["RaceSim", "PlayerCar" + slot, "CarInteraction"], p[4], function (v) {
                        var car = indexOf(slot);
                        if (on === me && car !== null)
                            me.tracker.value(car, p[3], v, Date.now());
                    }));
                });
            });
            me.watches.push(std.native.on("race.local_command", function (d) {
                if (on === me && d && slotOf(d.car))
                    me.tracker.press(d, Date.now());
            }));
            me.tracker.hostGone(!!(live() || {}).host_left, Date.now());
        }

        function stop() {
            var me = on;
            on = null;
            if (!me)
                return;
            if (me.timer)
                me.timer.remove();
            me.watches.forEach(function (w) { if (w && w.remove) w.remove(); });
            me.lines.forEach(function (l) { if (l.base) Motion.stop(l.base); });
            me.tracker.clear();
            me.native.remove();
        }

        function follow(guest) {
            if (guest && !on)
                start();
            else if (!guest)
                stop();
        }

        var known = {};
        function noticesIn(s) {
            return (s && s.notices) || [];
        }
        noticesIn(store.get()).forEach(function (n) { known[n.id] = true; });

        var unwatch = [
            store.watch(function (s) { return guestIn((s && s.room && s.live) || null); }, follow),
            store.watch(noticesIn, function (list) {
                (list || []).forEach(function (n) {
                    if (known[n.id])
                        return;
                    known[n.id] = true;
                    if (on)
                        on.tracker.notice(n, Date.now());
                });
            }),
            store.watch(function (s) { return (s && s.live && s.live.race && s.live.race.orders) || null; }, function (list) {
                if (on)
                    on.tracker.answers(list, Date.now());
            }),
            store.watch(function (s) { return !!(s && s.live && s.live.host_left); }, function (gone) {
                if (on)
                    on.tracker.hostGone(gone, Date.now());
            })
        ];
        follow(guestIn(live()));

        return function () {
            if (removed)
                return;
            removed = true;
            unwatch.forEach(function (fn) { fn(); });
            stop();
            watching.remove();
            release();
        };
    }

    return {
        id: "orders",
        model: {
            ORDERS: ORDERS, createTracker: createTracker, plainReason: plainReason, refusalOf: refusalOf, lineOf: lineOf,
            chosen: chosen, watched: watched, guestIn: guestIn, mapRows: mapRows, drawing: drawing, carIn: carIn
        },
        mount: mount
    };
});
