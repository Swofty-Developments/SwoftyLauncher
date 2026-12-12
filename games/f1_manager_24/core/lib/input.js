// Controller (and the game's keyboard mapping) for the SWOFTY menu: while it is open, every input event the game's
// input module dispatches is turned into a menu command and blocked from the game's own screens.
define(["require", "exports", "./log"], function (require, exports, log) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const COMMANDS = {
        UI_Cancel: "back",
        UI_Left: "previous",
        UI_TabPrev: "tab-previous",
        UI_Right: "next",
        UI_TabNext: "tab-next",
        UI_Up: "up",
        UI_Down: "down",
        UI_Select: "select",
        UIGamepad_Thumb_Left_AxisY: null,
    };
    let installed = false;

    function pressed(e) {
        const b = e && e.button;
        if (!b)
            return false;
        try {
            return b.isPressed() || (b.isRepeatPressed && b.isRepeatPressed());
        }
        catch (err) {
            return false;
        }
    }

    function install(modules, menu) {
        const Input = modules.Input;
        if (installed || !Input || !Input.onShouldBlockInput || !Input.onShouldBlockInput.add)
            return;
        installed = true;
        Input.onShouldBlockInput.add((e) => {
            if (!menu.isOpen())
                return false;
            try {
                const name = COMMANDS[e && e.inputName];
                if (name && pressed(e))
                    menu.command(name, "input");
            }
            catch (err) {
                log.core.error("menu input failed", err);
            }
            return true;
        });
    }

    exports.install = install;
});
