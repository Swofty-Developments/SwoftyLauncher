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

        MultiplayerPage.prototype.request = function (method, path) {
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
            xhr.send(method === "POST" ? "{}" : null);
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
            this.request("POST", "/sync");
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
            return h("div", { className: "f1m-mp" },
                h("div", { className: "f1m-mp-code-label" }, "ROOM CODE"),
                h("div", { className: "f1m-mp-code" }, room.code),
                h("div", { className: "f1m-mp-role" },
                    (room.host ? "You host this career" : "You manage " + teamName(room, room.team)) +
                    (room.version ? " · version " + room.version : "")),
                h("div", { className: "f1m-mp-seats" }, seats.length ? seats : h("div", { className: "f1m-mp-note" }, "No players yet.")),
                h("div", { className: "f1m-mp-status" },
                    room.status ? room.status + (room.at ? " (" + ago(room.at) + ")" : "") : "Not synced yet."),
                state.error ? h("div", { className: "f1m-mp-error" }, state.error) : null,
                h("button", {
                    className: "f1m-mp-sync" + (busy ? " f1m-mp-sync-busy" : ""),
                    disabled: busy,
                    onClick: function () { self.sync(); },
                }, busy ? "SYNCING..." : "SYNC NOW"),
                h("div", { className: "f1m-mp-note" },
                    "Sync sends the career you saved in " + slotName(room) + ". A new version from " +
                    (room.host ? "the players" : "the host") + " is taken in only while the game is closed: " +
                    "close the game, let the launcher sync, then load " + slotName(room) + " from Load Game."),
                h("div", { className: "f1m-mp-note" },
                    "Steam Cloud keeps " + slotName(room) + " like your other saves."));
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
