// The game's "Session options" page in a room. The host chooses there for everyone; a guest's game follows with the page's own
// "Manage session" and waits calmly until then. The host's page tells the others' pages what it chose, as a race control topic
// with `weekend` in its body, which every room carries. Without that word (an older page) the open session start tells it.
define(["./kit", "./native", "./waiting"], function (Kit, Native, Waiting) {
    "use strict";

    var PAGE = "project/modules/raceWeekend/simulatingSessions/SessionOptions";
    var NAME = "SessionOptions";
    var FIA = "racecontrol.fia";
    var MANAGE = "manage";
    var SIMULATE = "simulate";
    // What the host's screen says of the choice; any other screen leaves it as it was.
    var CHOSEN = { PreSession: MANAGE, SimulatingSessions: SIMULATE };
    var OPEN = /^(SessionOptions|SessionOverview(PostPractice|DriverGoals|PreRace)?|IntroView|Race|PostSession.*)$/;
    // The cases of `not_live` in which this game still goes on with the host's; in any other one the page is the game's own.
    var FOLLOWS = ["behind", "importing", "elsewhere", "no_order", "grid", "practice", "unfinished"];
    // The host's career is still to open here, and doesn't once the set-up is touched.
    var CAREER_FIRST = ["grid", "practice", "no_order", "unfinished"];
    // The game takes no choice in the first half second of the page.
    var ENTER_MS = 700;
    var AGAIN_MS = 4000;
    var TRIES = 2;
    // An older room brings no career to a guest who is behind: then simulating is the only way on.
    var STRANDED_MS = 60000;
    var RETRY_MS = 3000;
    var model = Waiting.model;

    function list(v) {
        return Array.isArray(v) ? v : [];
    }

    // The host's last word on its session: { id, stage, choice }, or null.
    function wordOf(topics) {
        var last = list(topics).filter(function (t) { return t && t.topic === FIA && t.body && t.body.weekend; }).pop();
        var w = last && last.body.weekend;
        return w && typeof w === "object" ? { id: String(w.id), stage: model.stageOf(w.stage), choice: w.choice === MANAGE || w.choice === SIMULATE ? w.choice : null } : null;
    }

    function pickState(state) {
        var picked = model.pickState(state);
        if (!picked || !picked.live)
            return picked;
        var race = state.live.race;
        var said = list(state.notices).filter(function (n) { return n && n.kind === "host"; })[0];
        return Object.assign(picked, {
            kind: state.live.not_live_kind || null,
            hostAt: race ? model.stageOf(race.stage) : null,
            alone: !!said && /continue works/i.test(String(said.text || "")),
            word: wordOf(state.topics)
        });
    }

    function isGuest(state) {
        var live = state && state.room && state.live;
        var me = live ? list(live.members).filter(function (m) { return m.id === live.me; })[0] : null;
        return !!me && !me.host;
    }

    // What the page is for this player, or null to leave it to the game: { text, enter, stranded }. `enter` names the host's
    // choice to follow; a new one is followed again. ctx as in module waiting.
    function scene(state, ctx) {
        if (ctx.screen !== NAME || !isGuest(state) || model.linkOnly(state, ctx))
            return null;
        var r = model.read(state, ctx);
        if (!r || r.stage === null || model.cannotRace(r.me))
            return null;
        var name = model.stageName(r.stage);
        var say = function (text, more) { return Object.assign({ text: text, enter: null, stranded: false }, more); };
        if (r.live.host_left)
            return state.alone ? null : say("Waiting for " + r.hostName + " to come back");
        if (r.live.not_live && FOLLOWS.indexOf(state.kind) < 0)
            return null;
        if (state.kind === "importing")
            return say("Loading " + r.hostName + "'s career");
        var gate = r.gate ? model.stageOf(r.gate.session) : null;
        var runs = !r.gate && !!r.race && r.race.in_session !== false ? r.hostStage : null;
        var at = gate || runs || state.hostAt;
        var far = at ? model.compare(ctx.order, at, r.stage) : null;
        if (state.kind === "behind" || far > 0)
            return say(far > 0 ? r.hostName + " is in " + model.stageName(at) : "Waiting for " + r.hostName, { stranded: !!(gate || runs) });
        if (gate === r.stage || (r.gate && gate === null))
            return say("Joining " + name, { enter: "start" });
        if (runs === r.stage)
            return say("Joining " + name, { enter: "session" });
        var word = state.word && state.word.stage === r.stage ? state.word : null;
        if (word && word.choice === SIMULATE)
            return say(r.hostName + " is simulating " + name);
        if (word && word.choice === MANAGE && CAREER_FIRST.indexOf(state.kind) < 0)
            return say("Joining " + name, { enter: "choice " + word.id });
        return say("Waiting for " + r.hostName + " to start " + name);
    }

    // The host's choice as its screens tell it.
    function chosen(before, screen) {
        return CHOSEN[screen] || (OPEN.test(String(screen || "")) ? null : before);
    }

    function wordText(host, stage, choice) {
        var name = model.stageName(stage);
        return choice === MANAGE ? host + " sets up for " + name : choice === SIMULATE ? host + " simulates " + name : "The next session is " + name;
    }

    // The game's row of buttons, found by what the page gives it.
    function change(tree, fn) {
        return Native.inside(tree, "SessionOptions_content", function (box) {
            var kids = Array.prototype.slice.call(box.children || []);
            var i = kids.findIndex(function (k) { return !!(k && k.attributes && typeof k.attributes.showGoToDialog === "function"); });
            if (i < 0)
                throw new Error("the page has no buttons we know");
            kids[i] = fn(kids[i]);
            return Native.rebuild(box, box.attributes, kids);
        });
    }

    function mount(std, store, act) {
        if (!std.screen || std.screen.view !== "RaceWeekend" || !std.game || !std.game.require)
            return function () { };
        var gone = false;
        var native = Native.create(std);
        var releaseKit = typeof Kit.use === "function" ? Kit.use(std) : null;
        var data = std.game.data || null;
        var stage = data ? data.get(["Weekend"], "currentStage", null) : null;
        var order = data ? data.get(["Weekend"], "weekendStageOrder", null) : null;
        var screen = "";
        var state = null;
        var page = null;
        var shown = null;
        var drawn = "";
        var followed = {};
        var tries = 0;
        var enterTimer = null;
        var strandedTimer = null;
        var stranded = false;
        var choice = null;
        var word = "";
        var wordId = "";
        var retry = null;

        function context() {
            return { view: "RaceWeekend", screen: screen, raceView: false, stage: stage, order: order, kept: false, silent: !!(state && state.silent) };
        }

        // Followed once already and back on this page by his own Back: the way in is his, simulating stays the host's.
        function returned() {
            return !!shown && !!shown.enter && followed[shown.enter] === stage && !enterTimer;
        }

        function enter() {
            enterTimer = null;
            var c = page;
            if (gone || !shown || !shown.enter || screen !== NAME || !c || typeof c.onConfirmGoTo !== "function")
                return look();
            followed[shown.enter] = stage;
            tries += 1;
            enterTimer = setTimeout(tries < TRIES ? enter : function () { enterTimer = null; look(); }, AGAIN_MS);
            // What the page itself does once its "Manage session" question is answered and closed.
            c.onConfirmGoTo(true);
        }

        function forget() {
            clearTimeout(enterTimer);
            enterTimer = null;
            tries = 0;
        }

        function look() {
            if (gone)
                return;
            var before = shown;
            shown = scene(state, context());
            if (!shown || !shown.stranded) {
                clearTimeout(strandedTimer);
                strandedTimer = null;
                stranded = false;
            } else if (!strandedTimer && !stranded)
                strandedTimer = setTimeout(function () { strandedTimer = null; stranded = true; look(); }, STRANDED_MS);
            if (stranded)
                shown = null;
            if (!shown || !shown.enter || (before && before.enter !== shown.enter))
                forget();
            if (shown && shown.enter && !enterTimer && followed[shown.enter] !== stage)
                enterTimer = setTimeout(enter, ENTER_MS);
            // A question about simulating that was open before this page was ours must not be answered any more.
            if (shown && !before && page && typeof page.onCloseDialogs === "function")
                page.onCloseDialogs();
            Waiting.also(!!shown && !(state.live && state.live.paused));
            var next = shown ? JSON.stringify([shown.text, returned()]) : "";
            if (next !== drawn) {
                drawn = next;
                patch.redraw();
            }
        }

        function tell() {
            clearTimeout(retry);
            retry = null;
            var live = state && state.live;
            var me = live ? list(live.members).filter(function (m) { return m.id === live.me; })[0] : null;
            if (gone || !me || !me.host || !screen || !act || typeof act.topic !== "function" || !model.isSession(stage))
                return;
            var others = live.members.filter(function (m) { return m.connected && m.id !== me.id; }).map(function (m) { return m.id; }).sort();
            var key = stage + "|" + choice;
            var full = key + "|" + others.join();
            if (!others.length || full === word)
                return;
            // Somebody who joins hears it again under the same number, so nobody follows one choice twice.
            if (word.indexOf(key + "|") !== 0)
                wordId = String(Date.now());
            word = full;
            var failed = function () {
                if (gone || word !== full)
                    return;
                word = "";
                retry = setTimeout(tell, RETRY_MS);
            };
            act.topic({ topic: FIA, body: { text: wordText(me.name || "The host", stage, choice), weekend: { id: wordId, stage: stage, choice: choice } } })
                .then(function (r) { if (!r || !r.ok) failed(); }, failed);
        }

        function draw(tree, at) {
            if (returned())
                return change(tree, function (v) { return Native.rebuild(v, Object.assign({}, v.attributes, { canSimulate: false, canSkipEvent: false }), v.children); });
            return change(tree, function () {
                return at.h("div", { key: "f1m-options", className: "f1m-options" }, Kit.h(Kit.Text, { size: "l" }, shown.text));
            });
        }

        var patch = native.wrap(PAGE, NAME, {
            when: function (_props, self) {
                page = self;
                return !!shown;
            },
            render: draw
        });
        native.watchScreen(function (at) {
            screen = at.name;
            choice = chosen(choice, screen);
            if (screen !== NAME)
                page = null;
            look();
            tell();
        });
        var watched = data ? data.watch(["Weekend"], "currentStage", function (value) {
            stage = typeof value === "number" ? value : null;
            order = data.get(["Weekend"], "weekendStageOrder", null) || order;
            look();
            tell();
        }) : null;
        var unwatch = store.watch(pickState, function (next) {
            state = next;
            look();
            tell();
        }, { now: true });

        return function () {
            if (gone)
                return;
            gone = true;
            unwatch();
            [enterTimer, strandedTimer, retry].forEach(clearTimeout);
            if (watched)
                watched.remove();
            Waiting.also(false);
            native.remove();
            if (releaseKit)
                releaseKit();
        };
    }

    return { id: "options", model: { scene: scene, pickState: pickState, chosen: chosen, wordOf: wordOf }, mount: mount };
});
