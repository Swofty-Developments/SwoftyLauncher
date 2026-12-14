define(["./racecontrol"], function (RC) {
    "use strict";

    var POLL_MS = 2000;
    var NOTICE_MS = 8000;
    var REDRAW_MS = 500;
    var PLUGIN = "swofty.mp";
    var RATES = [1, 2, 4, 8, 16];
    var PARTS_WAIT_S = 180;
    var client = null;
    var Page = null;

    function ago(at) {
        if (!at)
            return "";
        var s = Math.max(0, Math.round(Date.now() / 1000 - at));
        if (s < 60)
            return "just now";
        if (s < 3600)
            return Math.round(s / 60) + " min ago";
        return Math.round(s / 3600) + " h ago";
    }

    function seconds(at) {
        var n = Number(at);
        if (!n)
            return Math.round(Date.now() / 1000);
        return n > 1e11 ? Math.round(n / 1000) : n;
    }

    function teamName(room, id) {
        if (id === null || id === undefined)
            return "no team yet";
        var names = room.team_names || {};
        return names[id] || "Team " + id;
    }

    function loadRow(room) {
        if (room.team === null || room.team === undefined)
            return "the newest row";
        return "the newest " + teamName(room, room.team) + " row";
    }

    function slotName(room) {
        var slot = room.slot || "";
        var parts = slot.split(/[\\/]/);
        return parts[parts.length - 1] || "its slot";
    }

    function linkText(link) {
        if (!link)
            return "";
        switch (link.state) {
            case "live": return "Connected to the room";
            case "connecting": return "Connecting to the room...";
            case "down": return "Reconnecting to the room: " + link.why;
            case "closed": return "The room is gone: " + link.why + ". Open or join it again in the launcher.";
            default: return "";
        }
    }

    function names(list) {
        if (list.length <= 2)
            return list.join(" and ");
        return list.slice(0, -1).join(", ") + " and " + list[list.length - 1];
    }

    function atMenu(std) {
        return !!(std.screen && std.screen.is && std.screen.is("mainmenu"));
    }

    var SLOT = /^[A-Za-z0-9_-]{1,32}$/;
    var MENU_SETTLE_MS = 1500;
    var HUB_WAIT_MS = 120000;
    var CREATED_WAIT_MS = 180000;
    var FETCH_TRIES = 5;

    function bridgeCall(bridge, method, path, body) {
        return new Promise(function (resolve, reject) {
            var xhr = new XMLHttpRequest();
            xhr.open(method, bridge + path, true);
            xhr.timeout = 10000;
            xhr.onload = function () {
                var doc = null;
                try {
                    doc = JSON.parse(xhr.responseText);
                } catch (e) {
                    doc = null;
                }
                if (xhr.status >= 200 && xhr.status < 300 && doc)
                    resolve(doc);
                else
                    reject(new Error((doc && doc.error) || "The launcher answered " + xhr.status + "."));
            };
            xhr.onerror = function () { reject(new Error("The launcher isn't answering.")); };
            xhr.ontimeout = xhr.onerror;
            xhr.send(method === "POST" ? JSON.stringify(body || {}) : null);
        });
    }

    var DIFFICULTY = ["veryEasy", "easy", "medium", "hard", "veryHard"];

    function difficulty(n) {
        var d = DIFFICULTY[Number(n)];
        return d === undefined ? undefined : d;
    }

    function seasonsApi(std) {
        var career = std.career;
        if (!career || typeof career.newCareer !== "function" || typeof career.loadGame !== "function")
            return null;
        return {
            newCareer: function (intent) {
                var s = intent.settings || {};
                var m = intent.manager || {};
                return career.newCareer({
                    type: intent.career || undefined,
                    team: intent.team,
                    show: false,
                    settings: {
                        firstName: m.first,
                        lastName: m.last,
                        guidance: s.first_time_guidance,
                        raceAI: difficulty(s.race_sim_ai_difficulty),
                        carDevelopment: difficulty(s.car_dev_difficulty),
                    },
                });
            },
            load: function (slot) {
                return career.loadGame(slot, { show: false });
            },
            seasons: typeof career.seasonFlow === "function",
            seasonFlow: typeof career.seasonFlow === "function" ? function () { return career.seasonFlow(); } : null,
            created: typeof career.created === "function" ? function () { return career.created(); } : null,
        };
    }

    function within(promise, ms) {
        return new Promise(function (resolve, reject) {
            var timer = setTimeout(function () { resolve({ timedOut: true }); }, ms);
            Promise.resolve(promise).then(function (v) { clearTimeout(timer); resolve({ value: v }); },
                function (e) { clearTimeout(timer); reject(e); });
        });
    }

    function createLaunch(deps) {
        var started = false;
        var tries = 0;
        var busy = false;
        var resumed = false;
        var trace = deps.trace || function () {};

        function fail(step, why) {
            trace("failed at " + step + ": " + why);
            deps.log("room launch failed at " + step + ": " + why);
            return deps.post("/room/failed", { step: step, why: String(why) }).then(null, function () { return null; })
                .then(function () { return "failed"; });
        }

        function report(path, slot, step) {
            trace("report " + path + " " + slot);
            return deps.post(path, { slot: slot }).then(function () { return step; },
                function (e) { return fail("report", (e && e.message) || e); });
        }

        function load(intent, api) {
            if (!SLOT.test(String(intent.slot || "")))
                return fail("load", "the launcher named no slot");
            trace("loadGame " + intent.slot);
            return Promise.resolve().then(function () { return api.load(intent.slot); })
                .then(function () { return deps.waitHub(HUB_WAIT_MS); })
                .then(function (reached) {
                    if (!reached)
                        return deps.atMenu() ? fail("load", "the career did not open") : handed("load");
                    return report("/room/loaded", intent.slot, "loaded");
                }, function (e) {
                    return deps.atMenu() ? fail("load", (e && e.message) || e) : handed("load");
                });
        }

        function create(intent, api) {
            if (!(Number(intent.team) >= 1) || !intent.manager || !intent.manager.first || !intent.manager.last)
                return fail("create", "the launcher's new career has no team or manager");
            if (intent.career && !api.seasonFlow)
                return fail("create", "this Swofty Std can't make season careers; update the launcher");
            var flow = intent.career ? api.seasonFlow() : Promise.resolve({ state: "none" });
            return flow.then(function (f) {
                if (f.state === "running") {
                    trace("create: the " + intent.career + " season is being applied (" + f.stage + "), the hub reports it");
                    return "resuming";
                }
                if (f.state === "failed")
                    return fail("season", f.why);
                return born(intent, api);
            }, function (e) { return fail("season", (e && e.message) || e); });
        }

        function born(intent, api) {
            trace("newCareer team " + intent.team + (intent.career ? " season " + intent.career : ""));
            return Promise.resolve().then(function () { return api.newCareer(intent); })
                .then(function (made) {
                    var slot = made && made.slot ? String(made.slot) : null;
                    trace("newCareer answered " + slot);
                    if (slot === null && !deps.atMenu())
                        return handed("create");
                    if (slot !== null && !SLOT.test(slot))
                        return fail("save", "the game reported a slot name the launcher can't use");
                    return report("/room/created", slot, "created");
                }, function (e) {
                    trace("newCareer refused: " + ((e && e.message) || e));
                    return deps.atMenu() ? fail("create", (e && e.message) || e) : handed("create");
                });
        }

        function handed(action) {
            trace(action + ": the game left the main menu, the hub finishes it");
            return "handed";
        }

        function finishCreate(api, intent) {
            if (!api.created)
                return fail("save", "this Swofty Std can't save a new career once it opens; update the launcher");
            trace("hub: waiting for the new career's slot");
            return within(api.created(), CREATED_WAIT_MS).then(function (r) {
                if (r.timedOut)
                    return fail("save", "the new career did not save into a slot");
                if (r.value && r.value.seasoned === false) {
                    trace("hub: saved " + r.value.slot + ", the " + r.value.career + " season is applied after the restart to the main menu");
                    return "handed";
                }
                var slot = r.value && r.value.slot ? String(r.value.slot) : null;
                trace("hub: created " + slot);
                if (intent && intent.career && (!r.value || r.value.career !== intent.career))
                    return fail("season", "the career that opened is not the " + intent.career + " season");
                if (slot === null || !SLOT.test(slot))
                    return fail("save", "the game reported no slot the launcher can use");
                return report("/room/created", slot, "created");
            }, function (e) { return fail("save", (e && e.message) || e); });
        }

        function resume() {
            if (resumed || deps.atMenu())
                return Promise.resolve("skipped");
            resumed = true;
            return deps.fetch().then(function (intent) {
                var i = intent || { action: "none" };
                trace("hub: launcher asks " + i.action);
                if (i.action === "load" && SLOT.test(String(i.slot || "")))
                    return report("/room/loaded", i.slot, "loaded");
                if (i.action !== "create")
                    return "none";
                var api = deps.api();
                if (!api)
                    return fail("api", "std.career missing at the hub");
                return finishCreate(api, i);
            }, function (e) {
                trace("hub: launcher not asked: " + ((e && e.message) || e));
                return "unanswered";
            });
        }

        function act(intent) {
            if (intent.action === "none")
                return Promise.resolve("none");
            var api = deps.api();
            if (!api)
                return fail("api", "std.career.newCareer or std.career.loadGame missing");
            if (intent.action === "load")
                return load(intent, api);
            if (intent.action === "create")
                return create(intent, api);
            return fail("launch", "the launcher asked for `" + intent.action + "`");
        }

        function run() {
            if (started || busy || !deps.atMenu())
                return Promise.resolve("skipped");
            busy = true;
            return deps.wait(MENU_SETTLE_MS).then(function () {
                if (!deps.atMenu())
                    return "skipped";
                return deps.fetch().then(function (intent) {
                    started = true;
                    return act(intent || { action: "none" });
                }, function (e) {
                    tries += 1;
                    if (tries >= FETCH_TRIES)
                        started = true;
                    deps.log("room launch not asked: " + ((e && e.message) || e));
                    return "unanswered";
                });
            }).then(function (r) { busy = false; return r; }, function (e) { busy = false; throw e; });
        }

        return { run: run, resume: resume, started: function () { return started; } };
    }

    function wire(std) {
        var bridge = String((std.options && std.options.bridge) || "").replace(/\/+$/, "");
        if (!bridge || !std.events)
            return null;
        var say = function (line) {
            std.log.info("room launch: " + line);
            bridgeCall(bridge, "POST", "/room/trace", { line: line }).then(null, function () { return null; });
        };
        var launch = createLaunch({
            atMenu: function () { return atMenu(std); },
            wait: function (ms) { return new Promise(function (r) { setTimeout(r, ms); }); },
            fetch: function () { return bridgeCall(bridge, "GET", "/room/launch"); },
            post: function (path, body) { return bridgeCall(bridge, "POST", path, body); },
            api: function () { return seasonsApi(std); },
            log: function (line) { std.log.info(line); },
            trace: say,
            waitHub: function (ms) {
                return new Promise(function (resolve) {
                    var sub = null;
                    var timer = setTimeout(function () { if (sub) sub.remove(); resolve(false); }, ms);
                    var seen = function (e) {
                        if (e && e.id === "hub") {
                            clearTimeout(timer);
                            if (sub) sub.remove();
                            resolve(true);
                        }
                    };
                    sub = std.events.on("screen", seen);
                    if (std.screen && std.screen.is && std.screen.is("hub"))
                        seen({ id: "hub" });
                });
            },
        });
        var again = function () { launch.run().then(null, function (e) { std.log.error("room launch: " + e); }); };
        var atHub = function () {
            launch.resume().then(function (r) { if (r !== "skipped") say("hub: " + r); },
                function (e) { std.log.error("room launch at the hub: " + e); });
        };
        var career = std.career || {};
        say("addon loaded, view " + (std.screen && std.screen.view) + ", screen " + (std.screen && std.screen.current) +
            ", newCareer " + (typeof career.newCareer) + ", created " + (typeof career.created));
        std.events.on("screen", function (e) {
            if (!e)
                return;
            say("screen " + e.id + " (view " + e.view + ")");
            if (e.id === "mainmenu")
                again();
            if (e.id === "hub")
                atHub();
        });
        again();
        if (std.screen && std.screen.is && std.screen.is("hub"))
            atHub();
        return launch;
    }

    var CHAT_SHOWN = 20;

    function chatAgo(at, now) {
        if (!at)
            return "";
        var s = Math.max(0, Math.round((now - at) / 1000));
        if (s < 60)
            return "just now";
        if (s < 3600)
            return Math.round(s / 60) + " min ago";
        if (s < 86400)
            return Math.round(s / 3600) + " h ago";
        return Math.round(s / 86400) + " d ago";
    }

    function chatUpdate(prev, doc, away) {
        var lines = (doc && Array.isArray(doc.lines) ? doc.lines : []).slice(-CHAT_SHOWN);
        var seen = {};
        (prev.lines || []).forEach(function (l) { seen[l.id] = true; });
        var fresh = prev.lines && prev.lines.length ? lines.filter(function (l) { return !seen[l.id]; }).length : 0;
        return { lines: lines, unread: away ? (prev.unread || 0) + fresh : 0 };
    }

    var CHAT_BODY_MAX = 300;
    var CHAT_FAST_MS = 500;
    var ESCAPE_HOLD_MS = 500;
    var INPUT_FIELD = "project/components/InputField";
    var INPUT_MODULE = "common/core/Input";
    var INPUT_TYPES = "common/core/InputTypes";

    function chatPollMs(state) {
        return state.loaded && state.ready !== false ? POLL_MS : CHAT_FAST_MS;
    }

    function chatEscapeGuard(now) {
        var heldUntil = 0;
        return {
            escape: function () { heldUntil = now() + ESCAPE_HOLD_MS; },
            blocks: function (isCancel, editing) { return !!isCancel && (editing || now() < heldUntil); },
        };
    }

    function chatBody(text) {
        return String(text || "").replace(/\s+/g, " ").trim().slice(0, CHAT_BODY_MAX);
    }

    function chatSend(post, text) {
        var body = chatBody(text);
        if (!body)
            return Promise.resolve({ clear: false, error: null });
        return post("/chat", { body: body }).then(function () {
            return { clear: true, error: null };
        }, function (e) {
            return { clear: false, error: (e && e.message) || "The line was not sent." };
        });
    }

    function buildChat(std, bridge) {
        var h = std.h;
        var Component = std.preact.Component;
        var sendOn = !!(std.options && std.options.chat_send);

        class RoomChat extends Component {
            constructor(props) {
                super(props);
                this.state = { lines: [], unread: 0, error: null, sendError: null, loaded: false, ready: false, field: null, text: "", sending: false, said: null };
                this.timer = null;
                this.guard = chatEscapeGuard(Date.now);
                this.block = null;
                this.onKey = null;
                this.sendBox = null;
                this.inFlight = false;
                this.away = false;
                this.box = null;
            }
        }

        RoomChat.prototype.poll = function () {
            var self = this;
            if (self.inFlight)
                return;
            self.inFlight = true;
            var xhr = new XMLHttpRequest();
            xhr.open("GET", bridge + "/chat", true);
            xhr.timeout = 10000;
            var failed = function () {
                self.inFlight = false;
                if (self.timer !== null) {
                    self.setState({ error: "The launcher isn't answering." });
                    self.schedule();
                }
            };
            xhr.onload = function () {
                self.inFlight = false;
                var doc = null;
                try {
                    doc = JSON.parse(xhr.responseText);
                } catch (e) {
                    doc = null;
                }
                if (self.timer === null)
                    return;
                if (xhr.status !== 200 || !doc) {
                    self.setState({ error: (doc && doc.error) || "The launcher answered " + xhr.status + "." });
                    return self.schedule();
                }
                var next = chatUpdate(self.state, doc, self.away);
                next.error = doc.error || null;
                next.sendError = doc.send_error || null;
                next.loaded = true;
                next.ready = doc.ready !== false;
                self.setState(next);
                self.schedule();
            };
            xhr.onerror = failed;
            xhr.ontimeout = failed;
            xhr.send(null);
        };

        RoomChat.prototype.schedule = function () {
            var self = this;
            if (self.timer === null)
                return;
            clearTimeout(self.timer);
            self.timer = setTimeout(function () { self.poll(); }, chatPollMs(self.state));
        };

        RoomChat.prototype.editing = function () {
            var el = typeof document !== "undefined" ? document.activeElement : null;
            return !!(el && this.sendBox && this.sendBox.contains && this.sendBox.contains(el));
        };

        RoomChat.prototype.cancelTyping = function () {
            var el = typeof document !== "undefined" ? document.activeElement : null;
            this.setState({ text: "" });
            if (el && this.sendBox && this.sendBox.contains && this.sendBox.contains(el) && typeof el.blur === "function")
                el.blur();
        };

        RoomChat.prototype.guardEscape = function () {
            var self = this;
            if (!sendOn || typeof window === "undefined" || !window.addEventListener)
                return;
            self.onKey = function (e) {
                if (e.keyCode !== 27 || !self.editing())
                    return;
                self.guard.escape();
                e.stopImmediatePropagation();
                e.preventDefault();
                self.cancelTyping();
            };
            window.addEventListener("keydown", self.onKey, true);
            if (!std.game || typeof std.game.require !== "function")
                return;
            Promise.all([std.game.require(INPUT_MODULE), std.game.require(INPUT_TYPES)]).then(function (ms) {
                var input = ms[0];
                var cancel = ms[1] && ms[1].InputName && ms[1].InputName.Cancel;
                if (self.timer === null || !input || !input.onShouldBlockInput || cancel === undefined)
                    return;
                self.block = function (e) { return self.guard.blocks(e && e.inputName === cancel, self.editing()); };
                input.onShouldBlockInput.add(self.block);
                self.input = input;
            }, function () { return null; });
        };

        RoomChat.prototype.componentDidMount = function () {
            var self = this;
            if (sendOn && std.game && typeof std.game.require === "function") {
                std.game.require(INPUT_FIELD).then(function (m) {
                    if (self.timer !== null && m && m.InputField)
                        self.setState({ field: m.InputField });
                }, function () { return null; });
            }
            self.timer = setTimeout(function () { return null; }, 0);
            self.guardEscape();
            self.poll();
        };

        RoomChat.prototype.componentWillUnmount = function () {
            clearTimeout(this.timer);
            this.timer = null;
            if (this.onKey && typeof window !== "undefined")
                window.removeEventListener("keydown", this.onKey, true);
            if (this.input && this.block)
                this.input.onShouldBlockInput.remove(this.block);
        };

        RoomChat.prototype.componentDidUpdate = function () {
            if (this.box && !this.away)
                this.box.scrollTop = this.box.scrollHeight;
        };

        RoomChat.prototype.scrolled = function () {
            var box = this.box;
            if (!box)
                return;
            this.away = box.scrollTop + box.clientHeight < box.scrollHeight - 8;
            if (!this.away && this.state.unread)
                this.setState({ unread: 0 });
        };

        RoomChat.prototype.say = function (text) {
            var self = this;
            if (self.state.sending)
                return;
            self.setState({ sending: true, said: null });
            chatSend(function (path, body) { return bridgeCall(bridge, "POST", path, body); }, text).then(function (r) {
                if (self.timer === null)
                    return;
                self.setState({ sending: false, text: r.clear ? "" : self.state.text, said: r.error });
                if (r.clear) {
                    self.away = false;
                    self.poll();
                }
            });
        };

        RoomChat.prototype.latest = function () {
            this.away = false;
            if (this.box)
                this.box.scrollTop = this.box.scrollHeight;
            this.setState({ unread: 0 });
        };

        RoomChat.prototype.render = function (props, state) {
            var self = this;
            var now = Date.now();
            var rows = state.lines.map(function (l) {
                if (l.system)
                    return h("div", { key: l.id, className: "f1m-mp-chat-line f1m-mp-chat-system" }, l.body);
                return h("div", { key: l.id, className: "f1m-mp-chat-line" },
                    h("span", { className: "f1m-mp-chat-name" }, l.name || "Player"),
                    l.host ? h("span", { className: "f1m-mp-badge" }, "HOST") : null,
                    h("span", { className: "f1m-mp-chat-time" }, chatAgo(l.at, now)),
                    h("div", { className: "f1m-mp-chat-text" }, l.body));
            });
            return h("div", { className: "f1m-mp-chat" },
                h("div", { className: "f1m-mp-code-label" }, "ROOM CHAT"),
                state.error ? h("div", { className: "f1m-mp-error" }, state.error) : null,
                h("div", { className: "f1m-mp-chat-box", ref: function (el) { self.box = el; }, onScroll: function () { self.scrolled(); } },
                    rows.length ? rows : h("div", { className: "f1m-mp-note" }, state.loaded && state.ready ? "No chat yet." : "Asking the launcher...")),
                state.unread ? h("button", { className: "f1m-mp-chat-unread", onClick: function () { self.latest(); } },
                    state.unread + " new " + (state.unread === 1 ? "line" : "lines")) : null,
                state.sendError ? h("div", { className: "f1m-mp-error" }, state.sendError) : null,
                state.said ? h("div", { className: "f1m-mp-error" }, state.said) : null,
                state.field && sendOn ? h("div", { className: "f1m-mp-chat-send", ref: function (el) { self.sendBox = el; } },
                    h(state.field, {
                        rootClassName: "f1m-mp-chat-field",
                        text: state.text,
                        promptText: "Say something",
                        maxInputLength: CHAT_BODY_MAX,
                        commitOnCancel: false,
                        disabled: state.sending,
                        onChange: function (e) { self.setState({ text: e.text }); },
                        onCommit: function (e) { self.say(e.text); },
                    })) : h("div", { className: "f1m-mp-note" }, "Reply from the launcher."));
        };

        return RoomChat;
    }

    function Client(std) {
        var self = this;
        self.std = std;
        self.bridge = String((std.options && std.options.bridge) || "").replace(/\/+$/, "");
        self.doc = null;
        self.error = null;
        self.polling = false;
        self.busy = null;
        self.pushed = 0;
        self.continued = 0;
        self.notices = [];
        self.shown = {};
        self.socket = std.native && std.native.plugin ? std.native.plugin(PLUGIN) : null;
        if (self.socket) {
            self.socket.on("state", function (doc) { self.take(doc, true); });
            self.socket.on("notice", function (n) { self.notice(n); });
            self.socket.call("state", {}).then(function (reply) {
                if (reply && reply.status === "ok")
                    self.take(reply.result, true);
            });
            self.wireGate(std.gate);
        }
        if (std.flow && std.flow.onContinue)
            std.flow.onContinue(function () { self.continued = Date.now(); });
        if (self.bridge) {
            std.every(POLL_MS, function () { self.poll(); });
            self.poll();
        }
    }

    Client.prototype.wireGate = function (gate) {
        var self = this;
        if (!gate || !gate.onStartPressed)
            return;
        var quiet = function () { };
        var held = function (r) { self.socket.call("gate.held", { held: !!r.held }); };
        self.gate = gate;
        self.socket.on("gate.hold", function (d) { gate.hold((d && d.reason) || "multiplayer").then(held, quiet); });
        self.socket.on("gate.release", function () { gate.release().then(held, quiet); });
        self.socket.on("gate.start", function () { gate.start().catch(quiet); });
        self.socket.on("gate.drop", function () { gate.drop("the room").catch(quiet); });
        gate.onStartPressed(function (d) { self.socket.call("gate.start_pressed", d || {}); });
        gate.onPreSession(function (d) { self.socket.call("gate.pre_session", { needs: (d && d.needs) || [] }); });
    };

    Client.prototype.take = function (doc, pushed) {
        if (!doc || typeof doc !== "object")
            return;
        this.doc = doc;
        this.docAt = Date.now();
        this.error = doc.error || null;
        if (pushed)
            this.pushed = Date.now();
        var list = doc.live && Array.isArray(doc.live.notices) ? doc.live.notices : [];
        for (var i = 0; i < list.length; i++)
            this.notice(list[i]);
    };

    Client.prototype.notice = function (n) {
        if (!n || !n.id || this.notices.some(function (x) { return x.id === n.id; }))
            return;
        this.notices.unshift({ id: n.id, kind: n.kind || "info", text: String(n.text || ""), at: seconds(n.at), seen: Date.now() });
        this.notices.sort(function (a, b) { return b.at - a.at; });
        if (this.notices.length > 20)
            this.notices.length = 20;
    };

    Client.prototype.xhr = function (method, path, body) {
        var self = this;
        return new Promise(function (resolve) {
            if (!self.bridge)
                return resolve({ error: "Start the game from the launcher while you are in a room: the launcher runs the room." });
            var xhr = new XMLHttpRequest();
            xhr.open(method, self.bridge + path, true);
            xhr.timeout = 10000;
            xhr.onload = function () {
                var doc = null;
                try {
                    doc = JSON.parse(xhr.responseText);
                } catch (e) {
                    doc = null;
                }
                if (xhr.status >= 200 && xhr.status < 300 && doc)
                    resolve({ doc: doc });
                else
                    resolve({ doc: doc, error: (doc && doc.error) || "The launcher answered " + xhr.status + "." });
            };
            xhr.onerror = function () { resolve({ error: "The launcher isn't answering. Keep it open while you play in a room." }); };
            xhr.ontimeout = xhr.onerror;
            xhr.send(method === "POST" ? JSON.stringify(body || {}) : null);
        });
    };

    Client.prototype.poll = function () {
        var self = this;
        if (self.polling)
            return;
        self.polling = true;
        self.xhr("GET", "/state").then(function (r) {
            self.polling = false;
            if (r.error && Date.now() - self.pushed < 3 * POLL_MS)
                return;
            if (r.doc)
                self.take(r.doc, false);
            self.error = r.error || (r.doc && r.doc.error) || null;
        });
    };

    Client.prototype.act = function (name, body, xhrOnly) {
        var self = this;
        if (self.busy)
            return Promise.resolve(false);
        self.busy = name;
        var viaXhr = function () {
            return self.xhr("POST", "/" + name, body).then(function (r) {
                if (r.doc)
                    self.take(r.doc, false);
                self.error = r.error || null;
                return !r.error;
            });
        };
        var std = self.std;
        var first = !xhrOnly && self.socket && std.native.available ? self.socket.call(name, body || {}).then(function (reply) {
            if (reply.status === "ok") {
                if (reply.result && reply.result.room !== undefined)
                    self.take(reply.result, true);
                self.error = null;
                return true;
            }
            if (reply.status === "unavailable")
                return viaXhr();
            self.error = reply.reason || "The room refused it.";
            return false;
        }) : viaXhr();
        return first.then(function (ok) {
            self.busy = null;
            return ok;
        }, function () {
            self.busy = null;
            return false;
        });
    };

    Client.prototype.live = function () {
        var doc = this.doc;
        return doc && doc.room && doc.live ? doc.live : null;
    };

    Client.prototype.me = function () {
        var live = this.live();
        if (!live)
            return null;
        var members = live.members || [];
        for (var i = 0; i < members.length; i++)
            if (members[i].id === live.me)
                return members[i];
        return null;
    };

    Client.prototype.waitingFor = function () {
        var live = this.live();
        if (!live || !live.day)
            return [];
        var ids = live.day.waiting_for || [];
        return (live.members || []).filter(function (m) { return ids.indexOf(m.id) >= 0; });
    };

    Client.prototype.fresh = function () {
        var now = Date.now();
        return this.notices.filter(function (n) { return now - n.seen < NOTICE_MS && now - n.at * 1000 < NOTICE_MS + POLL_MS; });
    };

    function button(h, label, onClick, opts) {
        var o = opts || {};
        return h("div", {
            className: "f1m-mp-btn" + (o.off ? " f1m-mp-btn-off" : "") + (o.light ? " f1m-mp-btn-light" : ""),
            onClick: function () { if (!o.off) onClick(); },
        }, label);
    }

    function dayLine(c) {
        var live = c.live();
        var day = live && live.day;
        if (!day)
            return null;
        if (day.advancing)
            return "Advancing" + (day.next ? " to " + day.next : " the day") + "...";
        var me = c.me();
        var others = c.waitingFor().filter(function (m) { return !me || m.id !== me.id; }).map(function (m) { return m.name; });
        if (me && !me.ready)
            return others.length ? "Press Continue when you're done. Also waiting for " + names(others) + "." : "Press Continue when you're done: everyone else is ready.";
        if (others.length)
            return "Ready. Waiting for " + names(others) + ".";
        return "Everyone is ready: the host's game goes on" + (day.next ? " to " + day.next : "") + ".";
    }

    function nameOf(live, id) {
        var m = (live.members || []).filter(function (x) { return x.id === id; })[0];
        return m ? m.name : id;
    }

    function modeLine(live) {
        if (!live)
            return null;
        if (live.phase === 2)
            return "Live: days and race weekends together.";
        var f = live.fallback;
        var missing = f && Array.isArray(f.missing) ? f.missing.map(function (m) {
            return m.capability + " on " + nameOf(live, m.member) + "'s game (" + m.why + ")";
        }) : [];
        return "Save sync only" + (f && f.reason ? ": " + f.reason.replace(/\.+$/, "") : "") + (missing.length ? ". Missing: " + missing.join("; ") : "") + ".";
    }

    function gateSeat(live, m, hostSees) {
        var gate = live.race && live.race.gate;
        var waiting = gate.waiting_for || [];
        var asking = (gate.parts || []).some(function (p) { return p.member === m.id; });
        if (asking)
            return { text: "PARTS NEEDED", badge: "f1m-mp-badge-wait" };
        if (waiting.indexOf(m.id) >= 0)
            return { text: "WAITING", badge: "f1m-mp-badge-wait" };
        if (m.id === live.me)
            return gate.ready === false ? { text: "WAITING", badge: "f1m-mp-badge-wait" } : { text: "READY TO START", badge: "f1m-mp-badge-ready" };
        if (hostSees)
            return { text: "READY TO START", badge: "f1m-mp-badge-ready" };
        return null;
    }

    function memberRow(h, room, live, m) {
        var hostSees = (live.members || []).some(function (x) { return x.id === live.me && x.host; });
        var state = !m.connected ? "OFFLINE" : m.blocked ? "BLOCKED" : (m.host && !hostSees ? null : (m.ready ? "READY" : "NOT READY"));
        var badge = !m.connected ? "f1m-mp-badge-off" : m.blocked ? "f1m-mp-badge-blocked" : m.ready ? "f1m-mp-badge-ready" : "f1m-mp-badge-wait";
        if (m.connected && !m.blocked && live.race && live.race.gate) {
            var seat = gateSeat(live, m, hostSees);
            state = seat ? seat.text : null;
            badge = seat ? seat.badge : badge;
        }
        var row = h("div", { className: "f1m-mp-seat" },
            h("span", { className: "f1m-mp-seat-name" }, m.name),
            m.host ? h("span", { className: "f1m-mp-badge" }, "HOST") : null,
            m.id === live.me ? h("span", { className: "f1m-mp-badge" }, "YOU") : null,
            h("span", { className: "f1m-mp-seat-team" }, teamName(room, m.team)),
            state ? h("span", { className: "f1m-mp-badge " + badge }, state) : null,
            m.connected && typeof m.ping_ms === "number" && m.id !== live.me ? h("span", { className: "f1m-mp-ping" }, m.ping_ms + " ms") : null);
        if (!m.blocked || typeof m.blocked !== "string")
            return row;
        return h("div", null, row, h("div", { className: "f1m-mp-blocked" }, m.blocked));
    }

    function gateLeft(c, gate) {
        if (typeof gate.wait_until_ms === "number")
            return Math.max(0, Math.round((gate.wait_until_ms - Date.now()) / 1000));
        if (typeof gate.wait_s !== "number")
            return null;
        return Math.max(0, Math.round(gate.wait_s - (Date.now() - (c.docAt || Date.now())) / 1000));
    }

    function gateLine(c, live) {
        var gate = live.race && live.race.gate;
        if (!gate)
            return null;
        var host = !!(c.me() && c.me().host);
        var ids = gate.waiting_for || [];
        if (!ids.length)
            return "The session starts...";
        var asking = (gate.parts || []).map(function (p) { return p.member; });
        var timed = ids.filter(function (id) { return asking.indexOf(id) < 0; });
        var left = host && timed.length ? gateLeft(c, gate) : null;
        return (host ? "Your session start waits for " : "The host's session start waits for ") + names(ids.map(function (id) { return nameOf(live, id); })) +
            (left ? " (starting without " + names(timed.map(function (id) { return nameOf(live, id); })) + " in " + left + " s)" : "") + ".";
    }

    function partText(live, p) {
        return (p.member === live.me ? "Your" : nameOf(live, p.member) + "'s") + " pre-session screen asks for " +
            String(p.part || "a part").replace(/_/g, " ") + " on car " + p.car + " (" + p.why + ")";
    }

    function gateBlock(h, c, live) {
        var gate = live.race && live.race.gate;
        if (!gate)
            return null;
        var me = c.me();
        var host = !!(me && me.host);
        var parts = Array.isArray(gate.parts) ? gate.parts : [];
        var without = Array.isArray(gate.can_start_without) ? gate.can_start_without : [];
        var held = parts.map(function (p) { return p.member; }).filter(function (id, i, all) { return id !== live.me && all.indexOf(id) === i && without.indexOf(id) < 0; });
        var rows = [h("div", { className: "f1m-mp-status" }, gateLine(c, live))];
        parts.forEach(function (p) {
            rows.push(h("div", { className: "f1m-mp-notice f1m-mp-notice-parts" }, partText(live, p) + "."));
        });
        if (host && held.length)
            rows.push(h("div", { className: "f1m-mp-note" }, "A pre-session screen that asks for parts holds the start: you can start without " +
                names(held.map(function (id) { return nameOf(live, id); })) + " " + PARTS_WAIT_S / 60 + " minutes after it asked."));
        if (!host && me)
            rows.push(h("div", { className: "f1m-mp-row" }, gate.ready
                ? button(h, "NOT READY", function () { c.act("ready", { ready: false }); }, { off: !!c.busy, light: true })
                : button(h, "READY", function () { c.act("ready", { ready: true }); }, { off: !!c.busy })));
        if (host && without.length)
            rows.push(h("div", { className: "f1m-mp-row" }, button(h, "START WITHOUT " + names(without.map(function (id) { return String(nameOf(live, id)).toUpperCase(); })),
                function () { c.act("advance", { without: without }); }, { off: !!c.busy, light: true })));
        return h("div", { className: "f1m-mp-gate" }, rows);
    }

    function raceBlock(h, c, live) {
        var race = live.race;
        if (!race)
            return null;
        var host = !!(c.me() && c.me().host);
        var asks = Array.isArray(race.asks) ? race.asks : [];
        if (race.gate)
            return gateBlock(h, c, live);
        return h("div", { className: "f1m-mp-race" },
            h("div", { className: "f1m-mp-status" },
                (typeof race.session === "string" ? race.session + ": the host's game" : "The host's game") + " runs the session" +
                (typeof race.rate === "number" ? " at " + race.rate + "x" : "") + (host ? "." : ". Speed changes are asks to the host.")),
            host ? asks.map(function (a) {
                return h("div", { className: "f1m-mp-row" },
                    h("span", null, nameOf(live, a.member) + " asks for " + a.rate + "x"),
                    button(h, "SET " + a.rate + "X", function () { c.act("rate", { rate: a.rate }); }, { off: !!c.busy }));
            }) : h("div", { className: "f1m-mp-row" },
                RATES.map(function (r) {
                    return button(h, (race.my_ask === r ? "ASKED " : "ASK ") + r + "X", function () { c.act("rate", { rate: r }); }, { off: !!c.busy || race.rate === r, light: true });
                })));
    }

    function liveBlock(h, c, room, live) {
        if (live.phase !== 2)
            return h("div", { className: "f1m-mp-live" }, h("div", { className: "f1m-mp-mode f1m-mp-mode-p1" }, modeLine(live)));
        var me = c.me();
        var host = !!(me && me.host);
        var day = live.race && live.race.gate ? null : live.day;
        var others = c.waitingFor().filter(function (m) { return !me || m.id !== me.id; });
        var buttons = [];
        if (me && day && !day.advancing) {
            buttons.push(me.ready
                ? button(h, "NOT READY", function () { c.act("ready", { ready: false }); }, { off: !!c.busy, light: true })
                : button(h, "READY", function () { c.act("ready", { ready: true }); }, { off: !!c.busy }));
            if (host && day.can_advance_without && others.length)
                buttons.push(button(h, "ADVANCE WITHOUT " + names(others.map(function (m) { return String(m.name || "").toUpperCase(); })),
                    function () { c.act("advance", { without: others.map(function (m) { return m.id; }) }); }, { off: !!c.busy, light: true }));
        }
        var notes = c.notices.slice(0, 8).map(function (n) {
            return h("div", { className: "f1m-mp-notice f1m-mp-notice-" + n.kind }, h("span", { className: "f1m-mp-when" }, ago(n.at)), n.text);
        });
        return h("div", { className: "f1m-mp-live" },
            h("div", { className: "f1m-mp-mode" }, modeLine(live)),
            live.host_left ? h("div", { className: "f1m-mp-error" }, "The host left the room. It waits for them; their game picks up where it was when they come back.") : null,
            h("div", { className: "f1m-mp-seats" }, (live.members || []).map(function (m) { return memberRow(h, room, live, m); })),
            day ? h("div", { className: "f1m-mp-status" }, dayLine(c)) : null,
            buttons.length ? h("div", { className: "f1m-mp-row" }, buttons) : null,
            day && host && day.can_advance_without === false && others.length > 0 && day.without_after_s > 0
                ? h("div", { className: "f1m-mp-note" }, "You can go on without them after " + day.without_after_s + " s; the game's AI then decides for their team where a deadline is due.") : null,
            raceBlock(h, c, live),
            notes.length ? h("div", { className: "f1m-mp-code-label" }, "NOTICES") : null,
            notes);
    }

    function phase1Block(h, std, c, doc, room) {
        var busy = c.busy === "sync" || doc.busy;
        var why = doc.in_game || (atMenu(std) ? null :
            "Sync here from the main menu, with no career loaded. While you play, the launcher sends what you save by itself.");
        var blocked = busy || !!why;
        return h("div", { className: "f1m-mp-p1" },
            h("div", { className: "f1m-mp-seats" }, (room.members || []).length ? room.members.map(function (s) {
                return h("div", { className: "f1m-mp-seat" },
                    h("span", { className: "f1m-mp-seat-name" }, s.name),
                    s.host ? h("span", { className: "f1m-mp-badge" }, "HOST") : null,
                    h("span", { className: "f1m-mp-seat-team" }, teamName(room, s.team)),
                    s.waiting ? h("span", { className: "f1m-mp-badge f1m-mp-badge-wait" }, "CHANGES WAITING") : null);
            }) : h("div", { className: "f1m-mp-note" }, "No players yet.")),
            h("div", { className: "f1m-mp-status" },
                room.status ? room.status + (room.at ? " (" + ago(room.at) + ")" : "") : "Not synced yet."),
            button(h, busy ? "SYNCING..." : "SYNC NOW", function () { c.act("sync", { screen: std.screen ? std.screen.current : null }, true); }, { off: blocked }),
            why ? h("div", { className: "f1m-mp-note" }, why) : null,
            h("div", { className: "f1m-mp-note" },
                "Save in game before you quit: what you managed since the game's last save is lost. The launcher " +
                "sends what you saved, and a new version from " + (room.host ? "the players" : "the host") +
                " comes in as a save: in Load Career, load " + loadRow(room) + ". The list shows the old " +
                "details until you restart the game."),
            h("div", { className: "f1m-mp-note" },
                "Steam Cloud uploads " + slotName(room) + " when the game exits, and may ask about a conflict " +
                "if another computer changed it."));
    }

    function build(std) {
        var h = std.h;
        var Component = std.preact.Component;
        var bridge = String((std.options && std.options.bridge) || "").replace(/\/+$/, "");
        var RoomChat = bridge ? buildChat(std, bridge) : null;

        class MultiplayerPage extends Component {
            componentDidMount() {
                var self = this;
                self.timer = setInterval(function () { self.forceUpdate(); }, REDRAW_MS);
            }

            componentWillUnmount() {
                clearInterval(this.timer);
            }

            shouldComponentUpdate() {
                return true;
            }

            render() {
                var c = client;
                if (!c.bridge && !c.doc)
                    return h("div", { className: "f1m-mp" },
                        h("div", { className: "f1m-mp-note" }, "Start the game from the launcher while you are in a room: the launcher runs the room."));
                var doc = c.doc;
                var room = doc && doc.room;
                if (!room)
                    return h("div", { className: "f1m-mp" },
                        c.error ? h("div", { className: "f1m-mp-error" }, c.error) : null,
                        h("div", { className: "f1m-mp-note" }, doc ? "You are in no room. Host or join one in the launcher." : "Asking the launcher..."));
                var live = c.live();
                return h("div", { className: "f1m-mp" },
                    h("div", { className: "f1m-mp-code-label" }, "ROOM CODE"),
                    h("div", { className: "f1m-mp-code" }, room.code),
                    h("div", { className: "f1m-mp-role" },
                        (room.host ? "You host this career" : "You manage " + teamName(room, room.team)) +
                        (room.version ? " · version " + room.version : "")),
                    h("div", { className: "f1m-mp-note" }, linkText(doc.link)),
                    c.error ? h("div", { className: "f1m-mp-error" }, c.error) : null,
                    live ? liveBlock(h, c, room, live) : null,
                    !live || live.phase !== 2 ? phase1Block(h, std, c, doc, room) : null,
                    RoomChat ? h(RoomChat, {}) : null);
            }
        }

        return MultiplayerPage;
    }

    function stripText(c) {
        var live = c.live();
        if (!live)
            return null;
        if (live.host_left)
            return { text: "The host left: the room waits for them to come back.", kind: "host" };
        var fresh = c.fresh();
        if (fresh.length)
            return { text: fresh[0].text, kind: fresh[0].kind };
        var race = live.race;
        if (race && race.gate)
            return { text: gateLine(c, live), kind: (race.gate.parts || []).length ? "parts" : "wait" };
        var day = live.day;
        if (live.phase === 2 && day && day.advancing)
            return { text: "Advancing" + (day.next ? " to " + day.next : " the day") + "...", kind: "info" };
        var me = c.me();
        if (live.phase === 2 && day && me && (me.ready || Date.now() - c.continued < POLL_MS * 2)) {
            var waiting = c.waitingFor().filter(function (m) { return m.id !== me.id; }).map(function (m) { return m.name; });
            if (waiting.length)
                return { text: "Ready. Waiting for " + names(waiting) + ".", kind: "wait", without: me.host && day.can_advance_without };
        }
        if (me && me.host && race && Array.isArray(race.asks) && race.asks.length)
            return { text: null, kind: "asks" };
        return null;
    }

    function Strip(props) {
        var std = props.std;
        var h = std.h;
        var c = client;
        var s = c ? stripText(c) : null;
        if (!s)
            return null;
        if (s.kind === "asks") {
            var live = c.live();
            var a = live.race.asks[0];
            var who = (live.members || []).filter(function (m) { return m.id === a.member; })[0];
            return h("div", { className: "f1m-mp-strip" },
                h("span", null, (who ? who.name : a.member) + " asks for " + a.rate + "x"),
                button(h, "SET " + a.rate + "X", function () { c.act("rate", { rate: a.rate }); }, { off: !!c.busy }));
        }
        var others = s.without ? c.waitingFor().filter(function (m) { return !c.me() || m.id !== c.me().id; }) : [];
        return h("div", { className: "f1m-mp-strip f1m-mp-strip-" + s.kind },
            h("span", null, s.text),
            s.without && others.length ? button(h, "GO ON WITHOUT THEM", function () {
                c.act("advance", { without: others.map(function (m) { return m.id; }) });
            }, { off: !!c.busy, light: true }) : null);
    }

    return {
        load: function (std) {
            std.css("main.css");
            client = new Client(std);
            Page = build(std);
            wire(std);
            RC.mount(std, { host: false, send: function (topic, body, to) { return client && client.socket ? client.socket.call("topic", { topic: topic, to: to, body: body }) : Promise.resolve(null); } });
            std.ui.mount("hub.top", Strip, {}, { every: 500 });
            std.ui.mount("raceweekend.top", Strip, {}, { every: 500 });
            std.log.info("multiplayer page ready" + (client.bridge ? "" : " (no launcher address)") +
                (std.native ? "; std.native " + std.native.state : ""));
        },
        createLaunch: createLaunch,
        chatUpdate: chatUpdate,
        chatAgo: chatAgo,
        loadRow: loadRow,
        chatBody: chatBody,
        chatPollMs: chatPollMs,
        chatEscapeGuard: chatEscapeGuard,
        chatSend: chatSend,
        seasonsApi: seasonsApi,
        MultiplayerPage: function (props) {
            var std = props.std;
            if (!Page)
                return std ? std.h("div", { className: "f1m-mp" }, "Loading...") : null;
            return std.h(Page, props);
        },
    };
});
