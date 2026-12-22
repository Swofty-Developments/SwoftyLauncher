// Deals between players as a negotiation table: both teams face each other, the terms stand between them, and a deal
// is only called done when the room's own deal book says so.
define(["./kit", "./motion"], function (Kit, Motion) {
    "use strict";

    var DAY_MS = 24 * 3600 * 1000;
    var TTL_MS = 3 * DAY_MS;
    var LATE_MS = 15000;
    var CLOCK_MS = 30000;
    var PER_PAGE = 6;
    var MONEY_MAX = 10000000000;
    var MODAL_FOCUS = 16;
    var DIALOG_GOOD = 3;
    var DIALOG_BAD = 1;
    var KINDS = {
        loan: "Driver loan", reserve_loan: "Reserve loan", swap: "Driver swap",
        design: "Design copy", engine_supply: "Engine supply", hire: "Driver hire"
    };
    var REASONS = {
        lineup: "A team would be left without two race drivers.",
        cash: "A team can't pay for it.",
        no_team: "One of the managers has no team in this career.",
        not_here: "The driver left the team before the deal could start.",
        not_driver: "This person is not a driver.",
        not_human: "One of the teams has no player any more.",
        retired: "The driver has retired.",
        expired: "The driver's contract has run out.",
        same_team: "Both sides are the same team now.",
        season_passed: "The season it was for is over.",
        not_found: "The design is gone.",
        design_not_owned: "The team doesn't own this design any more.",
        design_unfinished: "The design isn't finished yet.",
        no_engine: "The team has no engine to supply.",
        hire_off: "The host has turned driver hires off."
    };

    function list(v) {
        return Array.isArray(v) ? v : [];
    }

    function num(v) {
        return typeof v === "number" && isFinite(v) ? v : 0;
    }

    function plural(n, one, many) {
        return n + " " + (n === 1 ? one : many);
    }

    function clean(text) {
        return String(text === undefined || text === null ? "" : text).replace(/[\[\]{}|<>]/g, "").replace(/\s+/g, " ").trim();
    }

    function liveOf(state) {
        return (state && state.room && state.live) || null;
    }

    function memberOf(state, id) {
        var live = liveOf(state);
        return list(live && live.members).filter(function (m) { return m.id === id; })[0] || null;
    }

    function nameOf(state, id) {
        var m = memberOf(state, id);
        return clean(m && m.name) || "A player";
    }

    function teamOf(state, id) {
        var m = memberOf(state, id);
        return m && typeof m.team === "number" && m.team > 0 ? m.team : null;
    }

    function teamNameOf(state, id) {
        var team = teamOf(state, id);
        var room = (state && state.room) || {};
        if (!team)
            return nameOf(state, id) + "'s team";
        if (room.team_names && room.team_names[team])
            return clean(room.team_names[team]);
        var seat = list(room.members).concat(list(room.open_seats)).filter(function (s) { return s.team === team; })[0];
        return clean(seat && seat.team_name) || nameOf(state, id) + "'s team";
    }

    function plainMoney(value) {
        return "$" + String(Math.abs(Math.round(value))).replace(/\B(?=(\d{3})+(?!\d))/g, ",");
    }

    // The room's book is the truth. Topics only add what the book leaves out: when an offer came, who closed it and why.
    function book(state) {
        var live = liveOf(state);
        if (!live)
            return [];
        var me = live.me;
        var byId = {};
        var known = {};
        var extra = {};
        list(live.deals).forEach(function (d) {
            if (d && d.id !== undefined && d.kind)
                known[d.id] = byId[d.id] = d;
        });
        list(state.topics || live.topics).forEach(function (t) {
            var b = t && t.body;
            if (!b || b.id === undefined || String(t.topic).indexOf("deals.") !== 0)
                return;
            var x = extra[b.id] || (extra[b.id] = {});
            if (b.kind && !known[b.id])
                byId[b.id] = b;
            if (t.topic === "deals.offer" || t.topic === "deals.offered" || t.topic === "deals.counter") {
                x.at = num(t.at) || null;
                x.revision = num(b.revision);
            }
            if (t.topic === "deals.decline")
                x.closer = "them";
            if (t.topic === "deals.applied") {
                x.outcome = { status: b.status, reason: b.reason, text: b.summary };
                if (!known[b.id] && byId[b.id] && b.status)
                    byId[b.id] = Object.assign({}, byId[b.id], { status: b.status });
            }
        });
        return Object.keys(byId).map(function (id) {
            var x = extra[id] || {};
            var d = byId[id];
            var outcome = d.outcome || (x.outcome && x.outcome.status === d.status ? x.outcome : null);
            return Object.assign({}, d, {
                terms: d.terms || {},
                at: x.revision === num(d.revision) ? x.at || null : null,
                closer: d.closed_by ? (d.closed_by === me ? "me" : "them") : x.closer || null,
                outcome: outcome
            });
        }).filter(function (d) {
            return d.from === me || d.to === me;
        }).sort(function (a, b) { return Number(b.id) - Number(a.id); });
    }

    function isOpen(deal) {
        return deal.status === "offered" || deal.status === "ready";
    }

    function mine(deal, me) {
        return deal.status === "offered" && deal.by !== me;
    }

    function otherOf(deal, me) {
        return deal.from === me ? deal.to : deal.from;
    }

    function ctxOf(state, opts) {
        var o = opts || {};
        var live = liveOf(state);
        return {
            me: live ? live.me : null,
            name: function (id) { return nameOf(state, id); },
            team: function (id) { return teamOf(state, id); },
            teamName: function (id) { return teamNameOf(state, id); },
            driver: function (staff) { return clean(o.driver && o.driver(staff)) || "The driver"; },
            money: function (v) { return (o.money && o.money(v)) || plainMoney(v); }
        };
    }

    function subject(deal, c) {
        var t = deal.terms;
        var to = c.teamName(deal.to);
        switch (deal.kind) {
        case "loan": return { title: c.driver(t.staff), sub: "On loan to " + to + " for " + plural(num(t.weeks), "race weekend", "race weekends") };
        case "reserve_loan": return { title: c.driver(t.staff), sub: "Races one weekend for " + to };
        case "swap": return { title: c.driver(t.give) + " for " + c.driver(t.get), sub: "The two drivers change teams" };
        case "design": return { title: designName(deal), sub: c.teamName(deal.from) + " gives " + to + " a copy" };
        case "engine_supply": return { title: c.teamName(deal.from) + " engines", sub: "For " + to + " in season " + num(t.season) };
        case "hire": return { title: c.driver(t.staff), sub: "Leaves for " + to };
        default: return { title: "Deal", sub: c.teamName(deal.from) + " and " + to };
        }
    }

    function designName(deal) {
        return clean(deal.design_name) || "Part design " + num(deal.terms.design);
    }

    // What one side puts on the table, in a few words.
    function gives(deal, id, c) {
        var t = deal.terms;
        var giver = id === deal.from;
        var pays = function (v, tail) { return num(v) ? c.money(num(v)) + (tail || "") : ""; };
        switch (deal.kind) {
        case "swap":
            var cash = pays(giver ? Math.max(0, num(t.cash)) : Math.max(0, -num(t.cash)));
            return c.driver(giver ? t.give : t.get) + (cash ? " and " + cash : "");
        case "design": return giver ? "A copy of " + designName(deal) : pays(t.fee) || "Nothing";
        case "engine_supply": return giver ? "Engines for season " + num(t.season) : pays(t.fee_per_race, " a race weekend") || "Nothing";
        case "hire": return giver ? c.driver(t.staff) : "A seat for good";
        case "loan": return giver ? c.driver(t.staff) : [pays(t.fee), num(t.wage_share) ? num(t.wage_share) + "% of the salary" : ""].filter(Boolean).join(" and ") || "Nothing";
        case "reserve_loan": return giver ? c.driver(t.staff) : (num(t.fee) ? pays(t.fee) + " and the salary" : "The salary");
        default: return "";
        }
    }

    function listNote(deal, c) {
        return (KINDS[deal.kind] || "Deal") + " with " + c.name(otherOf(deal, c.me)) +
            (deal.kind === "swap" ? "" : ", " + c.teamName(deal.from) + " to " + c.teamName(deal.to));
    }

    function term(key, label, value, note, edit) {
        return { key: key, label: label, value: value, note: note || null, edit: edit || null };
    }

    function moneyStep(v) {
        var n = Math.abs(num(v));
        return n >= 10000000 ? 1000000 : n >= 1000000 ? 250000 : 50000;
    }

    function lines(deal, c) {
        var t = deal.terms;
        var giver = c.teamName(deal.from);
        var taker = c.teamName(deal.to);
        var cost = function (key, label, note) {
            var free = !num(t[key]);
            return term(key, label, free ? "Nothing" : c.money(t[key]), free ? null : note, { min: 0, max: MONEY_MAX, money: true });
        };
        switch (deal.kind) {
        case "loan":
            return [
                term("weeks", "Race weekends", String(num(t.weeks)), "Then the driver goes back to " + giver, { min: 1, max: 60, step: 1 }),
                cost("fee", "Loan fee", taker + " pays " + giver + " once"),
                term("wage_share", "Salary", num(t.wage_share) + "%", taker + " pays this part, " + giver + " the rest", { min: 0, max: 100, step: 5 })
            ];
        case "reserve_loan":
            return [
                term("weeks", "Race weekends", "1", "Then the driver goes back to " + giver),
                cost("fee", "Loan fee", taker + " pays " + giver + " once"),
                term("wage_share", "Salary", "100%", taker + " pays it for the weekend")
            ];
        case "swap":
            var cash = num(t.cash);
            return [
                term("cash", "Money on top", cash ? c.money(Math.abs(cash)) : "Nothing",
                    cash ? (cash > 0 ? giver : taker) + " pays " + (cash > 0 ? taker : giver) : null, { min: -MONEY_MAX, max: MONEY_MAX, money: true }),
                term("effective_season", "Starts", t.effective_season ? "Season " + t.effective_season : "Next day", null)
            ];
        case "design":
            return [
                term("design", "Design", designName(deal), giver + " keeps its own"),
                cost("fee", "Price", taker + " pays " + giver + " once")
            ];
        case "engine_supply":
            return [
                term("season", "Season", String(num(t.season)), "Ends with the season"),
                cost("fee_per_race", "Price", taker + " pays after every race weekend")
            ];
        case "hire":
            return [
                term("stay", "Move", "For good", "The driver does not come back"),
                term("salary", "Salary a season", c.money(num(t.salary)), taker + " pays it", { min: 0, max: MONEY_MAX, money: true })
            ];
        default:
            return [];
        }
    }

    function nudge(deal, terms, key, dir) {
        var line = lines(Object.assign({}, deal, { terms: terms }), ctxOf(null)).filter(function (l) { return l.key === key; })[0];
        if (!line || !line.edit)
            return terms;
        var step = line.edit.money ? moneyStep(terms[key]) : line.edit.step;
        var next = {};
        next[key] = Math.max(line.edit.min, Math.min(line.edit.max, num(terms[key]) + (dir < 0 ? -step : step)));
        return Object.assign({}, terms, next);
    }

    function canEdit(deal) {
        return lines(deal, ctxOf(null)).some(function (l) { return !!l.edit; });
    }

    function sameTerms(a, b) {
        var keys = Object.keys(Object.assign({}, a, b));
        return keys.every(function (k) { return (a[k] || 0) === (b[k] || 0); });
    }

    function timeLeft(deal, now) {
        if (deal.status !== "offered")
            return null;
        var end = num(deal.expires_at) ? deal.expires_at * 1000 : deal.at ? deal.at + TTL_MS : null;
        if (end === null)
            return { text: "An offer stays open for 3 days", part: null };
        var ms = end - now;
        if (ms <= 0)
            return { text: "Time is up. The offer ends when the day moves on", part: 0 };
        var hours = Math.floor(ms / 3600000);
        var text = hours >= 48 ? Math.floor(hours / 24) + " days left to answer"
            : hours >= 1 ? plural(hours, "hour", "hours") + " left to answer" : "Less than an hour left to answer";
        return { text: text, part: Math.min(1, ms / TTL_MS) };
    }

    function reasonText(outcome) {
        var o = outcome || {};
        if (Object.prototype.hasOwnProperty.call(REASONS, o.reason))
            return REASONS[o.reason];
        var text = clean(o.text);
        if (!text)
            return "The game could not make this deal.";
        text = text.charAt(0).toUpperCase() + text.slice(1);
        return /[.!?]$/.test(text) ? text : text + ".";
    }

    function startText(deal) {
        var season = deal.kind === "engine_supply" ? deal.terms.season : deal.kind === "swap" ? deal.terms.effective_season : null;
        return season ? "The room makes the change when the day moves on in season " + season + "." : "The room makes the change when the day moves on.";
    }

    function phase(deal, c, pending) {
        var other = c.name(otherOf(deal, c.me));
        if (deal.status === "offered" && pending) {
            var word = { accept: "Sending your yes", decline: "Sending your no", withdraw: "Taking it back", counter: "Sending your terms" }[pending.answer];
            return { key: "sending", word: word, tone: "waiting",
                line: pending.late ? "The room has it but hasn't confirmed it yet. You can send it again." : "Waiting for the room to confirm it." };
        }
        switch (deal.status) {
        case "offered":
            return mine(deal, c.me)
                ? { key: "yours", short: "Your answer", word: other + " is waiting for your answer", tone: "text", line: num(deal.revision) ? "They changed the terms." : null }
                : { key: "theirs", word: "Waiting for " + other, tone: "waiting", line: "They have your offer." };
        case "ready":
            return { key: "accepted", word: "Accepted", tone: "ready", line: "Both managers said yes. " + startText(deal) };
        case "applied":
            return { key: "done", word: "Deal done", tone: "ready", line: doneText(deal, c) };
        case "declined":
            if (!deal.closer)
                return { key: "declined", word: "Declined", tone: "lost", line: "The offer was turned down or taken back. Nothing changed." };
            var closerIsMaker = (deal.closer === "me") === (deal.by === c.me);
            var who = deal.closer === "me" ? "You" : other;
            return closerIsMaker
                ? { key: "withdrawn", word: "Taken back", tone: "idle", line: who + " took the offer back. Nothing changed." }
                : { key: "declined", word: "Declined", tone: "lost", line: who + " said no. Nothing changed." };
        case "expired":
            return { key: "expired", word: "Expired", tone: "idle", line: "Nobody answered in 3 days. Nothing changed." };
        case "refused":
            return { key: "impossible", word: "No longer possible", tone: "warning", line: reasonText(deal.outcome) + " Nothing changed." };
        case "ended":
            return { key: "over", word: "Deal over", tone: "idle", line: overText(deal, c) };
        default:
            return { key: "unknown", word: "Waiting for the room", tone: "waiting", line: "The room is still working on it." };
        }
    }

    function doneText(deal, c) {
        switch (deal.kind) {
        case "loan": case "reserve_loan": case "hire": return c.driver(deal.terms.staff) + " now drives for " + c.teamName(deal.to) + ".";
        case "swap": return "Both drivers are with their new teams.";
        case "design": return c.teamName(deal.to) + " has the design.";
        case "engine_supply": return c.teamName(deal.to) + " runs the new engines.";
        default: return "The change is in the game.";
        }
    }

    function overText(deal, c) {
        if (deal.kind === "loan" || deal.kind === "reserve_loan")
            return c.driver(deal.terms.staff) + " is back at " + c.teamName(deal.from) + ".";
        return deal.kind === "engine_supply" ? "The supply ended with the season." : "It has run its time.";
    }

    function faces(deal) {
        var t = deal.terms;
        var out = {};
        out[deal.from] = deal.kind === "swap" ? t.give : num(t.staff) || null;
        out[deal.to] = deal.kind === "swap" ? t.get : null;
        return out;
    }

    function side(deal, id, c) {
        var staff = faces(deal)[id] || null;
        return { id: id, me: id === c.me, team: c.team(id), teamName: c.teamName(id), player: c.name(id),
            staff: staff, driver: staff ? c.driver(staff) : null, gives: gives(deal, id, c) };
    }

    function linkProblem(state) {
        var link = state && state.link && state.link.state;
        return link === "down" ? "The room is reconnecting." : link === "closed" ? "The room is closed." : null;
    }

    function view(deal, state, c, pending, now) {
        var p = phase(deal, c, pending);
        var waits = !pending || !!pending.late;
        return {
            id: deal.id, kind: KINDS[deal.kind] || "Deal", subject: subject(deal, c), lines: lines(deal, c), phase: p,
            left: side(deal, c.me, c), right: side(deal, otherOf(deal, c.me), c),
            time: pending ? null : timeLeft(deal, now), note: deal.status === "offered" ? clean(deal.note) : "",
            closed: !isOpen(deal), result: p.key !== "yours" && p.key !== "theirs" && p.key !== "sending",
            can: {
                accept: deal.status === "offered" && deal.by !== c.me && waits,
                decline: deal.status === "offered" && deal.by !== c.me && waits,
                counter: deal.status === "offered" && deal.by !== c.me && waits && canEdit(deal),
                withdraw: deal.status === "offered" && deal.by === c.me && waits
            },
            why: linkProblem(state)
        };
    }

    function pendingGone(pending, deal) {
        return !deal || deal.status !== "offered" || num(deal.revision) !== pending.revision;
    }

    // What the hub's line says: an offer to answer first, then a result nobody has looked at, then what is still open.
    function headline(deals, me, news, c) {
        var asks = deals.filter(function (d) { return mine(d, me); });
        if (asks.length) {
            var d = asks[0];
            return { key: "ask-" + d.id + "-" + num(d.revision), id: asks.length > 1 ? null : d.id, team: c.team(otherOf(d, me)), tone: null,
                over: asks.length > 1 ? asks.length + " offers to answer" : c.name(otherOf(d, me)) + (num(d.revision) ? " has new terms" : " has an offer"),
                title: asks.length > 1 ? "Deals" : KINDS[d.kind] || "Deal", loud: true };
        }
        var fresh = deals.filter(function (x) { return news[x.id] && x.status !== "offered"; })[0];
        if (fresh) {
            var p = phase(fresh, c, null);
            return { key: "news-" + fresh.id + "-" + p.key, id: fresh.id, team: c.team(otherOf(fresh, me)), tone: p.tone,
                over: (KINDS[fresh.kind] || "Deal") + " with " + c.name(otherOf(fresh, me)), title: p.word, loud: true };
        }
        var open = deals.filter(isOpen);
        if (!open.length)
            return null;
        return { key: "open", id: open.length > 1 ? null : open[0].id, team: null, tone: null, over: "Deals",
            title: open.length + " open", loud: false };
    }

    // Deals whose standing changed since the last look, without the ones this player closed.
    function changes(before, deals) {
        var out = [];
        deals.forEach(function (d) {
            var was = before[d.id];
            if (was && was !== d.status && d.status !== "offered" && d.closer !== "me")
                out.push(d.id);
        });
        return out;
    }

    function standing(deals) {
        var out = {};
        deals.forEach(function (d) { out[d.id] = d.status; });
        return out;
    }

    function pick(state) {
        var live = liveOf(state);
        if (!live)
            return null;
        var room = state.room;
        return [live.me, live.deals, live.members, state.link && state.link.state, room.team_names, room.members, room.open_seats,
            list(state.topics || live.topics).filter(function (t) { return t && String(t.topic).indexOf("deals.") === 0; })];
    }

    var opener = null;

    function mount(std, store, act) {
        var h = std.h;
        var cls = Kit.cls;
        var mounted = true;
        var release = Kit.use ? Kit.use(std) : function () { };
        var game = {};
        var ui = { open: false, id: null, from: null, edit: null, ask: null, asking: false, page: 0, error: null };
        var pending = {};
        var closers = {};
        var sentAt = {};
        var news = {};
        var seen = null;
        var refs = {};
        var elements = [];
        var line = null;
        var table = null;
        var clock = null;
        var timers = [];

        function peekGame(name, path, key) {
            if (!std.game || typeof std.game.require !== "function")
                return;
            std.game.require(path).then(function (m) {
                if (!mounted)
                    return;
                game[name] = m && key ? m[key] || null : m || null;
                redraw();
            }, function () { game[name] = null; });
        }

        function driverName(staff) {
            var data = std.game && std.game.data;
            var name = data && staff ? data.get(["Staff", String(staff)], "fullName", "") : "";
            return typeof name === "string" ? name : "";
        }

        function money(value) {
            if (!game.format || !game.words)
                return null;
            var text = game.words.translate(game.format.currency(Math.abs(Math.round(value))));
            return text && text.charAt(0) !== "[" ? text : null;
        }

        function ctx() {
            return ctxOf(store.get(), { driver: driverName, money: money });
        }

        function deals() {
            return book(store.get()).map(function (d) {
                var more = {};
                if (!d.closer && closers[d.id])
                    more.closer = closers[d.id];
                if (!d.at && sentAt[d.id] && sentAt[d.id].revision === num(d.revision))
                    more.at = sentAt[d.id].at;
                return Object.assign(d, more);
            });
        }

        function find(id) {
            return deals().filter(function (d) { return String(d.id) === String(id); })[0] || null;
        }

        // A ref that plays its entrance once per key, however often the screen is drawn again.
        function once(key, kind, opts) {
            if (!refs[key])
                refs[key] = function (el) {
                    if (!el || refs[key].el === el)
                        return;
                    refs[key].el = el;
                    elements.push(el);
                    Motion.enter(el, kind, opts);
                };
            return refs[key];
        }

        function still() {
            elements.forEach(function (el) { Motion.stop(el); });
            elements = [];
            refs = {};
        }

        function later(ms, fn) {
            var t = std.after(ms, function () {
                timers = timers.filter(function (x) { return x !== t; });
                if (mounted)
                    fn();
            });
            timers.push(t);
        }

        function send(answer, deal, terms) {
            var revision = num(deal.revision);
            var mark = { answer: answer, revision: revision, late: false };
            pending[deal.id] = mark;
            if (answer === "decline" || answer === "withdraw")
                closers[deal.id] = "me";
            ui.error = null;
            ui.edit = null;
            redraw();
            var body = { id: deal.id };
            if (terms)
                body.terms = terms;
            var topic = "deals." + (answer === "withdraw" ? "decline" : answer);
            var fail = function (reason) {
                if (!mounted || pending[deal.id] !== mark)
                    return;
                delete pending[deal.id];
                delete closers[deal.id];
                ui.error = { id: deal.id, text: clean(reason) || "The room refused it." };
                redraw();
            };
            var asked;
            try {
                asked = Promise.resolve(act.topic({ topic: topic, body: body }));
            }
            catch (e) {
                asked = Promise.reject(e);
            }
            asked.then(function (r) {
                if (!mounted)
                    return;
                if (!r || !r.ok) {
                    fail(r && r.reason);
                    return;
                }
                if (answer === "counter")
                    sentAt[deal.id] = { at: Date.now(), revision: revision + 1 };
                update();
                later(LATE_MS, function () {
                    if (pending[deal.id] !== mark)
                        return;
                    mark.late = true;
                    redraw();
                });
            }, function (e) { fail(e && e.message); });
        }

        function ask(answer, deal) {
            ui.ask = { answer: answer, id: deal.id, revision: num(deal.revision), kind: KINDS[deal.kind] || "Deal", terms: ui.edit };
            ui.asking = true;
            redraw();
        }

        function confirm() {
            var a = ui.ask;
            if (!ui.asking || !a)
                return;
            ui.asking = false;
            var deal = find(a.id);
            if (!deal || pendingGone(a, deal))
                redraw();
            else
                send(a.answer, deal, a.answer === "counter" ? a.terms : null);
        }

        function cancel() {
            ui.asking = false;
            redraw();
        }

        function show(id, from) {
            still();
            ui.open = true;
            ui.id = id === undefined ? null : id;
            ui.from = from || null;
            ui.edit = null;
            ui.error = null;
            ui.page = 0;
            if (ui.id !== null)
                delete news[ui.id];
            if (!table)
                table = std.ui.mount("hub", Table, {}, { live: false });
            if (!clock)
                clock = std.every(CLOCK_MS, redrawTable);
            redraw();
        }

        function hide() {
            if (!ui.open)
                return;
            ui.open = false;
            ui.asking = false;
            ui.ask = null;
            ui.edit = null;
            still();
            if (clock)
                clock.remove();
            clock = null;
            var t = table;
            table = null;
            if (t)
                t.remove();
            redraw();
        }

        function back() {
            if (ui.edit) {
                ui.edit = null;
                redraw();
            }
            else if (ui.id !== null && ui.from === "list")
                show(null);
            else
                hide();
        }

        function onInput(e) {
            if (!e || !e.button || !e.button.isPressed() || !game.inputs || e.inputName !== game.inputs.Cancel)
                return false;
            back();
            return true;
        }

        function onPage() {
            return typeof document === "undefined" || !!document.querySelector(".mp-deals-root");
        }

        // The page can be redrawn into the game's layer (it is back at once), the layer can fail to draw (then it is
        // drawn without one), or the hub is gone (then the table closes).
        function rootRef(el) {
            if (el || !ui.open || !mounted)
                return;
            later(0, function () {
                if (!ui.open || onPage())
                    return;
                game.ModalLayer = null;
                redrawTable();
                later(100, function () { if (ui.open && !onPage()) hide(); });
            });
        }

        function redrawTable() {
            if (table)
                table.update({ n: Date.now() });
        }

        function redraw() {
            if (!mounted)
                return;
            redrawTable();
            var waiting = function (d) { return !pending[d.id] || pending[d.id].late; };
            var head = ui.open ? null : headline(deals().filter(waiting), ctx().me, news, ctx());
            if (head && !line)
                line = std.ui.mount("hub.bottom-right", Line, { head: head }, { live: false });
            else if (head)
                line.update({ head: head });
            else if (line) {
                line.remove();
                line = null;
            }
        }

        function update() {
            var now = deals();
            Object.keys(pending).forEach(function (id) {
                if (pendingGone(pending[id], find(id)))
                    delete pending[id];
            });
            if (seen)
                changes(seen, now).forEach(function (id) {
                    if (!ui.open || String(ui.id) !== String(id))
                        news[id] = true;
                });
            seen = standing(now);
            if (ui.asking && (!find(ui.ask.id) || pendingGone(ui.ask, find(ui.ask.id))))
                ui.asking = false;
            if (ui.edit && (!find(ui.id) || !mine(find(ui.id), ctx().me)))
                ui.edit = null;
            redraw();
        }

        function Line(props) {
            var head = props.head;
            if (!head)
                return null;
            return h("div", { key: head.key, className: cls("mp-deals-line", !head.loud && "mp-deals-line-quiet"),
                ref: once("line-" + head.key, head.loud ? "right" : "fade"), onClick: function () { show(head.id); } },
                head.loud ? h("div", { className: "mp-deals-line-edge", style: { backgroundColor: Kit.teamVar(head.team) } }) : null,
                h("div", { className: "mp-deals-line-over" }, head.over),
                h("div", { className: cls("mp-deals-line-title", head.tone && "mp-tone-" + head.tone) }, head.title));
        }

        function Side(props) {
            var s = props.side;
            var Face = s.staff ? game.CharacterImage : null;
            return h("div", { className: cls("mp-deals-side", props.right && "mp-deals-side-right"),
                ref: once("side-" + props.deal + (props.right ? "-r" : "-l"), props.right ? "right" : "left") },
                h("div", { className: "mp-deals-colour", style: { backgroundColor: Kit.teamVar(s.team) } }),
                Face ? h("div", { className: "mp-deals-face" }, h(Face, { key: "face-" + s.staff, staffId: s.staff, rootClassName: "mp-deals-photo", showAnimation: false }))
                    : h("div", { className: "mp-deals-logo" }, h(Kit.TeamMark, { team: s.team, size: "xl", onTeam: true })),
                h("div", { className: "mp-deals-shade" }),
                h("div", { className: "mp-deals-who" },
                    h(Kit.Title, { size: "l" }, s.teamName),
                    h("div", { className: "mp-deals-player" }, h(Kit.PlayerName, { name: s.player, me: s.me, size: "s" })),
                    s.gives ? h("div", { className: "mp-deals-gives" }, h("div", { className: "mp-deals-gives-word" }, "Gives"),
                        h("div", { className: "mp-deals-gives-what" }, s.gives)) : null));
        }

        function Term(props) {
            var t = props.term;
            var edit = props.edit && t.edit;
            var turn = function (dir) {
                return function () {
                    var deal = find(ui.id);
                    if (!deal || !ui.edit)
                        return;
                    ui.edit = nudge(deal, ui.edit, t.key, dir);
                    redraw();
                };
            };
            return h("div", { className: "mp-deals-term", ref: once("term-" + props.deal + "-" + t.key, "rise", { order: props.order + 2 }) },
                h("div", { className: "mp-deals-term-words" },
                    h("div", { className: "mp-deals-term-label" }, t.label),
                    t.note ? h("div", { className: "mp-deals-term-note" }, t.note) : null),
                edit ? h(Kit.Button, { kind: "quiet", label: "Less", focus: true, onSelect: turn(-1) }) : null,
                h("div", { className: cls("mp-deals-term-value", edit && "mp-deals-term-edit", props.changed && "mp-tone-live") }, t.value),
                edit ? h(Kit.Button, { kind: "quiet", label: "More", focus: true, onSelect: turn(1) }) : null);
        }

        function Buttons(props) {
            var v = props.view;
            var deal = props.deal;
            var out = [];
            var add = function (key, label, kind, fn, first) {
                out.push(h("div", { key: key, className: "mp-deals-button" }, h(Kit.Button, {
                    size: "l", kind: kind, label: label, onSelect: fn, focus: true, defaultFocus: !!first, disabled: !!v.why && key !== "back"
                })));
            };
            if (ui.asking && !game.Dialog) {
                add("yes", "Confirm", "main", confirm, true);
                add("no", "Cancel", "quiet", cancel);
            }
            else if (ui.edit) {
                if (!sameTerms(ui.edit, deal.terms))
                    add("send", "Send these terms", "main", function () { ask("counter", deal); });
                add("back", "Keep their terms", "quiet", back);
            }
            else {
                if (v.can.accept)
                    add("accept", "Accept", "main", function () { ask("accept", deal); });
                if (v.can.counter)
                    add("counter", "Change the terms", "quiet", function () { ui.edit = Object.assign({}, deal.terms); redraw(); });
                if (v.can.decline)
                    add("decline", "Decline", "danger", function () { ask("decline", deal); });
                if (v.can.withdraw)
                    add("withdraw", "Take it back", "danger", function () { ask("withdraw", deal); });
                if (ui.from !== "list")
                    add("list", "All deals", "quiet", function () { show(null); });
                add("back", ui.from === "list" ? "Back" : "Close", "quiet", back);
            }
            return h("div", { className: "mp-deals-buttons" }, out);
        }

        var RESULT_MOTION = { accepted: "order-confirmed", done: "all-ready", declined: "order-refused", impossible: "order-refused" };

        function Deal() {
            var c = ctx();
            var deal = find(ui.id);
            if (!deal)
                return h("div", { className: "mp-deals mp-deals-empty" },
                    h(Kit.Title, { size: "xl", sub: "The room no longer has this deal." }, "Deal gone"),
                    h("div", { className: "mp-deals-buttons" }, h(Kit.Button, { size: "l", label: "All deals", focus: true, onSelect: function () { show(null); } })));
            var shown = ui.edit ? Object.assign({}, deal, { terms: ui.edit }) : deal;
            var v = view(shown, store.get(), c, pending[deal.id], Date.now());
            var error = ui.error && ui.error.id === deal.id ? ui.error.text : null;
            var stage = v.phase.key + "-" + num(deal.revision);
            var first = v.lines.filter(function (l) { return l.edit; }).length;
            return h("div", { className: "mp-deals" },
                h(Side, { key: "left", side: v.left, deal: v.id }),
                h("div", { key: "middle", className: "mp-deals-middle" },
                    h("div", { className: "mp-deals-head", ref: once("head-" + v.id, "drop") },
                        h(Kit.Title, { size: v.result ? "m" : "xl", over: v.kind + (ui.edit && first ? ", your terms" : ""), sub: v.subject.sub, align: "center" }, v.subject.title)),
                    v.result ? h("div", { key: "result-" + stage, className: "mp-deals-result",
                        ref: once("result-" + v.id + "-" + stage, RESULT_MOTION[v.phase.key] || "rise") },
                        h(Kit.Title, { size: v.phase.word.length > 12 ? "xl" : "hero", tone: v.phase.tone, align: "center", sub: v.phase.line }, v.phase.word)) : null,
                    h("div", { className: "mp-deals-terms" }, v.lines.map(function (t, i) {
                        return h(Term, { key: t.key, term: t, deal: v.id, order: i, edit: !!ui.edit,
                            changed: !!ui.edit && (ui.edit[t.key] || 0) !== (deal.terms[t.key] || 0) });
                    })),
                    v.note ? h("div", { className: "mp-deals-note" }, h(Kit.Text, { size: "l" }, c.name(deal.by) + ": " + v.note)) : null,
                    h("div", { className: "mp-deals-space" }),
                    v.result ? null : h("div", { key: "stage-" + stage, className: "mp-deals-stage", ref: once("stage-" + v.id + "-" + stage, "fade") },
                        ui.asking && !game.Dialog ? h(Kit.Title, { size: "m", align: "center" }, questionText(ui.ask).title)
                            : h(Kit.Title, { size: "m", tone: v.phase.tone, align: "center", sub: v.phase.line }, v.phase.word),
                        v.time ? h("div", { className: "mp-deals-time" },
                            h(Kit.Text, { size: "m" }, v.time.text),
                            v.time.part === null ? null : h(Kit.Rule, { strong: true, value: v.time.part, tone: v.time.part < 0.34 ? "warning" : "text" })) : null),
                    error || v.why ? h("div", { className: "mp-deals-error" }, h(Kit.Text, { size: "m", tone: "warning" }, error || v.why)) : null,
                    h(Buttons, { view: v, deal: deal })),
                h(Side, { key: "right", side: v.right, deal: v.id, right: true }));
        }

        function List() {
            var c = ctx();
            var all = deals();
            var open = all.filter(isOpen).sort(function (a, b) { return (mine(b, c.me) ? 1 : 0) - (mine(a, c.me) ? 1 : 0); });
            var past = all.filter(function (d) { return !isOpen(d); });
            var column = function (title, items, empty, key) {
                var pages = Math.max(1, Math.ceil(items.length / PER_PAGE));
                var page = Math.min(ui.page, pages - 1);
                return h("div", { key: key, className: "mp-deals-column" },
                    h("div", { className: "mp-deals-column-head" }, h(Kit.Title, { size: "m" }, title), h(Kit.Text, { size: "m", dim: true }, String(items.length))),
                    h(Kit.Rule, { strong: true, tone: "text" }),
                    items.length ? items.slice(page * PER_PAGE, (page + 1) * PER_PAGE).map(function (d, i) {
                        var p = phase(d, c, pending[d.id]);
                        var other = otherOf(d, c.me);
                        return h(Kit.Row, { key: "deal-" + d.id, size: "l", team: c.team(other), title: subject(d, c).title,
                            note: listNote(d, c), state: p.tone === "text" ? "live" : p.tone, stateText: p.short || p.word,
                            selected: mine(d, c.me), elRef: once("row-" + key + "-" + d.id, "rise", { order: i }),
                            onSelect: function () { show(d.id, "list"); } });
                    }) : h("div", { className: "mp-deals-none" }, h(Kit.Text, { size: "m", dim: true }, empty)));
            };
            var most = Math.ceil(Math.max(open.length, past.length) / PER_PAGE);
            var turn = function (dir) { return function () { ui.page += dir; redraw(); }; };
            return h("div", { className: "mp-deals mp-deals-list" },
                h("div", { ref: once("list-head", "drop") }, h(Kit.Title, { size: "xl", sub: "Between the players in this career" }, "Deals")),
                h("div", { className: "mp-deals-columns" },
                    column("Open", open, "No open deals.", "open"),
                    column("Past", past, "No past deals yet.", "past")),
                h("div", { className: "mp-deals-buttons mp-deals-buttons-left" },
                    ui.page > 0 ? h("div", { key: "newer", className: "mp-deals-button" }, h(Kit.Button, { size: "l", kind: "quiet", label: "Newer", focus: true, onSelect: turn(-1) })) : null,
                    ui.page < most - 1 ? h("div", { key: "older", className: "mp-deals-button" }, h(Kit.Button, { size: "l", kind: "quiet", label: "Older", focus: true, onSelect: turn(1) })) : null,
                    h("div", { key: "back", className: "mp-deals-button" }, h(Kit.Button, { size: "l", label: "Close", focus: true, defaultFocus: true, onSelect: hide }))));
        }

        function Question() {
            var a = ui.ask;
            if (!game.Dialog || !a)
                return null;
            var q = questionText(a);
            return h(game.Dialog.ModalHorizontalDialogBox, {
                key: "ask", showDialog: ui.asking, title: q.title, status: q.good ? DIALOG_GOOD : DIALOG_BAD,
                defaultButtons: game.Dialog.DefaultDialogButtons.ConfirmCancel, onDefaultOK: confirm, onDefaultCancel: cancel,
                onCloseAnimationFinished: function () { if (!ui.asking) { ui.ask = null; redraw(); } }
            }, h(Kit.Text, { size: "l" }, q.text));
        }

        function Table() {
            if (!ui.open)
                return null;
            var page = h("div", { key: "page", className: "mp-deals-root", ref: rootRef }, ui.id === null ? h(List, null) : h(Deal, null));
            var Focus = game.FDiv;
            var body = Focus ? h(Focus, { focusModulePriority: MODAL_FOCUS, handleInput: onInput, rootClassName: "mp-deals-focus" }, page) : page;
            return h("div", { className: "mp-deals-holder" },
                game.ModalLayer ? h(game.ModalLayer, { key: "layer", modal: true }, body) : body,
                h(Question, null));
        }

        if (std.wayOut)
            std.wayOut(function () { return ui.open && !(game.FDiv && game.inputs); }, back);
        peekGame("ModalLayer", "common/components/ModalLayer", "ModalLayer");
        peekGame("FDiv", "common/components/FDiv", "FDiv");
        peekGame("inputs", "common/core/InputTypes", "InputName");
        peekGame("CharacterImage", "project/components/CharacterImage", "CharacterImage");
        peekGame("Dialog", "project/modules/DialogsModule/components/HorizontalDialogBox");
        peekGame("format", "common/util/LocalisationUtil");
        peekGame("words", "common/core/Localisation");
        if (Kit.ready)
            Kit.ready().then(function () { redraw(); });

        var unwatch = store.watch(pick, update);
        var open = function (id) { if (mounted) show(id === undefined ? null : id); };
        opener = open;
        update();

        return function () {
            if (!mounted)
                return;
            unwatch();
            hide();
            mounted = false;
            if (opener === open)
                opener = null;
            timers.forEach(function (t) { t.remove(); });
            timers = [];
            if (line)
                line.remove();
            line = null;
            still();
            release();
        };
    }

    function questionText(a) {
        switch (a.answer) {
        case "accept": return { title: "Accept this deal?", good: true, text: "You can't take a yes back. The change comes when the day moves on." };
        case "counter": return { title: "Send your terms?", good: true, text: "The other manager then says yes or no to them." };
        case "withdraw": return { title: "Take the offer back?", good: false, text: "The other manager can't accept it any more." };
        default: return { title: "Decline this deal?", good: false, text: "The offer ends and nothing changes." };
        }
    }

    return {
        id: "deals",
        model: {
            KINDS: KINDS, REASONS: REASONS, TTL_MS: TTL_MS,
            book: book, ctxOf: ctxOf, subject: subject, lines: lines, nudge: nudge, sameTerms: sameTerms, timeLeft: timeLeft, gives: gives, listNote: listNote,
            phase: phase, reasonText: reasonText, view: view, pendingGone: pendingGone, headline: headline, changes: changes,
            standing: standing, questionText: questionText, plainMoney: plainMoney
        },
        // For the hub, the inbox and the room page: opens one deal, or the list without an id. False when no room is on.
        open: function (id) {
            if (!opener)
                return false;
            opener(id);
            return true;
        },
        mount: mount
    };
});
