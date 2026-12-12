// The way into the SWOFTY menu: an entry on the game's main menu.
define(["require", "exports", "./log"], function (require, exports, log) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    let fallback = null;

    function install(modules, menu, slots, view) {
        if (view !== "Frontend")
            return;
        const preact = modules.preact;
        const Entry = () => preact.h("div", { className: "swofty-entry", onClick: () => menu.open() }, "SWOFTY");
        fallback = slots.mount("menu.bottom-right", Entry, {}, {}, "core");
    }

    function setScreen() { }

    exports.install = install;
    exports.setScreen = setScreen;
});
