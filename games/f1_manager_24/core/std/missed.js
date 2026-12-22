// std.missed: the race screen alone listens for the game's red flag dialog and radio questions, so one that comes while
// the pit options or the strategy screen is open is lost, and the pause the game set for it stays. The game stops the
// race behind those screens; a room has it run on. This keeps what was missed and gives the race screen the game's own
// event once it is back. A dialog that still doesn't come is answered once as its button would.
define(["require", "exports", "../lib/log", "../lib/trigger"], function (require, exports, log, trigger) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const LOOK_MS = 250;
    const GIVE_UP_MS = 3000;
    const RACE_SCREEN = "Race";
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

    function present(selector) {
        return !!document.querySelector(selector);
    }

    function raceShown() {
        return game.screen() === RACE_SCREEN && present(RACE_ROOT);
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

    function stepQuestion() {
        const q = questions[0];
        if (present(QUESTION)) {
            if (q.sentAt !== null)
                questions.shift();
            return;
        }
        if (q.sentAt === null && !game.data.get(q.context, "id", null)) {
            questions.shift();
            log.core.info("a missed radio question is no longer there");
            return;
        }
        if (!late(q, () => {
            log.core.info("a radio question came behind another screen: showing it now");
            show("ShowTeamComms", q.context, true);
        }))
            return;
        questions.shift();
        if (q.car < 0) {
            log.core.warn("a missed radio question didn't show, and it names no car");
            return;
        }
        log.core.warn("a missed radio question didn't show: answering no, as its second button does");
        game.engine.sendEvent("CommsResponse", q.car, false, q.dilemma);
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
        questions.push({
            context: context.slice(), dilemma: v.dilemma,
            car: typeof v.commReceiverCarID === "number" ? v.commReceiverCarID : -1, sentAt: null,
        });
        look();
    }

    // The answer is for the question on the screen, which is still there now. With none, an addon answered a kept one.
    function answered(car, dilemma) {
        const asked = questions.length > 0 && questions[0].sentAt !== null;
        if (!asked && present(QUESTION))
            return;
        const i = asked ? 0 : questions.findIndex((q) => (q.car === car || q.car < 0) && q.dilemma === dilemma);
        if (i >= 0)
            questions.splice(i, 1);
    }

    function onSent(args) {
        if (args[0] === "HideRedFlagDialog") {
            asked = true;
            redFlag = null;
        }
        else if (args[0] === "CommsResponse") {
            answered(args[1], args[3]);
        }
        else {
            return;
        }
        rest();
    }

    function forget(stage) {
        // The page has just read the session it opened in.
        if (stage && stage.previous === null)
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
        context.bus.on("stage", forget);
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
