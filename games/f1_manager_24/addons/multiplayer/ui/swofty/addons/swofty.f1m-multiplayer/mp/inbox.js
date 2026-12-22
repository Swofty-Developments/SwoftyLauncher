// Room events told the way the game tells its own: a line that passes, the game's toast, or a mail in the game's inbox
// screen. Everything here lives in memory: the game's mail data is only read, never written.
define(["./kit", "./motion", "./native"], function (Kit, Motion, Native) {
    "use strict";

    var LINE = "line";
    var NOTE = "note";
    var MAIL = "mail";

    var BURST_MS = 1200;
    var BURST_MAX_MS = 3000;
    var MAIL_BURST_MS = 60000;
    var LINE_MS = 4500;
    var TOAST_OUT_MS = 1200;
    var LINES_WAITING = 4;
    var NOTES_WAITING = 8;
    var MAILS_KEPT = 40;
    var NOTE_CHARS = 120;
    var OLD_MS = 600000;

    var INBOX = "project/modules/inbox/Inbox";
    var MODULES = {
        header: ["project/modules/teamManagement/TeamManagementHeader", "TeamManagementHeader"],
        next: ["project/components/ContinueButtonContainer", "ContinueButtonContainer"],
        focus: ["common/core/Focus", "onUnhandledInput"],
        inputs: ["common/core/InputTypes", "InputName"]
    };
    var SERVICE = "project/utils/NotificationsService";
    var ICON = "common/components/InputIcon";

    // Where each kind of room notice goes. No place: another part of the room's interface already shows it.
    var KINDS = {
        member: { place: LINE },
        info: { place: LINE },
        host: { place: LINE, shownBy: function (live) { return !!live.host_left; } },
        paused: { place: LINE, shownBy: function (live) { return !!live.paused; } },
        parts: { place: LINE, shownBy: function (live) { return !!(live.race && live.race.gate); } },
        addons: { place: LINE },
        signing: { place: NOTE, title: "Driver market", tone: "live", icon: "helmet" },
        deadline_near: { place: NOTE, title: "Deadline", tone: "waiting", icon: "timer" },
        deadline: { place: NOTE, title: "Deadline passed", tone: "waiting", icon: "timer" },
        blocked: {},
        order_refused: { place: NOTE, title: "Order refused", tone: "lost", icon: "cross", hubOnly: true },
        stuck: { place: NOTE, title: "The room is stuck", tone: "lost", icon: "warningTriangle" },
        host_edit: { place: MAIL, title: "Your career changed" },
        career: { place: MAIL, title: "Your career changed" },
        deal: {},
        race_control: {}
    };
    var NOTIFY = {
        fia: { title: "FIA", tone: "lost", icon: "FIA" },
        warn: { title: "Room", tone: "waiting", icon: "warningTriangle" },
        offer: { title: "Offer", tone: "live", icon: "swap" }
    };
    var STATUS = { waiting: 0, live: 1, ready: 2, lost: 3, warning: 3 };

    function list(v) {
        return Array.isArray(v) ? v : [];
    }

    function text(v) {
        return String(v === null || v === undefined ? "" : v).replace(/\s+/g, " ").trim();
    }

    function names(who) {
        var shown = who.length > 4 ? who.slice(0, 3).concat([(who.length - 3) + " more"]) : who;
        if (shown.length <= 2)
            return shown.join(" and ");
        return shown.slice(0, -1).join(", ") + " and " + shown[shown.length - 1];
    }

    function teamName(state, id) {
        var all = (state && state.room && state.room.team_names) || {};
        return all[id] || "Team " + id;
    }

    function hasTeam(m) {
        return typeof m.team === "number" && m.team > 0;
    }

    function fromNotice(n, state, hub) {
        var body = text(n && n.text);
        if (!n || !body)
            return null;
        var rule = Object.prototype.hasOwnProperty.call(KINDS, n.kind) ? KINDS[n.kind] : KINDS.info;
        var live = (state && state.live) || {};
        if (!rule.place || (rule.hubOnly && !hub) || (rule.shownBy && rule.shownBy(live)))
            return null;
        var place = rule.place === NOTE && body.length > NOTE_CHARS ? MAIL : rule.place;
        return { id: "notice-" + n.id, place: place, group: n.kind, title: rule.title || "", text: body, tone: rule.tone || "text", icon: rule.icon || "info", at: Number(n.at) * 1000 || 0 };
    }

    function person(m, verb, back) {
        return { place: LINE, group: "people-" + verb, who: [m.name || "A player"], verb: verb, undoes: back || null, team: hasTeam(m) ? m.team : null, tone: "text" };
    }

    // What changed between two looks at the room's players. The player's own seat and a host who left are shown elsewhere.
    function changes(before, after) {
        var was = before && before.live;
        var is = after && after.live;
        if (!was || !is || !Array.isArray(was.members) || !Array.isArray(is.members))
            return [];
        var out = [];
        var had = {};
        var has = {};
        was.members.forEach(function (m) { had[m.id] = m; });
        is.members.forEach(function (m) {
            has[m.id] = true;
            var old = had[m.id];
            if (m.id === is.me)
                return;
            if (!old)
                out.push(person(m, "joined the room", "left the room"));
            else if (!m.host && old.connected && m.connected === false)
                out.push(person(m, "lost the connection", "is back"));
            else if (!m.host && old.connected === false && m.connected)
                out.push(person(m, "is back", "lost the connection"));
            if (old && hasTeam(m) && old.team !== m.team)
                out.push({ place: NOTE, group: "team-" + m.id, title: teamName(after, m.team), text: (m.name || "A player") + (hasTeam(old) ? " moved here from " + teamName(before, old.team) + "." : " takes over the team."), tone: "live", icon: "team", team: m.team });
        });
        was.members.forEach(function (m) {
            if (!has[m.id] && m.id !== is.me)
                out.push(person(m, "left the room", "joined the room"));
        });
        return out;
    }

    // In a race weekend the race banner tells who comes and goes; in the hub the teams screen tells who took a team.
    function told(event, hub) {
        return event.who ? hub : !hub;
    }

    function fromNotify(o) {
        var opts = o || {};
        var rule = NOTIFY[opts.kind];
        var body = text(opts.body);
        var title = text(opts.title);
        if (opts.actions && opts.actions.length)
            return { place: MAIL, title: title || "Offer", text: body, actions: opts.actions, team: opts.team };
        if (!rule)
            return { place: LINE, group: "notify", text: title && body ? title + ": " + body : title || body, tone: "text", team: opts.team };
        return { place: NOTE, group: "notify-" + opts.kind, title: title || rule.title, text: body, tone: rule.tone, icon: rule.icon, team: opts.team };
    }

    function lineText(e) {
        if (e.who)
            return names(e.who) + " " + e.verb + ".";
        return e.title ? e.title + ": " + e.text : e.text;
    }

    function noteText(e) {
        return e.text + (e.more ? " And " + e.more + " more." : "");
    }

    function noteMs(e) {
        return Math.max(3500, Math.min(7000, 1800 + noteText(e).length * 45));
    }

    // One event at a time. Events of one kind that arrive together become one.
    function createQueue() {
        var waiting = [];

        function forget(name, group) {
            var hit = false;
            waiting = waiting.filter(function (e) {
                if (e.group !== group || !e.who || e.who.indexOf(name) < 0)
                    return true;
                hit = true;
                e.who = e.who.filter(function (n) { return n !== name; });
                return e.who.length > 0;
            });
            return hit;
        }

        function add(event, now) {
            var e = Object.assign({}, event, { first: now, last: now, more: 0 });
            if (e.who && e.undoes && forget(e.who[0], "people-" + e.undoes))
                return;
            var same = waiting.filter(function (w) { return w.place === e.place && w.group === e.group; })[0];
            if (same && e.who) {
                same.who = same.who.concat(e.who.filter(function (n) { return same.who.indexOf(n) < 0; }));
                same.team = same.who.length > 1 ? null : same.team;
                same.last = now;
                return;
            }
            if (same && same.text === e.text) {
                same.last = now;
                return;
            }
            if (same && e.place === NOTE) {
                Object.assign(same, { title: e.title, text: e.text, team: e.team, last: now, more: same.more + 1 });
                return;
            }
            waiting.push(e);
            [[LINE, LINES_WAITING], [NOTE, NOTES_WAITING]].forEach(function (p) {
                var of = waiting.filter(function (w) { return w.place === p[0]; });
                if (of.length > p[1])
                    waiting.splice(waiting.indexOf(of[0]), 1);
            });
        }

        // The next event to show, or how long until one is ready, or null when nothing waits.
        function next(now) {
            var soonest = null;
            var ready = waiting.filter(function (e) {
                var left = Math.min(e.last + BURST_MS, e.first + BURST_MAX_MS) - now;
                if (left > 0)
                    soonest = soonest === null ? left : Math.min(soonest, left);
                return left <= 0;
            });
            var pick = ready.filter(function (e) { return e.place === NOTE; })[0] || ready[0];
            if (pick) {
                waiting.splice(waiting.indexOf(pick), 1);
                return { event: pick };
            }
            return soonest === null ? null : { wait: soonest };
        }

        return { add: add, next: next, clear: function () { waiting = []; }, size: function () { return waiting.length; } };
    }

    function createMails(clock) {
        var now = clock || function () { return Date.now(); };
        var mails = [];
        var listeners = [];
        var serial = 0;

        function changed() {
            listeners.slice().forEach(function (fn) { fn(); });
        }

        function find(id) {
            return mails.filter(function (m) { return m.id === id; })[0] || null;
        }

        function open(m) {
            return m.actions.length > 0 && !m.answer && !m.ended;
        }

        function actionsOf(actions) {
            return list(actions).filter(function (a) { return a && a.id; }).slice(0, 3).map(function (a) {
                return { id: String(a.id), label: text(a.label) || "OK", kind: a.kind || null, disabled: !!a.disabled, why: a.why || "", confirm: a.confirm || "", done: a.done || "" };
            });
        }

        function put(mail) {
            var id = String(mail.id || "mail-" + (++serial));
            var old = find(id);
            var at = mail.at || (old ? old.at : now());
            var m = old || { id: id, read: false, answer: null, ended: null, error: null, busy: false, armed: null, lines: [], actions: [], group: null };
            m.at = at;
            m.group = mail.group || m.group;
            m.subject = text(mail.subject) || m.subject || "The room";
            m.from = text(mail.from) || m.from || "Multiplayer Career";
            m.team = typeof mail.team === "number" ? mail.team : old ? m.team : null;
            if (mail.lines)
                m.lines = list(mail.lines).map(text).filter(Boolean);
            if (mail.Body)
                m.Body = mail.Body;
            if (mail.actions)
                m.actions = actionsOf(mail.actions);
            if (mail.onAction)
                m.onAction = mail.onAction;
            if (mail.read !== undefined)
                m.read = !!mail.read;
            if (!old) {
                mails.unshift(m);
                mails.sort(function (a, b) { return b.at - a.at; });
                while (mails.length > MAILS_KEPT) {
                    var drop = mails.filter(function (x) { return !open(x) && x !== m; }).pop();
                    if (!drop)
                        break;
                    mails.splice(mails.indexOf(drop), 1);
                }
            }
            changed();
            return m;
        }

        // Host changes come in bursts: they join the unread mail of the last minute instead of making another.
        function tell(event) {
            if (find(event.id))
                return;
            var at = event.at || now();
            var same = mails.filter(function (m) {
                return m.group && m.group === event.group && !m.read && Math.abs(at - m.last) < MAIL_BURST_MS;
            })[0];
            if (same) {
                if (same.lines.indexOf(event.text) < 0)
                    same.lines.push(event.text);
                same.last = Math.max(same.last, at);
                changed();
                return;
            }
            put({ id: event.id, group: event.group, subject: event.title, team: event.team, lines: [event.text], at: at, read: now() - at > OLD_MS }).last = at;
        }

        function finish(m, answer) {
            m.busy = false;
            m.armed = null;
            if (answer && answer.ok === false) {
                m.error = text(answer.reason) || "The room refused it.";
                return changed();
            }
            m.answer = m.sent;
            changed();
        }

        function press(id, actionId) {
            var m = find(id);
            var a = m && m.actions.filter(function (x) { return x.id === actionId; })[0];
            if (!a || a.disabled || m.busy || !open(m))
                return false;
            m.error = null;
            if (a.confirm && m.armed !== a.id) {
                m.armed = a.id;
                changed();
                return false;
            }
            m.busy = true;
            m.sent = a.done || "Answered: " + a.label + ".";
            changed();
            var sent;
            try {
                sent = m.onAction ? m.onAction(a.id) : null;
            } catch (e) {
                sent = { ok: false, reason: e && e.message };
            }
            Promise.resolve(sent).then(function (r) { finish(m, r); }, function (e) { finish(m, { ok: false, reason: e && e.message }); });
            return true;
        }

        return {
            put: put,
            tell: tell,
            press: press,
            find: find,
            open: open,
            list: function () { return mails.slice(); },
            read: function (id) {
                var m = find(id);
                if (!m || m.read)
                    return;
                m.read = true;
                changed();
            },
            end: function (id, why) {
                var m = find(id);
                if (!m || m.ended || m.answer || m.busy)
                    return;
                m.ended = text(why) || "This is no longer open.";
                m.armed = null;
                changed();
            },
            counts: function () {
                var asks = mails.filter(open).length;
                return { asks: asks, unread: mails.filter(function (m) { return !m.read || open(m); }).length };
            },
            onChange: function (fn) {
                listeners.push(fn);
                return function () { listeners = listeners.filter(function (x) { return x !== fn; }); };
            },
            clear: function () {
                mails = [];
                changed();
            }
        };
    }

    // The tab keeps the game's own mark when the career needs an answer or attention; ours is added to the rest.
    function badge(props, career, ours) {
        if (!ours.unread)
            return props;
        var must = Number(career.unrespondedCountDilemma) > 0;
        var look = Number(career.unreadCountAttention) > 0;
        if (must || (look && !ours.asks))
            return Object.assign({}, props, { showNotification: true });
        if (ours.asks)
            return Object.assign({}, props, { showNotification: true, notificationLabel: "!", modifiers: "" });
        return Object.assign({}, props, { showNotification: true, notificationLabel: String((Number(career.unreadCount) || 0) + ours.unread) });
    }

    // The career's own mail always comes first: a mail the game opens, or one that holds the day.
    function folderFor(context, blocked, asks) {
        return !(context && context.length) && !blocked && asks > 0 ? "room" : "career";
    }

    function ago(at, now) {
        var min = Math.floor(Math.max(0, now - at) / 60000);
        if (min < 1)
            return "Now";
        if (min < 60)
            return min + " min ago";
        return min < 1440 ? Math.floor(min / 60) + " h ago" : Math.floor(min / 1440) + " d ago";
    }

    var mails = createMails();
    var current = null;

    // showMail({ id, subject, from, team, lines or Body, actions, onAction }) puts one mail in the inbox. Offers are shown by deals, not here.
    // The same id again changes it; close(why) ends it when it was answered elsewhere or ran out.
    function showMail(mail) {
        var known = !!(mail && mail.id !== undefined && mails.find(String(mail.id)));
        var m = mails.put(mail || {});
        if (!known && current)
            current.arrived(m);
        return {
            id: m.id,
            update: function (next) { mails.put(Object.assign({}, next, { id: m.id })); },
            close: function (why) { mails.end(m.id, why); }
        };
    }

    var actionListeners = [];
    var toastSerial = 0;
    var notify = Object.freeze({
        show: function (o) {
            var e = fromNotify(o);
            var id = o && o.id !== undefined && o.id !== null && String(o.id) !== "" ? String(o.id) : "toast-" + (++toastSerial);
            if (e.place !== MAIL) {
                if (current && e.text)
                    current.tell(e);
                return id;
            }
            showMail({
                id: id, subject: e.title, team: e.team, lines: e.text ? [e.text] : [],
                actions: e.actions.map(function (a) {
                    return { id: a.id, label: a.label, kind: a.id === "decline" ? "quiet" : null, confirm: a.id === "accept" ? "Accept for sure?" : "" };
                }),
                onAction: function (action) { actionListeners.slice().forEach(function (fn) { fn(id, action); }); }
            });
            return id;
        },
        dismiss: function (id) { mails.end(String(id)); },
        onAction: function (fn) {
            if (typeof fn !== "function")
                return function () { };
            actionListeners.push(fn);
            return function () { actionListeners = actionListeners.filter(function (x) { return x !== fn; }); };
        }
    });

    function buildLine(std) {
        return class RoomLine extends std.preact.Component {
            componentDidMount() {
                Motion.enter(this.base, "drop", { sound: false });
            }

            componentWillUnmount() {
                if (this.base)
                    Motion.stop(this.base);
            }

            render(props) {
                var e = props.event;
                return std.h("div", { className: "f1m-inbox-line" },
                    e.team ? std.h(Kit.TeamMark, { team: e.team, size: "s" }) : null,
                    std.h(Kit.Text, { size: "l" }, lineText(e)));
            }
        };
    }

    function buildSwitch(std, parts, view) {
        return function Folders(props) {
            var h = std.h;
            if (view.broken)
                return null;
            var n = mails.counts().unread;
            var word = function (id, label, count) {
                return h("div", { key: id, className: Kit.cls("f1m-inbox-folder", props.folder === id && "f1m-inbox-folder-on"), onClick: function () { props.onFolder(id); } },
                    h("div", { className: "f1m-inbox-folder-word" }, label),
                    count ? h("div", { className: "f1m-inbox-folder-count" }, String(count)) : null);
            };
            return h("div", { className: "f1m-inbox-folders" },
                h("div", { className: "f1m-inbox-folders-in" },
                    h("div", { className: "f1m-inbox-folders-words" }, word("career", "Career"), word("room", "Room", n)),
                    h(Kit.Rule, { at: props.folder === "room" ? 1 : 0, of: 2 })),
                parts.icon ? h(parts.icon, { rootClassName: "f1m-inbox-folders-key", inputName: parts.inputs.Thumb_Right_Press }) : null);
        };
    }

    function buildRoom(std, parts, Folders, view) {
        var h = std.h;

        class RoomInbox extends std.preact.Component {
            constructor(props) {
                super(props);
                this.nextKey = Symbol("f1m-inbox-next");
                this.pane = null;
                this.shown = null;
                this.setPane = function (el) { this.pane = el; }.bind(this);
                this.select = function (id) {
                    view.selected = id;
                    mails.read(id);
                    this.forceUpdate();
                }.bind(this);
            }

            componentWillMount() {
                var all = mails.list();
                var first = all.filter(mails.open)[0] || all[0];
                view.selected = first ? first.id : null;
            }

            componentDidMount() {
                this.off = mails.onChange(this.forceUpdate.bind(this, undefined));
                if (view.selected)
                    mails.read(view.selected);
                this.componentDidUpdate();
            }

            componentDidUpdate() {
                if (!view.selected || this.shown === view.selected)
                    return;
                this.shown = view.selected;
                Motion.enter(this.pane, "fade", { sound: false });
            }

            componentWillUnmount() {
                if (this.off)
                    this.off();
                if (this.pane)
                    Motion.stop(this.pane);
            }

            move(by) {
                var all = mails.list();
                var at = all.map(function (m) { return m.id; }).indexOf(view.selected);
                var to = all[Math.max(0, Math.min(all.length - 1, at + by))];
                if (to && to.id !== view.selected)
                    this.select(to.id);
            }

            handleInput(e) {
                if (!e.button || !e.button.isPressed())
                    return false;
                var next = parts.focus.getFocusable(this.nextKey);
                if (next && next.handleInput(e))
                    return true;
                if (e.inputName === parts.inputs.Up || e.inputName === parts.inputs.Down) {
                    this.move(e.inputName === parts.inputs.Up ? -1 : 1);
                    return true;
                }
                return false;
            }

            mail(m) {
                var now = Date.now();
                var over = !mails.open(m);
                return h("div", { className: "f1m-inbox-mail", ref: this.setPane },
                    h(Kit.Title, { size: m.subject.length > 40 ? "m" : "l", team: m.team, over: m.from + ", " + ago(m.at, now).toLowerCase() }, m.subject),
                    h(Kit.Rule, { team: m.team }),
                    h("div", { className: "f1m-inbox-body" },
                        m.Body ? h(m.Body, { std: std, mail: m }) : m.lines.map(function (l, i) { return h(Kit.Text, { key: "l" + i, size: "l", className: "f1m-inbox-text" }, l); })),
                    m.error ? h(Kit.State, { tone: "lost", icon: true, text: m.error }) : null,
                    m.answer ? h(Kit.State, { tone: "ready", icon: true, text: m.answer }) : null,
                    m.ended ? h(Kit.State, { tone: "idle", text: m.ended }) : null,
                    over ? null : h("div", { className: "f1m-inbox-actions" }, m.actions.map(function (a, i) {
                        return h(Kit.Button, {
                            key: m.id + a.id, focus: true, defaultFocus: i === 0, disabled: a.disabled || m.busy, why: a.why,
                            kind: a.kind || (i === 0 ? "main" : "quiet"), label: m.armed === a.id ? a.confirm : a.label,
                            onSelect: function () { mails.press(m.id, a.id); }
                        });
                    })));
            }

            render() {
                try {
                    return this.draw();
                } catch (e) {
                    view.fail(e);
                    return h("div", null);
                }
            }

            draw() {
                var self = this;
                var now = Date.now();
                var all = mails.list();
                var chosen = mails.find(view.selected) || all[0] || null;
                var rows = all.map(function (m) {
                    var ask = mails.open(m);
                    return h(Kit.Row, {
                        key: m.id, userData: m.id, team: m.team, title: m.subject, note: m.from + ", " + ago(m.at, now).toLowerCase(), selected: m === chosen, dim: m.read && !ask && m !== chosen,
                        state: ask ? "waiting" : "live", stateText: ask ? "Answer" : m.read ? undefined : "New", onSelect: self.select
                    });
                });
                return h("div", null,
                    h("div", { className: "Inbox_root" },
                        h(parts.header, { modifiers: "sideBarVisible", breadcrumbs: [{ label: "Inbox", descr: "Mail from your room" }] }),
                        h("div", { className: "Inbox_content" },
                            h("div", { className: "Inbox_hContent" },
                                h("div", { className: "f1m-inbox-list" }, rows.length ? rows : h(Kit.Text, { dim: true }, "No room mail yet. Offers and changes to your career arrive here.")),
                                chosen ? this.mail(chosen) : null))),
                    view.blocked()
                        ? h("div", { className: "f1m-inbox-career" }, h(Kit.Button, { label: "Career mail needs you", icon: "mail", onSelect: function () { view.set("career"); } }))
                        : h(parts.next, { manualFocusKey: this.nextKey, focusable: false }),
                    h(Folders, { folder: "room", onFolder: view.set }));
            }
        }

        return RoomInbox;
    }

    function mount(std, store) {
        var stopped = false;
        var release = Kit.use ? Kit.use(std) : function () { };
        var native = Native.create(std);
        var hub = !!(std.screen && std.screen.view === "TeamManagement");
        var queue = createQueue();
        var parts = null;
        var service = null;
        var timer = null;
        var line = null;
        var cleanup = [];
        var Line = buildLine(std);
        var seen = {};
        var last = store.get();
        var tabWrap = null;
        var boxWrap = null;
        var innerWrap = null;
        var atInbox = false;

        function career(prop) {
            return hub && std.game.data ? Number(std.game.data.get(["Mail"], prop)) || 0 : 0;
        }

        var view = {
            folder: "career",
            selected: null,
            owner: null,
            context: null,
            broken: false,
            fail: function (e) {
                if (view.broken)
                    return;
                view.broken = true;
                std.log.error("room inbox: the room folder failed, back to the career's mail", e);
                std.after(0, function () { view.set("career"); });
            },
            blocked: function () { return career("unrespondedCountDilemma") > 0 || career("unreadCountAttention") > 0; },
            set: function (folder) {
                if (stopped || !parts || view.folder === folder || (folder === "room" && view.broken))
                    return;
                view.folder = folder;
                if (boxWrap)
                    boxWrap.redraw();
            }
        };

        function dropLine() {
            if (line)
                line.remove();
            line = null;
        }

        function later(ms, fn) {
            timer = std.after(ms, function () {
                timer = null;
                fn();
            });
        }

        function showLine(e, ms) {
            line = std.ui.mount(hub ? "hub.top" : "raceweekend.top", Line, { event: e }, { live: false });
            later(ms, function () {
                var el = line && line.element && line.element.firstChild;
                if (el)
                    Motion.leave(el, "drop");
                later(220, function () {
                    dropLine();
                    pump();
                });
            });
        }

        function pump() {
            if (stopped || timer)
                return;
            var step = queue.next(Date.now());
            if (!step)
                return;
            if (step.wait)
                return later(step.wait + 10, pump);
            var e = step.event;
            if (e.place === NOTE && service) {
                try {
                    var ms = noteMs(e);
                    service.show(e.title, STATUS[e.tone], "img/icons/" + e.icon + ".svg", undefined, { description: noteText(e) }, { duration: ms });
                    return later(ms + TOAST_OUT_MS, pump);
                } catch (x) {
                    service = null;
                    std.log.warn("room inbox: the game's toast failed, showing a line", x);
                }
            }
            showLine(e.place === NOTE ? Object.assign({}, e, { text: noteText(e) }) : e, e.place === NOTE ? noteMs(e) : LINE_MS);
        }

        function tell(e) {
            if (stopped || !e)
                return;
            if (e.place === MAIL && parts)
                return mails.tell(e);
            queue.add(e.place === MAIL ? Object.assign({}, e, { place: NOTE, tone: "live", icon: "inbox" }) : e, Date.now());
            pump();
        }

        function arrived(m) {
            if (!parts && m.actions.length)
                tell({ place: NOTE, group: "mail", title: m.subject, text: hub ? "Open the room page to answer." : "It waits in your inbox until after the session.", tone: "live", icon: "inbox", team: m.team });
        }

        function readNotices(notices, first) {
            list(notices).slice().sort(function (a, b) { return a.at - b.at; }).forEach(function (n) {
                if (!n || seen[n.id])
                    return;
                seen[n.id] = true;
                var e = fromNotice(n, store.get(), hub);
                if (e && (!first || (e.place === MAIL && hub)))
                    tell(e);
            });
        }

        function redraw() {
            if (tabWrap)
                tabWrap.redraw();
            if (boxWrap && atInbox && view.folder === "career")
                innerWrap.redraw();
        }

        function wrapInbox() {
            var Folders = buildSwitch(std, parts, view);
            var Room = buildRoom(std, parts, Folders, view);
            boxWrap = native.wrap(INBOX, "Inbox", {
                render: function (stock, at) {
                    var context = at.props.context;
                    if (view.owner !== at.self) {
                        view.owner = at.self;
                        view.folder = view.broken ? "career" : folderFor(context, view.blocked(), mails.counts().asks);
                    } else if (context && context !== view.context)
                        view.folder = "career";
                    view.context = context;
                    return view.folder === "room" ? std.h(Room, {}) : stock;
                }
            });
            innerWrap = native.wrap(INBOX, "Inbox", {
                inner: true,
                render: function (stock) {
                    return Native.append(stock, std.h(Folders, { key: "f1m-inbox-folders", folder: "career", onFolder: view.set }));
                }
            });
            tabWrap = native.wrap("project/modules/inbox/InboxNavTab", "InboxNavTab", {
                render: function (stock, at) {
                    return Object.assign({}, stock, { attributes: badge(stock.attributes || {}, at.state, mails.counts()) });
                }
            });
            native.watchScreen(function (at) { atInbox = at.name === "Inbox"; });
            var onInput = function (e) {
                if (stopped || !atInbox || !e || e.inputName !== parts.inputs.Thumb_Right_Press || !e.button || !e.button.isPressed() || native.dialogOpen())
                    return false;
                view.set(view.folder === "room" ? "career" : "room");
                return true;
            };
            parts.focus.onUnhandledInput.add(onInput);
            cleanup.push(function () { parts.focus.onUnhandledInput.remove(onInput); });
            ["unrespondedCountDilemma", "unreadCountAttention"].forEach(function (prop) {
                var watch = std.game.data.watch(["Mail"], prop, function () {
                    if (atInbox && view.folder === "room")
                        boxWrap.redraw();
                });
                cleanup.push(function () { watch.remove(); });
            });
        }

        function load() {
            var wanted = hub ? Object.keys(MODULES) : [];
            return Promise.all([std.game.require(SERVICE), hub ? std.game.require(ICON) : null].concat(wanted.map(function (k) { return std.game.require(MODULES[k][0]); }))).then(function (found) {
                if (stopped)
                    return;
                service = found[0] && typeof found[0].show === "function" ? found[0] : null;
                var whole = hub && wanted.every(function (k, i) { return found[i + 2] && found[i + 2][MODULES[k][1]]; });
                if (whole) {
                    parts = {
                        header: found[2].TeamManagementHeader, next: found[3].ContinueButtonContainer, focus: found[4],
                        inputs: found[5].InputName, icon: found[1] && found[1].ControllerExclusiveInputIcon
                    };
                    wrapInbox();
                } else if (hub)
                    std.log.warn("room inbox: the game's inbox is not the one we know, room mail shows as toasts");
            });
        }

        current = { tell: tell, arrived: arrived };
        cleanup.push(mails.onChange(redraw));
        load().then(null, function (e) { std.log.error("room inbox: " + e); }).then(function () {
            if (stopped)
                return;
            readNotices((store.get() || {}).notices, true);
            mails.list().forEach(arrived);
            cleanup.push(store.watch(function (s) { return s && s.notices; }, function (notices) { readNotices(notices, false); }));
            cleanup.push(store.watch(function (s) { return s && s.live && s.live.members; }, function (members) {
                if (!members)
                    return;
                var now = store.get();
                changes(last, now).filter(function (e) { return told(e, hub); }).forEach(tell);
                last = now;
            }));
        });

        return function () {
            if (stopped)
                return;
            stopped = true;
            current = null;
            view.folder = "career";
            cleanup.forEach(function (fn) { fn(); });
            if (timer)
                timer.remove();
            queue.clear();
            dropLine();
            native.remove();
            mails.clear();
            release();
        };
    }

    return {
        id: "inbox",
        covers: ["toasts"],
        model: {
            KINDS: KINDS, fromNotice: fromNotice, fromNotify: fromNotify, changes: changes, told: told, createQueue: createQueue,
            createMails: createMails, badge: badge, folderFor: folderFor, lineText: lineText, noteText: noteText, noteMs: noteMs, names: names, ago: ago
        },
        showMail: showMail,
        notify: notify,
        mount: mount
    };
});
