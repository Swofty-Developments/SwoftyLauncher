// The race weekend up to the start of each session: who is ready, who is not, what happens next, and a shared start.
// One band on the game's overview and set-up screens, the texts of the game's own start button, and five start lights.
// Nothing here moves while a player waits: the band is drawn once for each change of the room.
define(["./kit", "./motion"], function (Kit, Motion) {
    "use strict";

    var LONG_MS = 60000;
    var SILENT_MS = 6000;
    var LIGHTS_MS = 1500;
    var LIGHTS_REDUCED_MS = 900;
    var PARTS_MIN = 3;
    var SHOWN = 6;
    var NAVIGATION = "project/utils/RaceWeekendNavigation";
    var SCREENS = "project/data/RaceWeekendScreens";
    var CONTINUE = "project/components/ContinueButton";
    var WEEKEND_VIEW = "RaceWeekend";
    // The room link explains these too: the band says them only when it is already up, and never opens for them.
    var LINKS = ["hostleft", "notlive", "skipped", "results", "paused", "before"];
    // While the band says one of these, the room link's line stays quiet.
    var EXPLAINS = LINKS.concat(["behind", "goingin"]);
    var RACE_NEEDS = ["race.read", "race.control", "race.puppet"];
    var OVERVIEW = ["SessionOverview", "SessionOverviewPostPractice", "SessionOverviewDriverGoals", "SessionOverviewPreRace"];
    var SETUP = ["PreSession"];
    var INSIDE = ["CarSetup", "PreSessionDriverSetup", "PreSessionCarStrategy", "StrategyViewSelection", "StrategyViewEditor",
        "Warehouse", "WarehouseAerodynamicPart", "WarehousePowerTrainPart", "WarehouseManufacture", "WarehouseNewDesign"];
    var CHOICE = ["SessionOptions"];
    var STAGES = {
        1: "Practice 1", 2: "Practice 2", 4: "Practice 3", 5: "Qualifying 1", 6: "Qualifying 2", 7: "Qualifying 3", 9: "the race",
        12: "the sprint", 14: "Sprint Qualifying 1", 15: "Sprint Qualifying 2", 16: "Sprint Qualifying 3"
    };
    var CODES = { P1: 1, P2: 2, P3: 4, Q1: 5, Q2: 6, Q3: 7, RACE: 9, SPRINT: 12, SQ1: 14, SQ2: 15, SQ3: 16 };
    var NEVER = /can't|are off in your game/;
    var ORDER = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10];

    function list(v) {
        return Array.isArray(v) ? v : [];
    }

    function has(all, one) {
        return list(all).indexOf(one) >= 0;
    }

    function cap(text) {
        var s = String(text || "");
        return s.charAt(0).toUpperCase() + s.slice(1);
    }

    function sentence(text) {
        var s = cap(String(text || "").trim());
        return !s || /[.!?]$/.test(s) ? s : s + ".";
    }

    function names(people) {
        var n = people.map(function (m) { return m.name || "A player"; });
        if (n.length > 3)
            return n.slice(0, 2).join(", ") + " and " + (n.length - 2) + " more";
        return n.length < 2 ? n.join("") : n.slice(0, -1).join(", ") + " and " + n[n.length - 1];
    }

    function verb(people, one, many) {
        return people.length === 1 ? one : many;
    }

    function stageOf(v) {
        if (typeof v === "number")
            return v;
        if (typeof v === "string")
            return CODES[v.trim().toUpperCase()] || Number(Object.keys(STAGES).filter(function (k) {
                return STAGES[k].replace("the ", "").toUpperCase() === v.trim().toUpperCase();
            })[0]) || null;
        if (v && typeof v === "object")
            return stageOf(v.session_type !== undefined ? v.session_type : v.stage);
        return null;
    }

    function stageName(stage) {
        return STAGES[stage] || "the session";
    }

    // Below 0: a comes before b in this weekend. null when either is not part of it.
    function compare(order, a, b) {
        var all = list(order).length ? order : ORDER;
        var i = all.indexOf(a);
        var j = all.indexOf(b);
        return i < 0 || j < 0 ? null : i - j;
    }

    // The sessions from `from` up to, but without, `to`.
    function between(order, from, to) {
        var all = list(order).length ? order : ORDER;
        var i = all.indexOf(from);
        var j = all.indexOf(to);
        return i < 0 || j <= i ? [] : all.slice(i, j).filter(function (s) { return !!STAGES[s]; });
    }

    // Whether this player's game is known to be unable to show live sessions. Unknown counts as able.
    function cannotRace(m) {
        var l = m && m.live;
        if (!l || typeof l !== "object")
            return false;
        if (list(l.missing).some(function (c) { return /^race\./.test(String(c)); }))
            return true;
        var caps = l.capabilities;
        if (!caps || typeof caps !== "object" || !Object.keys(caps).length)
            return false;
        return RACE_NEEDS.some(function (c) { return caps[c] !== "ok"; });
    }

    function screenKind(ctx) {
        if (ctx.view !== WEEKEND_VIEW || ctx.raceView)
            return null;
        return has(OVERVIEW, ctx.screen) ? "overview" : has(SETUP, ctx.screen) ? "setup" : has(INSIDE, ctx.screen) ? "inside"
            : has(CHOICE, ctx.screen) ? "choice" : null;
    }

    function read(state, ctx) {
        var live = (state && state.room && state.live) || null;
        if (!live)
            return null;
        var members = list(live.members);
        var me = members.filter(function (m) { return m.id === live.me; })[0];
        if (!me)
            return null;
        var host = members.filter(function (m) { return m.host; })[0] || null;
        var race = live.race || null;
        var gate = (race && race.gate) || null;
        var waited = gate ? members.filter(function (m) { return has(gate.waiting_for, m.id); }) : [];
        var others = members.filter(function (m) { return m.id !== me.id && m.connected && !m.spectator; });
        var hostStage = race ? stageOf(race.session) : null;
        var own = typeof ctx.stage === "number" && STAGES[ctx.stage] ? ctx.stage : null;
        var stage = own || (gate && stageOf(gate.session)) || null;
        var ahead = null;
        if (race && !gate && hostStage !== null && race.in_session !== false)
            ahead = stage === null ? 0 : compare(ctx.order, hostStage, stage);
        return {
            state: state, live: live, members: members, me: me, host: host, race: race, gate: gate, waited: waited, others: others,
            stage: stage, hostStage: hostStage, ahead: ahead, kept: !!ctx.kept, isHost: !!me.host, kind: screenKind(ctx), ctx: ctx,
            hostName: (host && host.name) || "The host"
        };
    }

    function partsOf(r, id) {
        return list(r.gate && r.gate.parts).filter(function (p) { return p.member === id; });
    }

    function iAmReady(r) {
        if (r.isHost)
            return !!r.gate || r.kept;
        return r.gate ? r.gate.ready === true && !has(r.gate.waiting_for, r.me.id) : r.kept;
    }

    function setupOf(r, id) {
        var s = r.race && r.race.setup;
        var one = s && typeof s === "object" ? s[id] : null;
        return one === "ready" || one === "working" ? one : null;
    }

    function stand(r, m) {
        var mine = m.id === r.me.id;
        if (m.spectator)
            return { tone: "idle", text: "Watching" };
        if (!mine && !m.connected)
            return { tone: "lost", text: "Away" };
        if (m.blocked)
            return { tone: "lost", text: "Can't play" };
        if (cannotRace(m))
            return { tone: "warning", text: "Can't play live" };
        if (r.gate) {
            if (partsOf(r, m.id).length)
                return { tone: "warning", text: "Needs parts" };
            var waits = mine ? !iAmReady(r) : has(r.gate.waiting_for, m.id);
            return waits ? { tone: "waiting", text: "Setting up" } : { tone: "ready", text: "Ready" };
        }
        if (m.host && !r.isHost && r.ahead !== null && r.ahead >= 0)
            return { tone: "live", text: "In " + stageName(r.hostStage) };
        if (mine)
            return iAmReady(r) ? { tone: "ready", text: "Ready" } : { tone: "waiting", text: "Setting up" };
        var known = setupOf(r, m.id);
        if (known)
            return known === "ready" ? { tone: "ready", text: "Ready" } : { tone: "waiting", text: "Setting up" };
        return m.host ? { tone: "waiting", text: "Not started yet" } : { tone: "idle", text: "" };
    }

    function players(r) {
        var weight = { warning: 0, waiting: 1, lost: 2, live: 3, ready: 4, idle: 5 };
        return r.members.map(function (m, i) {
            var s = stand(r, m);
            return { id: m.id, name: m.name || "A player", team: m.team, me: m.id === r.me.id, host: !!m.host, away: !m.connected && m.id !== r.me.id,
                tone: s.tone, text: s.text, at: i };
        }).sort(function (a, b) { return weight[a.tone] - weight[b.tone] || a.at - b.at; });
    }

    function partsLine(parts, whose) {
        var said = parts.slice(0, 2).map(function (p) {
            return String(p.part || "part").replace(/_/g, " ") + " on car " + (p.player_car || p.car);
        });
        var more = parts.length > 2 ? " and " + (parts.length - 2) + " more" : "";
        return whose + " set-up still needs: " + said.join(", ") + more + ".";
    }

    function toStart(r) {
        return r.kind === "overview" ? "Press the button at the top right to open your set-up. Start from there when your cars are set."
            : "Set your cars, then press the start button at the top right.";
    }

    function say(kind, tone, title, reason, next, extra) {
        return Object.assign({ kind: kind, tone: tone, title: title, reason: reason || "", next: next || "", help: "", actions: [], countdown: null,
            slim: false, people: true }, extra || {});
    }

    // The room link says these alone, and what the band knows is no longer true then.
    function linkOnly(state, ctx) {
        return ctx.silent || !!(state.link && state.link.state === "closed") || !!(state.live && typeof (list(state.live.members).filter(function (m) { return m.id === state.live.me; })[0] || {}).blocked === "string");
    }

    function notLive(r) {
        var words = String(r.live.not_live);
        var never = NEVER.test(words);
        if (never && r.race)
            return say("results", "warning", "This weekend isn't live for you", sentence(words), "You don't need to wait at the PC. The results open by themselves.",
                { help: "Ask " + r.hostName + " how far the weekend is. Everyone needs the Steam version 1.11.0 of the game to race the next one live." });
        if (/\bsimulate\b/i.test(words))
            return say("skipped", "live", r.hostName + " is further on", sentence(words), "");
        return say("notlive", "waiting", r.isHost ? "Your game isn't live yet" : "Waiting for " + r.hostName + "'s game", sentence(words),
            r.isHost ? "Close the game and press Play on the room page." : "You don't need to do anything. It goes on when " + r.hostName + "'s game is ready.",
            { help: r.isHost ? "" : "This takes long. Ask " + r.hostName + " to press Play on the room page." });
    }

    function pauseReason(r) {
        return (r.live.paused.name || "A player") + "'s game can't do something this room needs.";
    }

    function paused(r) {
        var p = r.live.paused;
        var mine = p.member === r.me.id;
        var who = p.name || "A player";
        return say("paused", "warning", mine ? "Waiting for your game" : "Waiting for " + who,
            mine ? "Your game can't do something this room needs." : pauseReason(r),
            mine ? "Close the game and press Play on the room page." : r.isHost ? "Go on without " + who + ", or wait until they are back."
                : "You don't need to do anything. " + (r.members.some(function (m) { return m.host && m.id === p.member; })
                    ? "It goes on when they are back." : r.hostName + " can go on without " + who + "."),
            { actions: [] });
    }

    function cannotLive(r, who) {
        var mine = who.some(function (m) { return m.id === r.me.id; });
        var them = who.filter(function (m) { return m.id !== r.me.id; });
        var reason = (mine ? "Your game" + (them.length ? " and " + names(them) + "'s" : "") : names(them) + "'s game") + " can't show live sessions.";
        return say("before", "warning", "The race weekend won't be live", reason,
            (r.isHost ? "Your" : r.hostName + "'s") + " game runs the weekend. Everyone else gets the results when it's over.",
            { help: "To race live, everyone needs the newest launcher and the Steam version 1.11.0 of the game.", helpNow: true });
    }

    function atGate(r) {
        var g = r.gate;
        var name = stageName(r.stage);
        var others = r.waited.filter(function (m) { return m.id !== r.me.id; });
        var mine = partsOf(r, r.me.id);
        if (r.me.spectator && r.waited.length)
            return say("watching", "waiting", "Waiting for " + (names(others) || r.hostName), cap(name) + " starts when everyone is ready.", "You're watching. You don't need to do anything.");
        if (!r.isHost && !iAmReady(r)) {
            if (r.kept && !mine.length)
                return say("unready", "waiting", "You're not ready", r.hostName + " is ready and waits for you.", "Tell the room when your cars are set.",
                    { actions: [{ id: "ready", label: "I'm ready" }] });
            return say("yourturn", "waiting", "Your turn", r.hostName + " is ready to start " + name + (others.length ? ". " + names(others) + " " + verb(others, "is", "are") + " still setting up." : " and waits for you."),
                mine.length ? partsLine(mine, "Your") + " Fit them, then press the start button at the top right." : toStart(r),
                { help: "You can also start with the set-up as it is." });
        }
        if (!r.waited.length)
            return say("starts", "ready", cap(name), "The session starts.", "");
        var asking = others.filter(function (m) { return partsOf(r, m.id).length; });
        var timed = others.filter(function (m) { return !partsOf(r, m.id).length; });
        var reason = [];
        asking.slice(0, 2).forEach(function (m) { reason.push(partsLine(partsOf(r, m.id), (m.name || "A player") + "'s")); });
        if (r.isHost && mine.length)
            reason.push(partsLine(mine, "Your"));
        if (!others.length)
            return say("ownparts", "warning", "Your car isn't ready", reason.join(" "), "Fit the parts. The session starts by itself after that.");
        var may = others.filter(function (m) { return has(g.can_start_without, m.id); });
        var held = asking.filter(function (m) { return !has(may.map(function (x) { return x.id; }), m.id); });
        var next = "You're ready. The session starts by itself when everyone is.";
        if (r.isHost && held.length)
            next += " You can start without " + names(held) + " " + PARTS_MIN + " minutes after their game asked for parts.";
        return say("gate", "waiting", "Waiting for " + (others.length > 2 ? others.length + " players" : names(others)), reason.join(" "), next, {
            countdown: !r.isHost || !timed.length ? null : asking.length ? names(timed) : "them",
            help: r.isHost ? "Ask " + names(others) + " what they need" + (may.length ? ", or start without them." : ".")
                : "Ask " + names(others) + " what they need. " + r.hostName + " can also start without them.",
            actions: r.isHost ? (may.length ? [{ id: "without", ids: may.map(function (m) { return m.id; }), label: "Start without " + names(may) }] : [])
                : [{ id: "unready", label: "I'm not ready yet", quiet: true }]
        });
    }

    function hostRuns(r) {
        var name = stageName(r.hostStage);
        if (r.me.spectator)
            return say("watching", "live", cap(name) + " is running", "It runs in " + r.hostName + "'s game.", "You're watching. You don't need to do anything.");
        if (r.ahead > 0) {
            var missed = between(r.ctx.order, r.stage, r.hostStage);
            return say("behind", "live", r.hostName + " is in " + name, "Your game is still at " + stageName(r.stage) + ". " +
                (missed.length ? r.hostName + " is past " + missed.map(stageName).join(", ") + ", played or skipped." : ""),
                "Simulate " + (missed.length > 1 ? "them" : stageName(r.stage)) + " in your game to catch up. You join " + r.hostName + " in " + name + ".",
                { help: "The results that count come from " + r.hostName + "'s game, so simulating costs you nothing." });
        }
        if (r.kept)
            return say("goingin", "live", "You're going into " + name, "The session already runs in " + r.hostName + "'s game.", "You don't need to do anything. You join where the session is now.",
                { help: "Still here? You can join the next session. Tell " + r.hostName + " you're stuck, so they start it together with you." });
        return say("running", "live", cap(name) + " is running", r.hostName + " started it without you.",
            r.kind === "overview" ? "Press the button at the top right, then start. You join where the session is now." : "Press the start button at the top right to join it now.");
    }

    function beforeStart(r) {
        var name = stageName(r.stage);
        if (r.me.spectator)
            return say("watching", "waiting", "Waiting for " + r.hostName, cap(name) + " hasn't started.", "You're watching. You don't need to do anything.");
        if (r.isHost)
            return say("open", "text", "You start " + name, "The session waits until " + names(r.others) + " " + verb(r.others, "is", "are") + " ready too.", toStart(r),
                { help: r.race && r.race.setup ? "" : "You see who is ready as soon as you press start." });
        if (r.kept)
            return say("forhost", "waiting", "Waiting for " + r.hostName, "You're ready. " + r.hostName + " hasn't started " + name + " yet.",
                "You don't need to do anything. The session starts by itself when everyone is ready.",
                { help: "This takes long. Ask " + r.hostName + " how far they are: only they can start the session." });
        return say("prepare", "text", "Set up for " + name, r.hostName + " hasn't started it yet.", toStart(r));
    }

    function slim(v) {
        v.slim = true;
        v.people = false;
        return v;
    }

    function choice(r) {
        if (r.isHost)
            return slim(say("choice", "text", "Manage or simulate?", "", "Manage it and everyone races it with you. Simulate it and it is skipped for everyone."));
        if (r.me.spectator)
            return null;
        return slim(say("choice", "text", "Choose to manage it", "", r.hostName + "'s game runs the session. If you simulate it, you miss it."));
    }

    function pick(r) {
        var never = r.members.filter(function (m) { return !m.spectator && (m.connected || m.id === r.me.id) && cannotRace(m); });
        if (r.kind === "inside") {
            if (!r.gate || r.isHost || iAmReady(r) || r.me.spectator || r.live.host_left || r.live.paused)
                return null;
            return slim(say("inside", "waiting", r.hostName + " waits for you", "", "Finish here, go back, then press the start button."));
        }
        if (r.live.host_left)
            return say("hostleft", "lost", r.hostName + " left", "Their game runs the weekend, so the room waits for them.", "You don't need to do anything. It goes on when they are back.",
                { help: "Ask " + r.hostName + " to press Play on the room page." });
        if (r.live.not_live && !(r.race && (r.gate || r.ahead > 0) && !NEVER.test(r.live.not_live)))
            return notLive(r);
        // A session start doesn't wait for the pause, so while one is open it is shown and the pause is only named.
        if (r.live.paused && (!r.gate || r.live.paused.member === r.me.id))
            return paused(r);
        if (!r.gate && !r.others.length)
            return null;
        if (r.kind === "choice")
            return never.length ? null : choice(r);
        if (r.gate) {
            var start = atGate(r);
            if (r.live.paused && start.kind !== "starts") {
                start.reason = (start.reason + " " + pauseReason(r)).trim();
                start.explains = true;
            }
            return start;
        }
        if (never.length)
            return cannotLive(r, never);
        if (!r.isHost && r.ahead !== null && r.ahead >= 0)
            return hostRuns(r);
        return beforeStart(r);
    }

    // What the band shows, or null. ctx: view, screen (the game's weekend screen), stage, order, kept (this game's start
    // press is held), silent (the launcher has not answered for a while), up (the band is on screen now).
    function view(state, ctx) {
        if (!state || !state.room || !screenKind(ctx) || linkOnly(state, ctx))
            return null;
        var r = read(state, ctx);
        var v = r && pick(r);
        if (!v || (!ctx.up && has(LINKS, v.kind)))
            return null;
        v.key = v.kind + ":" + (r && r.stage !== null ? r.stage : "");
        v.over = r && r.stage !== null ? cap(stageName(r.stage)) : "Multiplayer Career";
        v.players = r && v.people ? players(r) : [];
        var going = v.players.filter(function (p) { return p.tone === "ready" || p.tone === "waiting" || p.tone === "warning"; });
        v.ready = going.filter(function (p) { return p.tone === "ready"; }).length;
        v.fill = r && r.gate && going.length ? v.ready / going.length : null;
        return v;
    }

    // The words of the game's own start button, or null to leave them alone.
    function button(state, ctx) {
        var r = read(state, ctx);
        if (!r || r.kind !== "setup" || (r.live.not_live && !r.gate) || r.live.host_left || r.me.spectator || ctx.silent)
            return null;
        if (!r.gate && (!r.others.length || r.members.some(cannotRace)))
            return null;
        var others = r.waited.filter(function (m) { return m.id !== r.me.id; });
        if (r.gate && !r.waited.length)
            return null;
        if (iAmReady(r) && r.gate)
            return others.length ? { label: "Ready", subLabel: "Waiting for " + names(others) } : null;
        if (!r.isHost && r.ahead !== null && r.ahead > 0)
            return null;
        if (!r.isHost && r.ahead === 0)
            return r.kept ? { label: "Ready", subLabel: "Joining " + stageName(r.hostStage) } : { subLabel: "Join it now, it already runs" };
        if (r.kept)
            return r.isHost ? null : { label: "Ready", subLabel: "Waiting for " + r.hostName };
        if (r.gate)
            return { subLabel: r.hostName + " waits for you" };
        return { subLabel: "Then waits for " + (r.isHost ? names(r.others) : r.hostName) };
    }

    // What the start lights compare from one change to the next.
    function startMark(state) {
        var race = (state && state.room && state.live && state.live.race) || null;
        var gate = (race && race.gate) || null;
        return { gate: !!gate, clear: !!gate && !list(gate.waiting_for).length, stage: gate ? stageOf(gate.session) : null,
            session: race ? stageOf(race.session) : null, running: !!race && race.in_session !== false };
    }

    // The stage whose lights go on now, or null: the last player got ready, or the held session began.
    function lightsFor(before, now) {
        if (!before || !before.gate || before.clear)
            return null;
        if (now.gate)
            return now.clear ? now.stage || before.stage || 0 : null;
        return now.running && before.stage !== null && now.session === before.stage ? before.stage : null;
    }

    function pickState(state) {
        if (!state || !state.room)
            return null;
        var l = state.live;
        var race = l && l.race;
        var gate = race && race.gate;
        return {
            room: true, link: state.link || null, silent: /isn't answering/.test(String(state.error || "")),
            live: l ? {
                me: l.me, not_live: l.not_live || null, host_left: !!l.host_left, paused: l.paused || null,
                members: list(l.members).map(function (m) {
                    return { id: m.id, name: m.name, team: m.team, host: !!m.host, connected: m.connected !== false, spectator: !!m.spectator,
                        blocked: m.blocked || null, live: m.live ? { missing: m.live.missing, capabilities: m.live.capabilities } : null };
                }),
                race: race ? {
                    session: stageOf(race.session), in_session: race.in_session, setup: race.setup || null,
                    gate: gate ? { session: stageOf(gate.session), waiting_for: gate.waiting_for, parts: gate.parts, ready: gate.ready, can_start_without: gate.can_start_without } : null
                } : null
            } : null
        };
    }

    // Changes `label` and `subLabel` of the game's start button while `texts()` gives some. Removing it leaves the
    // button as it was; when another patch sits on top by then, ours stays in place and does nothing.
    function patchButton(module, texts) {
        var type = module && module._ContinueButton;
        var proto = type && type.prototype;
        if (!proto || typeof proto.render !== "function")
            return null;
        var original = proto.render;
        var on = true;
        var seen = [];
        var patched = function (props, state) {
            var next = props;
            if (on) {
                try {
                    if (seen.indexOf(this) < 0)
                        seen = seen.filter(function (b) { return !!b.base; }).concat([this]);
                    var t = texts();
                    if (t && props)
                        next = Object.assign({}, props, t);
                }
                catch (e) {
                    next = props;
                }
            }
            return original.call(this, next, state);
        };
        proto.render = patched;
        function redraw() {
            seen.forEach(function (b) {
                try {
                    if (b.base)
                        b.forceUpdate();
                }
                catch (e) { return; }
            });
        }
        return {
            redraw: redraw,
            remove: function () {
                on = false;
                if (proto.render === patched)
                    proto.render = original;
                redraw();
                seen = [];
            }
        };
    }

    var listeners = [];
    var bandFlag = {
        up: false,
        watch: function (fn) {
            listeners.push(fn);
            return function () { listeners = listeners.filter(function (f) { return f !== fn; }); };
        }
    };

    function explains(on) {
        if (bandFlag.up === on)
            return;
        bandFlag.up = on;
        listeners.slice().forEach(function (fn) {
            try {
                fn(on);
            }
            catch (e) { return; }
        });
    }

    function buildBand(std, api) {
        var h = Kit.h;

        class WaitingBand extends std.preact.Component {
            constructor(props) {
                super(props);
                var self = this;
                this.wasReady = {};
                this.head = null;
                this.rows = {};
                this.setHead = function (el) { self.head = el; };
                this.setRow = {};
            }

            rowRef(id) {
                var self = this;
                if (!this.setRow[id])
                    this.setRow[id] = function (el) { self.rows[id] = el; };
                return this.setRow[id];
            }

            remember() {
                var was = this.wasReady = {};
                this.props.view.players.forEach(function (p) { was[p.id] = p.tone === "ready"; });
            }

            componentDidMount() {
                Motion.enter(this.base, "rise");
                this.remember();
                explains(has(EXPLAINS, this.props.view.kind) || !!this.props.view.explains);
            }

            shouldComponentUpdate(next) {
                return next.view !== this.props.view || next.long !== this.props.long || next.busy !== this.props.busy || next.error !== this.props.error;
            }

            componentDidUpdate(before) {
                if (before.view.key !== this.props.view.key && this.head)
                    Motion.enter(this.head, "fade");
                var self = this;
                this.props.view.players.forEach(function (p) {
                    if (p.tone === "ready" && self.wasReady[p.id] === false && self.rows[p.id])
                        Motion.enter(self.rows[p.id], "ready");
                });
                this.remember();
                explains(has(EXPLAINS, this.props.view.kind) || !!this.props.view.explains);
            }

            componentWillUnmount() {
                var rows = this.rows;
                Object.keys(rows).forEach(function (id) { if (rows[id]) Motion.stop(rows[id]); });
                if (this.head)
                    Motion.stop(this.head);
                Motion.stop(this.base);
                api.clock(null);
                explains(false);
            }

            render(props) {
                try {
                    return this.draw(props);
                }
                catch (e) {
                    explains(false);
                    return null;
                }
            }

            draw(props) {
                var self = this;
                var v = props.view;
                var shown = v.players.slice(0, v.players.length > SHOWN ? SHOWN - 1 : SHOWN);
                var rest = v.players.length - shown.length;
                var help = v.help && (v.helpNow || props.long) ? v.help : "";
                return h("div", { className: Kit.cls("f1m-wait", v.slim && "f1m-wait-slim") },
                    h(Kit.Rule, v.fill === null ? { strong: true, tone: v.tone } : { strong: true, tone: "ready", value: v.fill }),
                    h("div", { className: "f1m-wait-content" },
                        h("div", { className: "f1m-wait-say", ref: this.setHead },
                            h(Kit.Title, { size: v.slim ? "m" : "l", over: v.slim ? null : v.over, tone: v.tone === "text" ? undefined : v.tone }, v.title),
                            h("div", { className: "f1m-wait-lines" },
                                v.reason ? h(Kit.Text, { size: "s", className: "f1m-wait-reason" }, v.reason) : null,
                                v.next ? h(Kit.Text, { size: v.slim ? "s" : "m" }, v.next) : null,
                                help ? h(Kit.Text, { size: "s", tone: "waiting" }, help) : null,
                                props.error ? h(Kit.Text, { size: "s", tone: "lost" }, props.error) : null)),
                        shown.length ? h("div", { className: "f1m-wait-people" }, shown.map(function (p) {
                            return h("div", { key: p.id, className: "f1m-wait-person", ref: self.rowRef(p.id) },
                                h(Kit.Row, { size: "s", team: p.team, dim: p.away, title: h("div", { className: "f1m-wait-name" },
                                    h(Kit.PlayerName, { name: p.name, size: "s", className: p.me ? "mp-name-me" : "" }),
                                    p.me || p.host ? h("div", { className: "f1m-wait-tail" }, p.me && p.host ? "(you, host)" : p.me ? "(you)" : "(host)") : null),
                                    state: p.tone, stateText: p.text || undefined }));
                        }),
                            rest > 0 ? h("div", { key: "rest", className: "f1m-wait-person f1m-wait-rest" }, h(Kit.Text, { size: "s", dim: true }, "and " + rest + " more")) : null) : null,
                        v.actions.length || v.countdown ? h("div", { className: "f1m-wait-do" },
                            v.countdown ? h("div", { className: "f1m-wait-clock", ref: api.clock }) : null,
                            v.actions.map(function (a) {
                                return h(Kit.Button, { key: a.id, label: a.label, kind: a.quiet ? "quiet" : "main", disabled: props.busy, onSelect: function () { api.press(a); } });
                            })) : null));
            }
        }

        return WaitingBand;
    }

    function buildLights(std) {
        var h = Kit.h;

        return class StartLights extends std.preact.Component {
            componentDidMount() {
                Motion.enter(this.base, "fade", { sound: false });
                if (Motion.sound)
                    Motion.sound("all-ready");
            }

            componentWillUnmount() {
                Motion.stop(this.base);
            }

            render(props) {
                return h("div", { className: Kit.cls("f1m-lights", props.still && "f1m-lights-still") },
                    h("div", { className: "f1m-lights-row" }, [1, 2, 3, 4, 5].map(function (n) {
                        return h("div", { key: n, className: "f1m-lights-one" }, h("div", { className: "f1m-lights-lit f1m-lights-" + n }));
                    })),
                    h("div", { className: "f1m-lights-words" }, h(Kit.Title, { size: "hero", align: "center" }, cap(stageName(props.stage)))));
            }
        };
    }

    function mount(std, store, act) {
        var gone = false;
        var handles = [];
        var band = null;
        var shown = "";
        var lights = null;
        var lightsTimer = null;
        var waitKey = null;
        var longTimer = null;
        var long = false;
        var silentTimer = null;
        var silent = false;
        var clockEl = null;
        var clockTimer = null;
        var countdown = null;
        var busy = false;
        var error = null;
        var patch = null;
        var words = null;
        var picked = null;
        var mark = null;
        var nav = null;
        var navScreen = null;
        var weekend = std.screen.view === WEEKEND_VIEW;
        if (!weekend)
            return function () { };
        var releaseKit = typeof Kit.use === "function" ? Kit.use(std) : null;
        var data = weekend && std.game && std.game.data ? std.game.data : null;
        var stage = data ? data.get(["Weekend"], "currentStage", null) : null;
        var order = data ? data.get(["Weekend"], "weekendStageOrder", null) : null;
        var Band = buildBand(std, { clock: setClock, press: press });
        var Lights = buildLights(std);

        function context() {
            return { view: std.screen.view, screen: navScreen || std.screen.weekend, raceView: std.screen.current === "weekend", stage: stage, order: order, kept: !!(std.gate && std.gate.kept), silent: silent, up: !!band };
        }

        function tick() {
            clearTimeout(clockTimer);
            clockTimer = null;
            if (gone || !clockEl || !countdown)
                return;
            var left = typeof store.gateLeft === "function" ? store.gateLeft() : gateLeft(store.get());
            clockEl.textContent = left ? "Starts without " + countdown + " in " + left + " s" : "";
            if (left)
                clockTimer = setTimeout(tick, 1000);
        }

        function setClock(el) {
            clockEl = el;
            tick();
        }

        function redrawButton() {
            var next = weekend ? button(picked, context()) : null;
            var text = JSON.stringify(next);
            if (text === JSON.stringify(words))
                return;
            words = next;
            if (patch)
                patch.redraw();
        }

        function draw() {
            if (gone)
                return;
            var v = lights ? null : view(picked, context());
            var key = v ? v.key : null;
            if (key !== waitKey) {
                waitKey = key;
                long = false;
                error = null;
                clearTimeout(longTimer);
                longTimer = v && v.help && !v.helpNow ? setTimeout(function () { long = true; draw(); }, LONG_MS) : null;
            }
            redrawButton();
            var text = v ? JSON.stringify([v, long, busy, error]) : "";
            if (text === shown)
                return;
            shown = text;
            countdown = v ? v.countdown : null;
            if (!v) {
                if (band)
                    band.remove();
                band = null;
                explains(false);
                return;
            }
            var props = { view: v, long: long, busy: busy, error: error };
            if (band)
                band.update(props);
            else
                band = std.ui.mount("raceweekend", Band, props, { live: false });
            tick();
        }

        function press(a) {
            if (busy)
                return;
            busy = true;
            error = null;
            draw();
            var sent = a.id === "without" ? act.advance({ without: a.ids }) : act.ready({ ready: a.id === "ready" });
            Promise.resolve(sent).then(function (r) {
                busy = false;
                error = r && r.ok === false ? sentence(r.reason || "The room didn't take it") : null;
                draw();
            }, function () {
                busy = false;
                error = "The room didn't take it. Try again.";
                draw();
            });
        }

        function lightsOut() {
            clearTimeout(lightsTimer);
            lightsTimer = null;
            if (typeof window !== "undefined" && window.removeEventListener) {
                window.removeEventListener("keydown", lightsOut, true);
                window.removeEventListener("mousedown", lightsOut, true);
            }
            if (!lights)
                return;
            lights.remove();
            lights = null;
            draw();
        }

        function lightsOn(of) {
            lightsOut();
            var still = Motion.reduced();
            lights = std.ui.mount("raceweekend", Lights, { stage: of, still: still }, { live: false });
            lightsTimer = setTimeout(lightsOut, still ? LIGHTS_REDUCED_MS : LIGHTS_MS);
            if (typeof window !== "undefined" && window.addEventListener) {
                window.addEventListener("keydown", lightsOut, true);
                window.addEventListener("mousedown", lightsOut, true);
            }
        }

        function take(next) {
            if (gone)
                return;
            picked = next;
            var isSilent = !!(next && next.silent);
            if (!isSilent) {
                clearTimeout(silentTimer);
                silentTimer = null;
                silent = false;
            }
            else if (!silent && silentTimer === null)
                silentTimer = setTimeout(function () { silentTimer = null; silent = true; draw(); }, SILENT_MS);
            if (weekend) {
                var now = startMark(next);
                var of = lightsFor(mark, now);
                mark = now;
                if (of !== null)
                    lightsOn(of);
                else if (now.gate && !now.clear)
                    lightsOut();
            }
            draw();
        }

        function onNavigate(request) {
            navScreen = (request && nav.names[request.screenID]) || null;
            draw();
        }

        handles.push(std.events.on("screen", function () { navScreen = null; draw(); }));
        if (weekend && std.gate && std.gate.onStartPressed)
            handles.push(std.gate.onStartPressed(draw));
        if (data)
            handles.push(data.watch(["Weekend"], "currentStage", function (value) {
                stage = typeof value === "number" ? value : null;
                order = data.get(["Weekend"], "weekendStageOrder", null) || order;
                draw();
            }));
        if (weekend && std.game && std.game.require)
            std.game.require(CONTINUE).then(function (m) {
                if (gone)
                    return;
                patch = patchButton(m, function () { return (navScreen || std.screen.weekend) === "PreSession" ? words : null; });
                if (patch)
                    patch.redraw();
            }, function () { return null; });
        if (weekend && std.game && std.game.require)
            Promise.all([std.game.require(NAVIGATION), std.game.require(SCREENS)]).then(function (m) {
                var change = m[0] && m[0].onChange;
                if (gone || !change || !change.add || !m[1] || !m[1].ScreenID)
                    return;
                nav = { change: change, names: m[1].ScreenID };
                change.add(onNavigate);
            }, function () { return null; });
        var unwatch = store.watch(pickState, take);
        take(pickState(store.get()));

        return function () {
            if (gone)
                return;
            gone = true;
            unwatch();
            clearTimeout(longTimer);
            clearTimeout(silentTimer);
            clearTimeout(clockTimer);
            lightsOut();
            handles.forEach(function (x) { if (x && x.remove) x.remove(); });
            if (nav)
                nav.change.remove(onNavigate);
            if (patch)
                patch.remove();
            if (band)
                band.remove();
            explains(false);
            band = null;
            if (releaseKit)
                releaseKit();
        };
    }

    function gateLeft(state) {
        var g = state && state.live && state.live.race && state.live.race.gate;
        return g && typeof g.wait_until_ms === "number" ? Math.max(0, Math.round((g.wait_until_ms - Date.now()) / 1000)) : null;
    }

    return {
        id: "waiting",
        model: {
            view: view, button: button, pickState: pickState, stageOf: stageOf, stageName: stageName, compare: compare, between: between,
            cannotRace: cannotRace, names: names, startMark: startMark, lightsFor: lightsFor, patchButton: patchButton
        },
        band: bandFlag,
        mount: mount
    };
});
