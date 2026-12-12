// The way into the SWOFTY menu: a SWOFTY button in the main menu's row of small buttons (next to Options and
// Credits), added by wrapping the stock MainMenu's render in memory, so it is the game's own MenuButton with its
// focus, controller and mouse behaviour. If the row can't be found, a SWOFTY button sits in the menu's bottom-right
// slot instead.
define(["require", "exports", "./log", "./game"], function (require, exports, log, game) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const LABEL_KEY = "[SWOFTY_MENU]";
    const ROW_CLASS = "MainMenu_hBox spacing10";
    let injected = false;
    let fallback = null;
    let fallbackTimer = 0;
    let deps = null;

    function findRow(vnode, depth) {
        if (!vnode || typeof vnode !== "object" || depth > 40)
            return null;
        const attrs = vnode.attributes;
        if (attrs && attrs.className === ROW_CLASS && Array.isArray(vnode.children))
            return vnode;
        const children = vnode.children;
        if (!Array.isArray(children))
            return null;
        for (const child of children) {
            const hit = findRow(child, depth + 1);
            if (hit)
                return hit;
        }
        return null;
    }

    const extra = [];

    function addEntry(entry, owner) {
        const item = { label: String(entry.label || ""), icon: entry.icon || null, onSelect: entry.onSelect, owner: owner || "core", key: "swofty-entry-" + extra.length };
        extra.push(item);
        refreshMainMenu();
        return {
            remove() {
                const i = extra.indexOf(item);
                if (i >= 0) {
                    extra.splice(i, 1);
                    refreshMainMenu();
                }
            },
        };
    }

    function removeOwner(owner) {
        for (let i = extra.length - 1; i >= 0; --i) {
            if (extra[i].owner === owner)
                extra.splice(i, 1);
        }
        refreshMainMenu();
    }

    function select(item) {
        try {
            item.onSelect();
        }
        catch (e) {
            log.scoped(item.owner).error("menu entry failed", e);
        }
    }

    function inner(Wrapper) {
        try {
            const vnode = Wrapper.prototype.render.call({ _focusKey: Symbol("swofty-probe") }, {}, {});
            if (vnode && typeof vnode.nodeName === "function")
                return vnode.nodeName;
        }
        catch (e) {
            log.core.warn("cannot unwrap MainMenu", e);
        }
        return null;
    }

    function patchMainMenu(MainMenuModule, MenuButtonModule, menu, base) {
        const Wrapper = MainMenuModule && MainMenuModule.MainMenu;
        const MenuButton = MenuButtonModule && MenuButtonModule.MenuButton;
        const Inner = Wrapper && inner(Wrapper);
        if (!Inner || !MenuButton || typeof Inner.prototype.render !== "function") {
            log.core.warn("MainMenu or MenuButton not found: using the fallback SWOFTY button");
            return false;
        }
        if (Inner.prototype.render.__swofty) {
            deps.Inner = Inner;
            return true;
        }
        const original = Inner.prototype.render;
        const icon = base + "img/swofty.svg";
        const patched = function () {
            const tree = original.apply(this, arguments);
            try {
                const row = findRow(tree, 0);
                if (row) {
                    row.children.push(deps.preact.h(MenuButton, {
                        key: "swofty",
                        label: LABEL_KEY,
                        icon,
                        onSelect: () => menu.open(),
                        outcome: "swoftyMenuButton",
                        modifiers: "smallIconAndText noIconBottomMargin swofty",
                    }));
                    for (const item of extra) {
                        row.children.push(deps.preact.h(MenuButton, {
                            key: item.key,
                            label: item.label,
                            icon: item.icon || icon,
                            onSelect: () => select(item),
                            outcome: "swoftyMenuButton",
                            modifiers: "smallIconAndText noIconBottomMargin swofty",
                        }));
                    }
                    if (!injected)
                        log.core.info("SWOFTY button added to the main menu");
                    injected = true;
                }
            }
            catch (e) {
                log.core.error("cannot add the SWOFTY button", e);
            }
            return tree;
        };
        patched.__swofty = true;
        Inner.prototype.render = patched;
        deps.Inner = Inner;
        return true;
    }

    function refreshMainMenu() {
        try {
            const root = document.querySelector(".MainMenu_root");
            const target = deps && deps.Inner;
            let component = root && root._component;
            let refreshed = false;
            for (let depth = 0; component && depth < 10; ++depth, component = component._component) {
                if (target && !(component instanceof target))
                    continue;
                if (typeof component.forceUpdate === "function") {
                    component.forceUpdate();
                    refreshed = true;
                }
                break;
            }
            if (!refreshed && root && root._component && typeof root._component.forceUpdate === "function")
                root._component.forceUpdate();
        }
        catch (e) {
            log.core.warn("cannot refresh the main menu", e);
        }
    }

    function mountFallback() {
        if (fallback || injected || !deps)
            return;
        const preact = deps.preact;
        const Entry = () => preact.h("div", { className: "swofty-entry", onClick: () => deps.menu.open() }, "SWOFTY");
        fallback = deps.slots.mount("menu.bottom-right", Entry, {}, {}, "core");
        log.core.warn("the main menu row was not found: SWOFTY button in the bottom-right corner instead");
    }

    function prepare(modules, menu, base) {
        if (deps)
            return Promise.resolve();
        deps = { preact: modules.preact, menu, slots: null };
        return Promise.all([
            game.load("project/modules/frontend/components/MainMenu"),
            game.load("project/components/MenuButton"),
        ]).then((loaded) => {
            deps.patched = patchMainMenu(loaded[0], loaded[1], menu, base);
        });
    }

    function install(modules, menu, slots, view, base) {
        if (view !== "Frontend")
            return Promise.resolve();
        return prepare(modules, menu, base).then(() => {
            deps.slots = slots;
            if (!deps.patched) {
                mountFallback();
                return;
            }
            refreshMainMenu();
        });
    }

    function setScreen(id) {
        if (!deps || !deps.slots || injected || fallback)
            return;
        clearTimeout(fallbackTimer);
        if (id === "mainmenu") {
            refreshMainMenu();
            fallbackTimer = setTimeout(() => { if (!injected) mountFallback(); }, 3000);
        }
    }

    exports.prepare = prepare;
    exports.addEntry = addEntry;
    exports.removeOwner = removeOwner;
    exports.LABEL_KEY = LABEL_KEY;
    exports.install = install;
    exports.setScreen = setScreen;
    exports.injected = () => injected;
});
