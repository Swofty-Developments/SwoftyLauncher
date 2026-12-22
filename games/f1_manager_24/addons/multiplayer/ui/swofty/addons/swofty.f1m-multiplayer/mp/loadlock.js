// While the host's career loads into a guest's game, what the guest sets up is lost with the screen it is set up on. So the
// set-up screens take no input until the load is over, and the game's own start button says why. It opens as soon as
// anything is unclear: no room, no link, no word from the launcher, or a load that takes too long. The options menu and
// every dialog of the game stay usable.
define(["./kit", "./native"], function (Kit, Native) {
    "use strict";

    // The core gives a load's wait up after 100 s.
    var LIMIT_MS = 110000;
    // The page asks the launcher every 2 s.
    var UNHEARD_MS = 10000;
    var LOOK_MS = 500;
    var SAY_AGAIN_MS = 6000;
    var SAVING = 2;
    var LAST_DIALOG = 11;
    var CONTINUE = "project/components/ContinueButton";
    var INPUT = "common/core/Input";
    var OWN_INPUT = "project/utils/VoltaInput";
    var TOASTS = "project/utils/NotificationsService";
    var LOCK_ICON = "img/icons/lock.svg";
    var SETTINGS = "SettingsButton_root";
    var SCREENS = ["PreSession", "CarSetup", "PreSessionDriverSetup", "PreSessionCarStrategy", "StrategyViewSelection", "StrategyViewEditor",
        "Warehouse", "WarehouseAerodynamicPart", "WarehousePowerTrainPart", "WarehouseManufacture", "WarehouseNewDesign"];
    var MOUSE = ["mousedown", "click", "dblclick"];
    var TITLE = "The host's career is loading";
    var TEXT = "Set up your cars when it is in your game";

    // What the room says: "loads" for a guest whose game takes the host's career, "done" when it surely doesn't, or null
    // when nobody knows.
    function said(state) {
        if (!state || !state.room || state.error || !state.live || !state.link || state.link.state !== "live")
            return null;
        var live = state.live;
        var me = (live.members || []).filter(function (m) { return m.id === live.me; })[0];
        if (!me)
            return null;
        return live.not_live_kind === "importing" && !me.host && !me.spectator && state.room.host !== true ? "loads" : "done";
    }

    // Locked from the first word of a load to its end. A word that is missing in between opens it, but the time goes on.
    function timer(limit) {
        var since = null;
        return function (word, now) {
            if (word === "done")
                since = null;
            if (word !== "loads")
                return false;
            if (since === null)
                since = now;
            return now - since < limit;
        };
    }

    // A menu, dialog or help page of the game over the screen. The line it shows while it saves is none.
    function covered() {
        var box = document.getElementsByClassName("LayerCollection")[0];
        return Array.prototype.some.call((box && box.children) || [], function (layer) {
            var p = Number(layer.getAttribute("layerPriority"));
            return p <= LAST_DIALOG && p !== SAVING;
        });
    }

    function within(element, name) {
        for (var e = element; e; e = e.parentNode)
            if (e.classList && e.classList.contains(name))
                return true;
        return false;
    }

    function isPress(e) {
        return !e.button || typeof e.button.isPressed !== "function" || e.button.isPressed();
    }

    function clock() {
        return typeof performance !== "undefined" && performance.now ? performance.now() : Date.now();
    }

    function mount(std, store) {
        if (!std.screen || std.screen.view !== "RaceWeekend" || typeof store.heardAt !== "function")
            return function () { };
        var native = Native.create(std);
        var undo = [];
        var gone = false;
        var place = "";
        var locks = timer(LIMIT_MS);
        var locked = false;
        var signal = null;
        var pass = [];
        var toasts = null;
        var toldAt = null;

        function word() {
            var age = Date.now() - store.heardAt();
            return age >= -UNHEARD_MS && age <= UNHEARD_MS ? said(store.get()) : null;
        }

        // Listens to the game's input only while the lock is on.
        function hold(on) {
            MOUSE.forEach(function (name) { document[on ? "addEventListener" : "removeEventListener"](name, onMouse, true); });
            if (signal)
                signal[on ? "add" : "remove"](onInput);
        }

        function look() {
            var now = !gone && locks(word(), clock()) && SCREENS.indexOf(place) >= 0;
            if (now === locked)
                return now;
            locked = now;
            hold(now);
            button.redraw();
            return now;
        }

        function holds() {
            return look() && !covered();
        }

        function tell() {
            var now = clock();
            if (!toasts || (toldAt !== null && now - toldAt < SAY_AGAIN_MS))
                return;
            toldAt = now;
            try {
                toasts.show(TITLE, 0, LOCK_ICON, undefined, { description: TEXT }, { duration: SAY_AGAIN_MS });
            } catch (e) {
                toasts = null;
                std.log.warn("loadlock: the game's toast failed", e);
            }
        }

        function onInput(e) {
            if (!e || pass.indexOf(e.inputName) >= 0 || !holds())
                return false;
            if (isPress(e) && e.button)
                tell();
            return true;
        }

        function onMouse(e) {
            if (within(e.target, SETTINGS) || !holds())
                return;
            e.stopImmediatePropagation();
            e.preventDefault();
            tell();
        }

        var button = native.wrap(CONTINUE, "_ContinueButton", {
            when: function () { return locked; },
            props: function (props) {
                props.label = Kit.model.gameText(TITLE);
                props.subLabel = Kit.model.gameText(TEXT);
                props.disabled = true;
                return props;
            }
        });
        native.watchScreen(function (at) {
            place = at.name;
            look();
        });
        undo.push(store.watch(said, look));
        var every = std.every(LOOK_MS, look);
        undo.push(function () { every.remove(); });
        std.game.require(TOASTS).then(function (m) {
            toasts = m && typeof m.show === "function" ? m : null;
        }, function () { return null; });
        Promise.all([std.game.require(INPUT), std.game.require(OWN_INPUT)]).then(function (m) {
            var own = m[1] && m[1].VoltaInput;
            if (gone || !m[0] || !m[0].onShouldBlockInput || !own || !own.ToggleOptions)
                return;
            signal = m[0].onShouldBlockInput;
            pass = [own.ToggleOptions];
            hold(locked);
        }).then(null, function (e) { std.log.warn("loadlock: only the mouse is held: " + ((e && e.message) || e)); });
        look();

        return function () {
            gone = true;
            locked = false;
            hold(false);
            undo.splice(0).forEach(function (f) { f(); });
            native.remove();
        };
    }

    return { id: "loadlock", covers: [], mount: mount, model: { said: said, timer: timer, LIMIT_MS: LIMIT_MS, UNHEARD_MS: UNHEARD_MS } };
});
