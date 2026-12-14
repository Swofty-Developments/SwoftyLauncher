define([], function () {
    "use strict";

    var TOPIC_REPORT = "racecontrol.report";
    var TOPIC_DECISION = "racecontrol.decision";
    var TOPIC_FIA = "racecontrol.fia";
    var TOPIC_COMMAND = "racecontrol.command";
    var REASONS = [
        { id: "contact", label: "Contact" },
        { id: "track_limits", label: "Track limits" },
        { id: "pit_lane", label: "Pit lane" },
        { id: "unsafe", label: "Unsafe" },
        { id: "other", label: "Something else" }
    ];
    var DECISIONS = [
        { id: "none", label: "No further action" },
        { id: "warning", label: "Warning" },
        { id: "time_penalty", label: "Time penalty", seconds: true },
        { id: "drive_through", label: "Drive-through" },
        { id: "stop_go", label: "Stop-go" },
        { id: "position_drop", label: "Grid drop", places: true },
        { id: "lap_deleted", label: "Lap deleted", lap: true },
        { id: "disqualified", label: "Disqualified" }
    ];
    var COMMANDS = {
        safety_car: "Safety Car",
        vsc: "Virtual Safety Car",
        red_flag: "Red flag",
        pit_lane: "Pit lane",
        drs: "DRS",
        grid_swap: "Grid swap",
        stop_race: "Stop the race"
    };
    var REPLAY_LEAD_S = 6;
    var REPLAY_TAIL_S = 3;
    var STYLE_ID = "swofty-racecontrol-style";

    function noop() {}

    function notifier() {
        var mp = globalThis.swoftyMp;
        var n = mp && mp.notify;
        return {
            show: n && typeof n.show === "function" ? function (o) { return n.show(o); } : function () { return null; },
            dismiss: n && typeof n.dismiss === "function" ? function (id) { n.dismiss(id); } : noop,
            onAction: n && typeof n.onAction === "function" ? function (fn) { return n.onAction(fn); } : function () { return noop; }
        };
    }

    function checkReport(form) {
        var problems = [];
        if (form.car === null || form.car === undefined) problems.push("Pick your car.");
        if (form.other === null || form.other === undefined) problems.push("Pick the other car.");
        if (form.car !== undefined && form.other !== undefined && form.car === form.other)
            problems.push("The other car must be a different car.");
        if (!form.kind) problems.push("Pick a reason.");
        if (form.simSecond === null || form.simSecond === undefined || !isFinite(form.simSecond) || form.simSecond < 0)
            problems.push("Pick the moment of the incident.");
        return problems;
    }

    function reportBody(id, form) {
        var body = { id: id, car: form.car, lap: form.lap || 0, sim_second: form.simSecond, kind: form.kind };
        if (form.text) body.text = String(form.text).slice(0, 512);
        return body;
    }

    function decisionBody(report, car, choice, extra, text) {
        var body = { report: report === undefined ? null : report, car: car, decision: choice };
        if (choice === "time_penalty") body.seconds = Math.max(1, Math.min(300, Math.round(extra || 0)));
        if (choice === "position_drop") body.grid_places = Math.max(1, Math.min(22, Math.round(extra || 0)));
        if (choice === "lap_deleted") body.lap = Math.max(1, Math.min(200, Math.round(extra || 0)));
        if (text) body.text = String(text).slice(0, 512);
        return body;
    }

    function queueAdd(queue, report) {
        var next = queue.slice();
        var found = -1;
        for (var i = 0; i < next.length; i++) if (next[i].id === report.id && next[i].sender === report.sender) found = i;
        if (found >= 0) return queue;
        next.push({ id: report.id, sender: report.sender, car: report.car, otherCar: report.other_car,
            kind: report.kind, simSecond: report.sim_second, lap: report.lap, text: report.text || "",
            status: "pending", decision: null });
        return next;
    }

    function queueDecide(queue, key, decision) {
        return queue.map(function (r) {
            if (r.id !== key.id || r.sender !== key.sender) return r;
            return Object.assign({}, r, { status: "decided", decision: decision });
        });
    }

    function queueCounts(queue) {
        return queue.reduce(function (c, r) {
            c[r.status] = (c[r.status] || 0) + 1;
            return c;
        }, { pending: 0, decided: 0 });
    }

    function replayPlan(report) {
        var at = Math.max(0, report.simSecond - REPLAY_LEAD_S);
        return { from: at, to: report.simSecond + REPLAY_TAIL_S, overhead: true };
    }

    function decisionText(decision, driver) {
        var name = driver || "The driver";
        switch (decision.decision) {
            case "none": return name + ": no further action.";
            case "warning": return name + ": warning.";
            case "time_penalty": return name + ": " + (decision.seconds || 0) + " second time penalty.";
            case "drive_through": return name + ": drive-through penalty.";
            case "stop_go": return name + ": stop-go penalty.";
            case "position_drop": return name + ": grid drop of " + (decision.grid_places || 0) + " places.";
            case "lap_deleted": return name + ": lap " + (decision.lap || 0) + " deleted.";
            case "disqualified": return name + ": disqualified.";
            default: return name + ": decision.";
        }
    }

    function fiaTextFor(kind, cars) {
        var list = cars && cars.length ? cars.join(", ") : "";
        return { kind: kind, text: list ? "Car " + list + ": " + kind : kind };
    }

    function injectStyle(doc) {
        if (!doc || doc.getElementById(STYLE_ID)) return;
        var s = doc.createElement("style");
        s.id = STYLE_ID;
        s.textContent = [
            ".SwoftyRC{position:absolute;right:24px;top:96px;width:360px;background:#15151c;color:#f2f2f5;border:1px solid #3a3a48;font:14px/1.35 sans-serif;padding:14px;z-index:30}",
            ".SwoftyRC h3{margin:0 0 10px;font-size:15px;letter-spacing:.04em;text-transform:uppercase}",
            ".SwoftyRC button{margin:3px 4px 3px 0;padding:6px 10px;background:#23232e;color:inherit;border:1px solid #4a4a5a;cursor:pointer}",
            ".SwoftyRC button[disabled]{opacity:.45;cursor:default}",
            ".SwoftyRC button.danger{border-color:#e10600}",
            ".SwoftyRC .row{margin:6px 0}",
            ".SwoftyRC .tag{display:inline-block;padding:1px 6px;margin-left:6px;background:#2d2d3a;font-size:12px}",
            ".SwoftyRC .tag.pending{background:#7a5a00}",
            ".SwoftyRC .tag.decided{background:#1f5a2c}",
            ".SwoftyRC .err{color:#ff8a80;font-size:13px}"
        ].join("\n");
        (doc.head || doc.documentElement).appendChild(s);
    }

    function el(doc, tag, cls, text) {
        var e = doc.createElement(tag);
        if (cls) e.className = cls;
        if (text !== undefined) e.textContent = text;
        return e;
    }

    function button(doc, label, onClick, danger) {
        var b = el(doc, "button", danger ? "danger" : "", label);
        b.addEventListener("click", onClick);
        return b;
    }

    function mount(std, options) {
        var opts = options || {};
        var doc = opts.document || (typeof document !== "undefined" ? document : null);
        var host = opts.host !== false;
        var send = opts.send || function () { return Promise.resolve(null); };
        var note = notifier();
        var state = { queue: [], ledger: {}, sessionSecond: 0, panel: null, stewards: null, phase: "idle" };
        var api = {
            queue: function () { return state.queue; },
            counts: function () { return queueCounts(state.queue); },
            receive: function (topic, body, sender) {
                if (topic === TOPIC_REPORT) {
                    var r = Object.assign({}, body, { sender: sender });
                    state.queue = queueAdd(state.queue, r);
                    if (host) note.show({ kind: "fia", title: "Incident reported", body: "A report is waiting for the stewards.", ttl_ms: 6000 });
                } else if (topic === TOPIC_FIA) {
                    note.show({ kind: "fia", title: "FIA", body: body.text, ttl_ms: 9000 });
                } else if (topic === TOPIC_DECISION) {
                    note.show({ kind: "fia", title: "Stewards' decision", body: decisionText(body), ttl_ms: 9000 });
                }
            },
            decide: function (key, decision, seconds, text) {
                state.queue = queueDecide(state.queue, key, decision);
                var car = null;
                state.queue.forEach(function (r) { if (r.id === key.id && r.sender === key.sender) car = r.car; });
                var body = decisionBody(key.id, car, decision, seconds, text);
                return send(TOPIC_DECISION, body, key.sender);
            },
            command: function (command, args) {
                var body = { car: args && args.car !== undefined ? args.car : -1, command: command, args: (args && args.args) || {} };
                return send(TOPIC_COMMAND, body, null);
            },
            replayPlan: replayPlan,
            checkReport: checkReport,
            reportBody: reportBody,
            fia: function (kind, cars) {
                var f = fiaTextFor(kind, cars);
                return send(TOPIC_FIA, { id: Date.now() % 1000000, text: f.text, sim_second: state.sessionSecond }, null);
            },
            setSessionSecond: function (t) { state.sessionSecond = t; },
            render: function () { if (doc && host) renderHost(); },
            COMMANDS: COMMANDS,
            DECISIONS: DECISIONS,
            REASONS: REASONS
        };

        function renderHost() {
            injectStyle(doc);
            if (!state.panel) {
                state.panel = el(doc, "div", "SwoftyRC");
                if (doc.body) doc.body.appendChild(state.panel);
            }
            var panel = state.panel;
            panel.innerHTML = "";
            var counts = queueCounts(state.queue);
            panel.appendChild(el(doc, "h3", "", "Race Control"));
            var row = el(doc, "div", "row");
            row.appendChild(button(doc, "Safety Car", function () { api.command("safety_car", { args: { deploy: true } }); }));
            row.appendChild(button(doc, "Withdraw SC", function () { api.command("safety_car", { args: { deploy: false } }); }));
            row.appendChild(button(doc, "VSC", function () { api.command("vsc", { args: { deploy: true } }); }));
            row.appendChild(button(doc, "Withdraw VSC", function () { api.command("vsc", { args: { deploy: false } }); }));
            panel.appendChild(row);
            row = el(doc, "div", "row");
            row.appendChild(button(doc, "Red flag", function () { api.command("red_flag", { args: { deploy: true } }); }, true));
            row.appendChild(button(doc, "Pit lane open", function () { api.command("pit_lane", { args: { open: true } }); }));
            row.appendChild(button(doc, "Pit lane closed", function () { api.command("pit_lane", { args: { open: false } }); }));
            row.appendChild(button(doc, "DRS on", function () { api.command("drs", { args: { enabled: true } }); }));
            row.appendChild(button(doc, "DRS off", function () { api.command("drs", { args: { enabled: false } }); }));
            panel.appendChild(row);
            panel.appendChild(el(doc, "div", "row", "Reports: " + counts.pending + " pending, " + counts.decided + " decided"));
        }

        if (doc && host) renderHost();
        return api;
    }

    return {
        mount: mount,
        checkReport: checkReport,
        reportBody: reportBody,
        decisionBody: decisionBody,
        queueAdd: queueAdd,
        queueDecide: queueDecide,
        queueCounts: queueCounts,
        replayPlan: replayPlan,
        decisionText: decisionText,
        fiaTextFor: fiaTextFor,
        TOPICS: { report: TOPIC_REPORT, decision: TOPIC_DECISION, fia: TOPIC_FIA, command: TOPIC_COMMAND },
        REASONS: REASONS,
        DECISIONS: DECISIONS,
        COMMANDS: COMMANDS
    };
});
