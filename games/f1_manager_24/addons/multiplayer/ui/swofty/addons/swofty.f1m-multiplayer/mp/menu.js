define(["./kit", "./motion"], function (Kit, Motion) {
    "use strict";

    var MODULES = {
        MainMenu: "project/modules/frontend/components/MainMenu",
        Tile: "project/modules/frontend/components/FrontendTextureButton",
        Texture: "project/components/Texture",
        TrackUtil: "project/utils/TrackUtil",
        Saves: "project/modules/loadSave/LoadSaveUtil",
        Text: "common/core/Localisation"
    };
    var SAVES = ["Save", "Saves"];
    var SLOT = /^[A-Za-z0-9_-]{1,32}$/;
    var AUTOSAVE = /^autosave$/i;
    var PICTURE = "Frontend/CreateASeason_TeamLineup";
    var ROOMY = 6;
    var PLAY_AGAIN = "Close the game, then press Play on the room page.";

    function list(v) {
        return Array.isArray(v) ? v : [];
    }

    function names(all) {
        return all.length < 3 ? all.join(" and ") : all.slice(0, -1).join(", ") + " and " + all[all.length - 1];
    }

    // The room may name its save by file. The game knows it by the name alone.
    function slotOf(state) {
        var file = String((state && ((state.room && state.room.slot) || (state.launch && state.launch.slot))) || "").split(/[\\/]/).pop().replace(/\.sav$/i, "");
        return SLOT.test(file) ? file : null;
    }

    function hasCareer(state) {
        var room = state.room;
        return !!(slotOf(state) || room.career || Number(room.version) > 0 || (state.live && state.live.day));
    }

    // A date as the game stores it: day, month and year are its fifth to seventh parts.
    function isoDay(date) {
        var y = date && Number(date[6]);
        var m = date && Number(date[5]);
        var d = date && Number(date[4]);
        if (!(y > 0 && m > 0 && d > 0))
            return null;
        return ("000" + y).slice(-4) + "-" + ("0" + m).slice(-2) + "-" + ("0" + d).slice(-2);
    }

    function teamName(room, id) {
        if (typeof id !== "number" || id < 1)
            return "No team yet";
        return (room.team_names && room.team_names[id]) || "Team " + id;
    }

    function condition(m) {
        if (m.spectator)
            return { tone: "idle", text: "Spectating" };
        if (!m.connected)
            return { tone: "idle", text: "Away" };
        if (m.blocked || (m.live && list(m.live.missing).length))
            return { tone: "lost", text: "Can't play" };
        return m.ready ? { tone: "ready", text: "Ready" } : { tone: "text", text: "In the room" };
    }

    function people(state) {
        var room = state && state.room;
        if (!room)
            return [];
        var live = state.live;
        if (live && list(live.members).length)
            return live.members.map(function (m) {
                var c = condition(m);
                return { id: String(m.id), name: m.name || "Player", team: m.team, teamName: m.spectator ? "" : teamName(room, m.team),
                    host: !!m.host, me: m.id === live.me, away: !m.connected, tone: c.tone, text: c.text };
            });
        return list(room.members).map(function (s) {
            return { id: String(s.user), name: s.name || "Player", team: s.team, teamName: teamName(room, s.team),
                host: !!s.host, me: s.user === room.user, away: false, tone: null, text: "" };
        });
    }

    function hostName(state) {
        var h = people(state).filter(function (p) { return p.host; })[0];
        return h ? h.name : "the host";
    }

    function isHost(state) {
        var me = people(state).filter(function (p) { return p.me; })[0];
        return me ? me.host : !!(state.room && state.room.host);
    }

    // What the room waits for, in one line and at most one more.
    function waits(state) {
        var link = state.link || {};
        var live = state.live;
        var host = isHost(state);
        if (link.state === "closed")
            return { tone: "lost", title: "The room is gone", text: "" };
        if (link.state === "down")
            return { tone: "warning", title: "Reconnecting to the room", text: "" };
        if (!live) {
            if (!hasCareer(state) && !host)
                return { tone: "waiting", title: "Waiting for " + hostName(state), text: "They start the career." };
            return { tone: "text", title: "The career isn't open yet", text: "" };
        }
        if (live.host_left)
            return { tone: "warning", title: hostName(state) + " left", text: "The room waits for them to come back." };
        if (live.paused)
            return { tone: "warning", title: "Waiting for " + (live.paused.name || "a player"), text: "Their game can't play the room yet." };
        if (live.not_live)
            return host ? { tone: "waiting", title: "Waiting for you", text: "Everyone plays once your career is open." }
                : { tone: "waiting", title: "Waiting for " + hostName(state), text: "Everyone plays once their career is open." };
        var gate = live.race && live.race.gate;
        if (live.race && live.race.session && !gate)
            return { tone: "live", title: live.race.session + " is running", text: "" };
        if (!gate && live.day && live.day.advancing)
            return { tone: "live", title: "The day is moving on", text: "" };
        var ids = list(gate ? gate.waiting_for : live.day && live.day.waiting_for);
        var who = list(live.members).filter(function (m) { return ids.indexOf(m.id) >= 0; });
        if (who.length) {
            var others = who.filter(function (m) { return m.id !== live.me; }).map(function (m) { return m.name; });
            return { tone: "waiting", title: "Waiting for " + names((others.length < who.length ? ["you"] : []).concat(others)),
                text: gate ? "Then the session starts." : "Then the day moves on." };
        }
        if (gate || live.day)
            return { tone: "ready", title: "Everyone is ready", text: "" };
        return { tone: "text", title: "The career isn't open yet", text: "" };
    }

    // The one thing this player can do now. `save` is what the game's own save list says about the room's save.
    function step(state, save, more) {
        var o = more || {};
        var host = isHost(state);
        var launch = state.launch || null;
        var create = !!(launch && launch.action === "create");
        var stay = function (tone, label, detail) { return { can: false, tone: tone, label: label, detail: detail || "" }; };
        if (state.link && state.link.state === "closed")
            return stay("lost", "Open or join the room again in the launcher", "");
        if (o.opening || (launch && (launch.state === "pending" || launch.state === "opening")))
            return stay("waiting", create ? "Starting the career" : "Opening the career", "Nothing to press.");
        var failure = o.failure || (launch && launch.state === "failed" ? launch.why || "The career didn't open." : "");
        if (create && failure)
            return { can: !!o.canOpen, tone: "warning", label: o.canOpen ? "Try again" : PLAY_AGAIN, detail: failure };
        if (!hasCareer(state))
            return host ? stay("waiting", "Start the career from the room page in the launcher", "")
                : stay("waiting", "Wait for " + hostName(state) + " to start the career", "");
        if (save && save.found === false)
            return stay("warning", "The room's career isn't in your saves", PLAY_AGAIN);
        var today = state.live && state.live.day && state.live.day.date;
        if (host && save && save.day && today && save.day < today)
            return stay("warning", "Your save is behind the room", PLAY_AGAIN);
        var when = (save && save.label) || "";
        if (!o.canOpen)
            return stay("waiting", "The career opens by itself", when ? "If it doesn't, pick this one in Load Career: " + when : "");
        if (failure)
            return { can: true, tone: "warning", label: "Try again", detail: failure };
        return { can: true, tone: "ready", label: "Continue the career", detail: when };
    }

    function otherSaves(slot, continues, hasSave) {
        if (!hasSave)
            return "Not part of the room";
        if (!slot)
            return "Other careers. The room's opens above";
        if (continues === slot)
            return "Continue opens the room's career too";
        if (continues && AUTOSAVE.test(continues))
            return "Continue opens your last autosave, not the room's save";
        return "Other careers, not the room's";
    }

    function find(vnode, test, depth) {
        if (!vnode || typeof vnode !== "object" || depth > 12)
            return null;
        if (vnode.attributes && test(vnode.attributes))
            return vnode;
        var kids = list(vnode.children);
        for (var i = 0; i < kids.length; i++) {
            var hit = find(kids[i], test, depth + 1);
            if (hit)
                return hit;
        }
        return null;
    }

    function hasClass(attrs, key, name) {
        return typeof attrs[key] === "string" && (" " + attrs[key] + " ").indexOf(" " + name + " ") >= 0;
    }

    function byClass(tree, key, name) {
        return find(tree, function (a) { return hasClass(a, key, name); }, 0);
    }

    // Puts the room's parts into the menu the game just drew. All or nothing: a menu that isn't the known one stays as it is.
    function place(tree, parts) {
        var content = byClass(tree, "rootClassName", "MainMenu_content");
        var buttons = content && byClass(content, "className", "mainButtons");
        var right = content && byClass(content, "className", "MainMenu_rightBox");
        var at = tree && tree.attributes && hasClass(tree.attributes, "className", "MainMenu_root") ? list(tree.children).indexOf(content) : -1;
        if (at < 0 || !buttons || !right || !list(buttons.children).length || !Array.isArray(right.children))
            return false;
        var news = right.children.findIndex(function (c) { return !!(c && c.attributes && c.attributes.rootClassName === "MainMenu_carousel"); });
        tree.attributes.className += " f1m-menu-on";
        tree.children = tree.children.slice(0, at).concat([parts.picture], tree.children.slice(at));
        buttons.children = [parts.entry, parts.other].concat(buttons.children);
        right.children = [parts.room].concat(right.children.filter(function (_, i) { return i !== news; }));
        return true;
    }

    function innerOf(Wrapper) {
        var vnode = Wrapper.prototype.render.call({ _focusKey: Symbol("f1m-menu") }, {}, {});
        return vnode && typeof vnode.nodeName === "function" && typeof vnode.nodeName.prototype.render === "function" ? vnode.nodeName : null;
    }

    function readSave(data, slot, m) {
        var out = { found: null, label: "", day: null, track: 0, continues: null };
        var at = function (key, prop) { return data.get(SAVES.concat(String(key)), prop); };
        var next = data.get(SAVES, "continueSlotName");
        if (next !== undefined && next !== null && next !== "")
            out.continues = String(at(next, "slotName") || next);
        if (!slot)
            return out;
        var keys = [slot].concat(list(data.children(SAVES, { prop: "slotName", limit: 64 })));
        var key = keys.filter(function (k) { return String(at(k, "slotName") || "") === slot; })[0];
        if (key === undefined) {
            out.found = keys.length > 1 ? false : null;
            return out;
        }
        out.found = true;
        out.day = isoDay(at(key, "day"));
        out.track = Number(at(key, "trackID")) || 0;
        if (m.Saves && m.Text)
            out.label = String(m.Text.translate(m.Saves.getSaveDateAndTime(SAVES.concat(String(key)))) || "");
        return out;
    }

    function roomPanel(std, store) {
        var h = Kit.h;
        var view = function (state) {
            return JSON.stringify(state && state.room ? { people: people(state), waits: waits(state) } : null);
        };

        class RoomPanel extends std.preact.Component {
            constructor(props) {
                super(props);
                this.state = { view: view(store.get()) };
                this.rows = {};
                this.keep = {};
                this.head = null;
                this.setHead = (el) => { this.head = el; };
            }
            componentDidMount() {
                this.off = store.watch(view, (next) => { this.setState({ view: next }); });
                Motion.enter(this.head, "fade", { sound: false });
                Object.keys(this.rows).forEach((id, i) => { Motion.enter(this.rows[id], "right", { order: i, sound: false }); });
                this.seen = Object.keys(this.rows);
            }
            componentDidUpdate(props, old) {
                if (old.view === this.state.view || !this.seen)
                    return;
                var was = JSON.parse(old.view);
                var now = JSON.parse(this.state.view);
                var ids = now ? now.people.map(function (p) { return p.id; }) : [];
                ids.forEach((id) => {
                    if (this.seen.indexOf(id) < 0 && this.rows[id])
                        Motion.enter(this.rows[id], "join");
                });
                this.seen = ids;
                if (was && now && was.waits.title !== now.waits.title)
                    Motion.enter(this.head, "rise", { sound: false });
            }
            componentWillUnmount() {
                if (this.off)
                    this.off();
                this.off = null;
                if (this.base)
                    Motion.stop(this.base);
            }
            rowRef(id) {
                return this.keep[id] || (this.keep[id] = (el) => {
                    if (el)
                        this.rows[id] = el;
                    else
                        delete this.rows[id];
                });
            }
            render() {
                var v = JSON.parse(this.state.view);
                if (!v)
                    return h("div", { className: "f1m-menu-room" });
                var roomy = v.people.length <= ROOMY;
                return h("div", { className: "f1m-menu-room" },
                    h("div", { className: "f1m-menu-waits", ref: this.setHead },
                        h(Kit.Title, { size: "m", tone: v.waits.tone, text: v.waits.title, sub: v.waits.text })),
                    h("div", { className: "f1m-menu-people" }, v.people.map((p) => h(Kit.Row, {
                        key: p.id, size: "s", team: p.team, elRef: this.rowRef(p.id),
                        lead: h(Kit.TeamMark, { team: p.team, size: "s" }),
                        title: h(Kit.PlayerName, { name: p.name, me: p.me, host: p.host, away: p.away, size: "s" }),
                        note: roomy ? p.teamName : "",
                        end: roomy || p.away || p.tone === "lost" ? null : h(Kit.Text, { size: "s", dim: true }, p.teamName),
                        state: p.tone, stateText: roomy || p.away || p.tone === "lost" ? p.text : ""
                    }))));
            }
        }
        return RoomPanel;
    }

    function mount(std, store, act) {
        if (!std.screen || std.screen.view !== "Frontend" || !std.game || typeof std.game.require !== "function")
            return function () { };
        var h = Kit.h;
        var release = Kit.use(std);
        var off = false;
        var m = {};
        var Inner = null;
        var original = null;
        var patched = null;
        var warned = false;
        var opening = false;
        var failure = "";
        var save = null;
        var subs = [];
        var Panel = null;
        var canOpen = !!act && typeof act.openCareer === "function";

        function warn(what, e) {
            if (!warned)
                std.log.warn("multiplayer menu: " + what + (e ? ": " + ((e && e.message) || e) : ""));
            warned = true;
        }

        function read() {
            var state = store.get();
            try {
                save = readSave(std.game.data, slotOf(state), m);
            } catch (e) {
                save = null;
                warn("the game's save list can't be read", e);
            }
        }

        function now(state) {
            return step(state, save, { opening: opening, failure: failure, canOpen: canOpen });
        }

        function redraw() {
            var root = document.querySelector(".MainMenu_root");
            for (var c = root && root._component, i = 0; c && i < 10; c = c._component, i++)
                if (c instanceof Inner) {
                    c.forceUpdate();
                    return;
                }
        }

        function open() {
            var state = store.get();
            if (off || opening || !state || !state.room || !now(state).can)
                return;
            opening = true;
            failure = "";
            redraw();
            var done = function (r) {
                opening = false;
                failure = r && r.ok ? "" : (r && r.reason) || "The career didn't open.";
                if (!off)
                    redraw();
            };
            Promise.resolve().then(function () { return act.openCareer({ slot: slotOf(state) }); })
                .then(done, function (e) { done({ ok: false, reason: e && e.message }); });
        }

        function show(el) {
            if (el)
                Motion.enter(el, "fade", { sound: false });
        }

        function picture() {
            var track = save && save.track > 0 && m.TrackUtil ? m.TrackUtil.getTextureURLForTrackImage(save.track) : null;
            return track || PICTURE;
        }

        function entry(state) {
            var room = state.room;
            var s = now(state);
            var live = state.live;
            var me = people(state).filter(function (p) { return p.me; })[0];
            var day = live && live.day && live.day.season ? "Season " + live.day.season : "";
            return h(m.Tile, {
                key: "f1m-menu-entry", rootClassName: "f1m-menu-entry", label: "", texture: picture(), modifiers: "noBackground noSlashes",
                outcome: "newCareer", defaultFocus: true, disabled: !s.can, onSelect: s.can ? open : undefined
            }, h("div", { className: "f1m-menu-entry-body" },
                h("div", { className: "f1m-menu-entry-words" },
                    h(Kit.Title, { size: "l", over: [room.name, "Code " + room.code, day].filter(Boolean).join("   "), text: "Multiplayer Career" }),
                    h("div", { className: "f1m-menu-step" }, h(Kit.State, { tone: s.tone, text: s.label })),
                    h(Kit.Text, { size: "s", className: "f1m-menu-detail" }, s.detail)),
                h(Kit.TeamMark, { team: me ? me.team : room.team, size: "l" })),
            h("div", { className: "f1m-menu-line" }, h("div", { className: "f1m-menu-line-fill" })));
        }

        function draw(tree, menu) {
            var state = store.get();
            if (!state || !state.room)
                return;
            place(tree, {
                picture: h("div", { key: "f1m-menu-picture", className: "f1m-menu-picture", ref: show },
                    h(m.Texture, { rootClassName: "f1m-menu-photo", src: picture() }),
                    h("div", { className: "f1m-menu-shade" })),
                entry: entry(state),
                other: h("div", { key: "f1m-menu-other", className: "f1m-menu-other" },
                    otherSaves(slotOf(state), save && save.continues, !!(menu.state && menu.state.currentSaveCtx))),
                room: h(Panel, { key: "f1m-menu-room" })
            });
        }

        function patch() {
            original = Inner.prototype.render;
            patched = function () {
                var tree = original.apply(this, arguments);
                if (off)
                    return tree;
                try {
                    draw(tree, this);
                } catch (e) {
                    warn("the room can't be drawn", e);
                }
                return tree;
            };
            patched.__swofty = original.__swofty;
            Inner.prototype.render = patched;
        }

        function start() {
            Panel = roomPanel(std, store);
            read();
            patch();
            var watched = std.game.data.watch(SAVES, "continueSlotName", function () {
                read();
                redraw();
            }, { immediate: false });
            subs.push(function () { watched.remove(); });
            subs.push(store.watch(slotOf, function () {
                failure = "";
                read();
                redraw();
            }));
            subs.push(store.watch(function (s) {
                return s && s.room ? JSON.stringify([s.room.name, s.room.code, now(s), people(s).filter(function (p) { return p.me; }), s.live && s.live.day && s.live.day.season]) : null;
            }, redraw));
            redraw();
        }

        var ids = Object.keys(MODULES);
        Promise.all(ids.map(function (id) { return std.game.require(MODULES[id]); })).then(function (loaded) {
            if (off)
                return;
            ids.forEach(function (id, i) { m[id] = loaded[i]; });
            m.Tile = m.Tile && m.Tile.FrontendTextureButton;
            m.Texture = m.Texture && m.Texture.Texture;
            Inner = m.MainMenu && m.MainMenu.MainMenu ? innerOf(m.MainMenu.MainMenu) : null;
            if (!Inner || !m.Tile || !m.Texture)
                return warn("this version's main menu isn't the known one");
            start();
        }).then(null, function (e) { warn("it can't start", e); });

        return function () {
            if (off)
                return;
            off = true;
            subs.forEach(function (stop) { stop(); });
            subs = [];
            if (Inner && patched) {
                if (Inner.prototype.render === patched)
                    Inner.prototype.render = original;
                try {
                    redraw();
                } catch (e) {
                    warn("the game's menu can't be put back", e);
                }
            }
            release();
        };
    }

    return {
        id: "menu",
        model: { slotOf: slotOf, isoDay: isoDay, people: people, waits: waits, step: step, otherSaves: otherSaves, place: place, readSave: readSave },
        mount: mount
    };
});
