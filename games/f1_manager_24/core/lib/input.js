// Controller input for the SWOFTY menu through the game's input module.
define(["require", "exports", "./log"], function (require, exports, log) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    function install(modules, menu) {
        const Input = modules.Input;
        try {
            if (Input && Input.onShouldBlockInput && Input.onShouldBlockInput.add)
                Input.onShouldBlockInput.add(() => menu.isOpen());
        }
        catch (e) {
            log.core.warn("cannot block the game's input while the menu is open", e);
        }
    }

    exports.install = install;
});
