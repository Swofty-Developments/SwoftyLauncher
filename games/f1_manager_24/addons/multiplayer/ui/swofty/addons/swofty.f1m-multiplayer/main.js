define([], function () {
    "use strict";

    var POLL_MS = 3000;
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

    function teamName(room, id) {
        if (id === null || id === undefined)
            return "no team yet";
        var names = room.team_names || {};
        return names[id] || "Team " + id;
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

    function atMenu(std) {
        return !!(std.screen && std.screen.is && std.screen.is("mainmenu"));
    }

    function build(std) {
        var h = std.h;
        var Component = std.preact.Component;
        var bridge = String((std.options && std.options.bridge) || "").replace(/\/+$/, "");

        function MultiplayerPage(props) {
            Component.call(this, props);
            this.state = { doc: null, error: null, busy: false };
            this.inFlight = false;
            this.timer = null;
        }
        MultiplayerPage.prototype = Object.create(Component.prototype);
        MultiplayerPage.prototype.constructor = MultiplayerPage;

        MultiplayerPage.prototype.request = function (method, path, body) {
            var self = this;
            if (self.inFlight || !bridge)
                return;
            self.inFlight = true;
            var xhr = new XMLHttpRequest();
            xhr.open(method, bridge + path, true);
            xhr.timeout = 10000;
            var done = function (doc, error) {
                self.inFlight = false;
                if (self.timer === null)
                    return;
                self.setState({ doc: doc || self.state.doc, error: error, busy: false });
            };
            xhr.onload = function () {
                var doc = null;
                try {
                    doc = JSON.parse(xhr.responseText);
                } catch (e) {
                    doc = null;
                }
                if (xhr.status >= 200 && xhr.status < 300 && doc)
                    done(doc, null);
                else
                    done(null, (doc && doc.error) || "The launcher answered " + xhr.status + ".");
            };
            xhr.onerror = function () { done(null, "The launcher isn't answering. Keep it open while you play in a room."); };
            xhr.ontimeout = xhr.onerror;
            xhr.send(method === "POST" ? JSON.stringify(body || {}) : null);
        };

        MultiplayerPage.prototype.componentDidMount = function () {
            var self = this;
            self.timer = setInterval(function () { self.request("GET", "/state"); }, POLL_MS);
            self.request("GET", "/state");
        };

        MultiplayerPage.prototype.componentWillUnmount = function () {
            clearInterval(this.timer);
            this.timer = null;
        };

        MultiplayerPage.prototype.sync = function () {
            if (this.inFlight)
                return;
            this.setState({ busy: true });
            this.request("POST", "/sync", { screen: std.screen ? std.screen.current : null });
        };

        MultiplayerPage.prototype.render = function (props, state) {
            var self = this;
            if (!bridge)
                return h("div", { className: "f1m-mp" },
                    h("div", { className: "f1m-mp-note" }, "Start the game from the launcher while you are in a room: the launcher runs the room."));
            var doc = state.doc;
            var room = doc && doc.room;
            if (!room)
                return h("div", { className: "f1m-mp" },
                    state.error ? h("div", { className: "f1m-mp-error" }, state.error) : null,
                    h("div", { className: "f1m-mp-note" }, doc ? "You are in no room. Host or join one in the launcher." : "Asking the launcher..."));
            var seats = (room.members || []).map(function (s) {
                return h("div", { className: "f1m-mp-seat" },
                    h("span", { className: "f1m-mp-seat-name" }, s.name),
                    s.host ? h("span", { className: "f1m-mp-badge" }, "HOST") : null,
                    h("span", { className: "f1m-mp-seat-team" }, teamName(room, s.team)),
                    s.waiting ? h("span", { className: "f1m-mp-badge f1m-mp-badge-wait" }, "CHANGES WAITING") : null);
            });
            var busy = state.busy || doc.busy;
            var menu = atMenu(std);
            var why = doc.in_game || (menu ? null :
                "Sync here from the main menu, with no career loaded. While you play, the launcher sends what you save by itself.");
            var blocked = busy || !!why;
            return h("div", { className: "f1m-mp" },
                h("div", { className: "f1m-mp-code-label" }, "ROOM CODE"),
                h("div", { className: "f1m-mp-code" }, room.code),
                h("div", { className: "f1m-mp-role" },
                    (room.host ? "You host this career" : "You manage " + teamName(room, room.team)) +
                    (room.version ? " · version " + room.version : "")),
                h("div", { className: "f1m-mp-seats" }, seats.length ? seats : h("div", { className: "f1m-mp-note" }, "No players yet.")),
                h("div", { className: "f1m-mp-status" },
                    room.status ? room.status + (room.at ? " (" + ago(room.at) + ")" : "") : "Not synced yet."),
                h("div", { className: "f1m-mp-note" }, linkText(doc.link)),
                state.error ? h("div", { className: "f1m-mp-error" }, state.error) : null,
                h("button", {
                    className: "f1m-mp-sync" + (blocked ? " f1m-mp-sync-busy" : ""),
                    disabled: blocked,
                    onClick: function () { if (!blocked) self.sync(); },
                }, busy ? "SYNCING..." : "SYNC NOW"),
                why ? h("div", { className: "f1m-mp-note" }, why) : null,
                h("div", { className: "f1m-mp-note" },
                    "Save in game before you quit: what you managed since the game's last save is lost. The launcher " +
                    "sends what you saved, and a new version from " + (room.host ? "the players" : "the host") +
                    " goes into " + slotName(room) + ": load it from Load Career. The list shows the old details " +
                    "until you restart the game."),
                h("div", { className: "f1m-mp-note" },
                    "Steam Cloud uploads " + slotName(room) + " when the game exits, and may ask about a conflict " +
                    "if another computer changed it."));
        };

        return MultiplayerPage;
    }

    return {
        load: function (std) {
            std.css("main.css");
            Page = build(std);
            std.log.info("multiplayer page ready" + (std.options && std.options.bridge ? "" : " (no launcher address)"));
        },
        MultiplayerPage: function (props) {
            var std = props.std;
            if (!Page)
                return std ? std.h("div", { className: "f1m-mp" }, "Loading...") : null;
            return std.h(Page, props);
        },
    };
});
