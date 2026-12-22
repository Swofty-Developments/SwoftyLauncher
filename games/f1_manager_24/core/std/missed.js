// std.missed: the race screen alone listens for the game's red flag dialog and radio questions, so one that comes while
// the pit options or the strategy screen is open is lost, and the pause the game set for it stays. The game stops the
// race behind those screens; a room has it run on. This keeps what was missed and gives the race screen the game's own
// event once it is back. A dialog that still doesn't come is answered once as its button would.
define(["require", "exports", "../lib/log", "../lib/trigger"], function (require, exports, log, trigger) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const LOOK_MS = 250;
    const GIVE_UP_MS = 3000;
    const RACE_SCREENS = ["Race", "Practice"];
    const RACE_ROOT = ".RaceView_root";
    const RED_FLAG_DIALOG = ".PitOptionsRedFlagModal_content";
    const QUESTION = ".TeamCommSkin_root.paused.dilemma";
    const METHOD = "missed_dialogs";

    let game = null;
    let timer = 0;
    let sending = false;
    let redFlag = null;
    let questions = [];
    let asked = false;
    let declining = false;
    let lastStage = null;

    function present(selector) {
        return !!document.querySelector(selector);
    }

    function raceShown() {
        return RACE_SCREENS.includes(game.screen()) && present(RACE_ROOT);
    }

    function look() {
        if (!timer)
            timer = setInterval(step, LOOK_MS);
    }

    function rest() {
        if (redFlag || questions.length)
            return;
        clearInterval(timer);
        timer = 0;
    }

    function show(name, ...args) {
        sending = true;
        try {
            game.engine.triggerListener(name, ...args);
        }
        finally {
            sending = false;
        }
    }

    // Whether `kept` was sent and has not shown for GIVE_UP_MS; sends it the first time.
    function late(kept, send) {
        if (kept.sentAt === null) {
            kept.sentAt = Date.now();
            send();
            return false;
        }
        return Date.now() - kept.sentAt >= GIVE_UP_MS;
    }

    function stepRedFlag() {
        if (present(RED_FLAG_DIALOG)) {
            redFlag.sentAt = null;
            return;
        }
        if (!late(redFlag, () => {
            log.core.info("the race screen is back without the red flag dialog: showing it now");
            show("ShowRedFlagModal");
        }))
            return;
        redFlag = null;
        log.core.warn("the red flag dialog didn't show: going on as its button does");
        game.engine.sendEvent("HideRedFlagDialog");
    }

    // Answers a question no, for each car that has yet to answer it. The game counts the open ones and pauses the race
    // for the next until the count is back at 0, so none is dropped without an answer.
    function decline(q, why) {
        questions.splice(questions.indexOf(q), 1);
        log.core.warn(why + ": answering no, as its second button does");
        declining = true;
        try {
            for (const car of q.cars.length ? q.cars : game.cars())
                game.engine.sendEvent("CommsResponse", car, false, q.dilemma);
        }
        finally {
            declining = false;
        }
    }

    function stepQuestion() {
        const q = questions[0];
        if (present(QUESTION)) {
            if (q.sentAt !== null)
                questions.shift();
            return;
        }
        if (q.sentAt === null && game.data.get(q.context, "id", null) === null)
            return decline(q, "a missed radio question is no longer there");
        // The game would show it for both cars again.
        if (q.sentAt === null && q.partly)
            return decline(q, "a missed radio question was answered for one car only");
        if (late(q, () => {
            log.core.info("a radio question came behind another screen: showing it now");
            show("ShowTeamComms", q.context, true);
        }))
            decline(q, "a missed radio question didn't show");
    }

    function step() {
        try {
            if (!raceShown()) {
                if (redFlag)
                    redFlag.sentAt = null;
                for (const q of questions)
                    q.sentAt = null;
                return;
            }
            if (redFlag)
                stepRedFlag();
            if (questions.length)
                stepQuestion();
            rest();
        }
        catch (e) {
            log.core.error("showing a missed dialog again failed", e);
        }
    }

    function onRedFlag() {
        if (sending || redFlag)
            return;
        redFlag = { sentAt: null };
        look();
    }

    function onRadio(context, paused) {
        if (sending || !paused || !Array.isArray(context) || raceShown())
            return;
        const v = game.data.getMany(context, ["commReceiverCarID", "dilemma"]);
        if (!v.dilemma)
            return;
        const car = v.commReceiverCarID;
        const cars = typeof car === "number" && car >= 0 ? [car] : game.cars();
        questions.push({ context: context.slice(), dilemma: v.dilemma, cars, partly: false, sentAt: null });
        look();
    }

    // A yes leaves the game with no open question at all. A no is for the question on the screen, which is still there
    // now; with none, an addon answered a kept one.
    function answered(car, yes, dilemma) {
        if (yes) {
            questions = [];
            return;
        }
        const shown = questions.length > 0 && questions[0].sentAt !== null;
        if (!shown && present(QUESTION))
            return;
        const q = shown ? questions[0] : questions.find((x) => x.cars.includes(car) && x.dilemma === dilemma);
        if (!q)
            return;
        q.cars = q.cars.filter((c) => c !== car);
        q.partly = true;
        if (!q.cars.length)
            questions.splice(questions.indexOf(q), 1);
    }

    function onSent(args) {
        if (args[0] === "HideRedFlagDialog") {
            asked = true;
            redFlag = null;
        }
        else if (args[0] === "CommsResponse" && !declining) {
            answered(args[1], !!args[2], args[3]);
        }
        else {
            return;
        }
        rest();
    }

    // Forgets everything at a new session. No stage is one that could not be read.
    function onStage(event) {
        const before = lastStage;
        if (event.stage === null || event.stage === before)
            return;
        lastStage = event.stage;
        if (before === null)
            return;
        redFlag = null;
        questions = [];
        rest();
    }

    // The page's first answer also says whether a red flag from before the page loaded is still open. Later ones may
    // come between its button and the race moving on, so they are not taken.
    function report() {
        game.native.report(METHOD, { on: true }).then((r) => {
            if (r.status !== "ok")
                log.core.info("Swofty Std native doesn't take that missed dialogs are shown again (" + r.status + (r.reason ? ": " + r.reason : "") + ")");
            if (r.status !== "ok" || asked)
                return;
            asked = true;
            if (r.result && r.result.red_flag === true && !redFlag) {
                log.core.info("a red flag from before this page loaded is still open");
                onRedFlag();
            }
        });
    }

    // Only for an addon with race.control, the one that can have the race run on behind another screen.
    function install(context) {
        if (game || !context.native.reports())
            return false;
        const engine = context.engine;
        if (!engine || !engine.addListener || !engine.triggerListener || !engine.sendEvent || context.screen() === null) {
            log.core.warn("a red flag or a radio question behind another screen is not shown again: a game module it needs is not available");
            return false;
        }
        const watch = trigger.watch(onSent, "the red flag dialog's button");
        if (!trigger.hooked()) {
            watch.remove();
            log.core.warn("a red flag or a radio question behind another screen is not shown again: the page's events can't be watched");
            return false;
        }
        game = context;
        engine.addListener("ShowRedFlagModal", onRedFlag);
        engine.addListener("ShowTeamComms", onRadio);
        context.bus.on("stage", onStage);
        context.native.onConnection((c) => {
            if (c.available)
                report();
        });
        if (context.native.available())
            report();
        return true;
    }

    exports.install = install;
    exports.showing = () => sending;
});
