// std.building: covers the hub a season career is first created in. The game opens it with its own grid, and the season
// only goes in after that hub was saved and the career quit to the main menu, where the picker shows the same words.
define(["require", "exports", "../lib/log"], function (require, exports, log) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    // A quit the game never answers would otherwise leave the player locked out of a career that works.
    const CAP_MS = 90000;
    let root = null;
    let cap = null;

    function hide() {
        if (cap !== null)
            clearTimeout(cap);
        cap = null;
        if (root && root.parentNode)
            root.parentNode.removeChild(root);
        root = null;
    }

    function line(className, words) {
        const node = document.createElement("div");
        node.className = className;
        node.textContent = words;
        return node;
    }

    function show(year, step) {
        hide();
        root = document.createElement("div");
        root.className = "swofty-building";
        root.appendChild(line("swofty-building-title", "Building your " + year + " season"));
        root.appendChild(line("swofty-building-step", step));
        document.body.appendChild(root);
        cap = setTimeout(() => {
            log.core.warn("career created: the hub is still open after " + CAP_MS / 1000 + " s, taking the cover off");
            hide();
        }, CAP_MS);
    }

    exports.show = show;
    exports.hide = hide;
    exports.CAP_MS = CAP_MS;
});
