// The SWOFTY menu: a panel over the game listing the active addons, the custom tracks and the core, with pages
// addons add. Mouse, keyboard and controller (through the game's input module) all drive it.
define(["require", "exports", "./log", "./events", "./guard"], function (require, exports, log, events, guard) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const pages = [];
    const bus = new events.Bus();
    let preact = null;
    let info = null;
    let layer = null;
    let panel = null;
    let isOpen = false;
    let current = "addons";
    let focus = -1;
    let focusables = [];
    let lastFocus = null;

    function setup(p, coreInfo) {
        preact = p;
        info = coreInfo;
    }

    function addPage(page, owner) {
        if (!page || typeof page.id !== "string" || !page.id)
            throw new TypeError("menu.addPage(): the page needs an id");
        if (typeof page.render !== "function" && typeof page.component !== "function")
            throw new TypeError("menu.addPage(" + page.id + "): the page needs render() or component");
        const id = (owner && owner !== "core" ? owner + ":" : "") + page.id;
        const entry = { id, title: String(page.title || page.id), render: page.render, component: page.component, owner: owner || "core", order: Number(page.order) || 0 };
        const existing = pages.findIndex((p) => p.id === id);
        if (existing >= 0)
            pages[existing] = entry;
        else
            pages.push(entry);
        update();
        return {
            id,
            remove() {
                const i = pages.indexOf(entry);
                if (i >= 0) {
                    pages.splice(i, 1);
                    if (current === id)
                        current = "addons";
                    update();
                }
            },
            open() { open(id); },
        };
    }

    function removeOwner(owner) {
        for (let i = pages.length - 1; i >= 0; --i) {
            if (pages[i].owner === owner)
                pages.splice(i, 1);
        }
        if (!pages.some((p) => p.id === current))
            current = "addons";
        update();
    }

    function ordered() {
        const core = pages.filter((p) => p.owner === "core").sort((a, b) => a.order - b.order);
        const added = pages.filter((p) => p.owner !== "core").map((p, i) => ({ p, i })).sort((a, b) => a.p.order - b.p.order || a.i - b.i).map((x) => x.p);
        const tail = core.filter((p) => p.order >= 100);
        return core.filter((p) => p.order < 100).concat(added, tail);
    }

    function update() {
        if (panel)
            panel.setState({ tick: (panel.state.tick || 0) + 1 });
    }

    function ensureLayer() {
        if (layer && layer.parentNode)
            return layer;
        layer = document.createElement("div");
        layer.className = "swofty-menu-layer";
        layer.setAttribute("data-swofty", "menu");
        layer.style.display = "none";
        document.body.appendChild(layer);
        preact.render(preact.h(Panel, null), layer);
        return layer;
    }

    function open(pageId) {
        if (!preact)
            return;
        ensureLayer();
        if (pageId && pages.some((p) => p.id === pageId))
            current = pageId;
        if (!pages.some((p) => p.id === current))
            current = ordered()[0] ? ordered()[0].id : "addons";
        try {
            lastFocus = document.activeElement;
        }
        catch (e) { }
        isOpen = true;
        layer.style.display = "";
        update();
        bus.emit("open", { page: current });
    }

    function close() {
        if (!isOpen)
            return;
        isOpen = false;
        if (layer)
            layer.style.display = "none";
        update();
        bus.emit("close", {});
        try {
            if (lastFocus && lastFocus.focus)
                lastFocus.focus();
        }
        catch (e) { }
    }

    function move(delta) {
        const list = ordered();
        const i = Math.max(0, list.findIndex((p) => p.id === current));
        const next = list[(i + delta + list.length) % list.length];
        if (next) {
            current = next.id;
            focus = -1;
            update();
        }
    }

    function optionFocus() {
        return current === "addons" && focus >= 0 && focus < focusables.length ? focusables[focus] : null;
    }

    function stepFocused(dir) {
        const f = optionFocus();
        if (!f)
            return false;
        info.setOption(f.addon, f.option.key, nextValue(f.option, dir));
        return true;
    }

    function moveFocus(delta) {
        if (current !== "addons" || !focusables.length)
            return false;
        const next = Math.max(-1, Math.min(focusables.length - 1, focus + delta));
        if (next === focus)
            return next >= 0;
        focus = next;
        update();
        setTimeout(revealFocus, 0);
        return true;
    }

    function revealFocus() {
        try {
            const body = panel && panel.body;
            const el = body && body.querySelector(".swofty-option-focused");
            if (!el)
                return;
            const b = body.getBoundingClientRect();
            const r = el.getBoundingClientRect();
            if (r.bottom > b.bottom)
                body.scrollTop += r.bottom - b.bottom;
            else if (r.top < b.top)
                body.scrollTop -= b.top - r.top;
        }
        catch (e) { }
    }

    function scroll(delta) {
        if (!panel || !panel.body)
            return;
        panel.body.scrollTop = Math.max(0, panel.body.scrollTop + delta * Math.round(window.innerHeight * 0.08));
    }

    let lastCommand = { name: null, source: null, time: 0 };

    function command(name, source) {
        if (!isOpen)
            return false;
        const now = Date.now();
        if (lastCommand.name === name && lastCommand.source !== source && now - lastCommand.time < 80)
            return true;
        lastCommand = { name, source, time: now };
        switch (name) {
            case "select":
                stepFocused(1);
                return true;
            case "back":
                close();
                return true;
            case "tab-next":
                move(1);
                return true;
            case "tab-previous":
                move(-1);
                return true;
            case "next":
                if (!stepFocused(1))
                    move(1);
                return true;
            case "previous":
                if (!stepFocused(-1))
                    move(-1);
                return true;
            case "up":
                if (!moveFocus(-1))
                    scroll(-1);
                return true;
            case "down":
                if (!moveFocus(1))
                    scroll(1);
                return true;
            default:
                return false;
        }
    }

    function onKey(e) {
        if (!isOpen)
            return;
        const map = {
            Escape: "back", Backspace: "back",
            ArrowLeft: "previous", ArrowRight: "next", q: "tab-previous", e: "tab-next",
            ArrowUp: "up", ArrowDown: "down", PageUp: "up", PageDown: "down", Enter: "select", " ": "select",
        };
        const byCode = { 27: "back", 8: "back", 37: "previous", 39: "next", 38: "up", 40: "down", 13: "select" };
        const name = map[e.key] || byCode[e.keyCode];
        if (name && command(name, "key")) {
            e.preventDefault();
            e.stopPropagation();
        }
    }

    function h() {
        return preact.h.apply(null, arguments);
    }

    function Row(props) {
        return h("div", { className: "swofty-row" + (props.className ? " " + props.className : "") },
            props.icon ? h("img", { className: "swofty-row-icon", src: props.icon }) : null,
            h("div", { className: "swofty-row-main" },
                h("div", { className: "swofty-row-title" }, props.title),
                props.subtitle ? h("div", { className: "swofty-row-subtitle" }, props.subtitle) : null),
            props.right ? h("div", { className: "swofty-row-right" }, props.right) : null);
    }

    function optionValueLabel(o) {
        if (o.type === "toggle")
            return o.value ? "On" : "Off";
        if (o.type === "choice") {
            const v = o.values.find((x) => x.value === o.value);
            return v ? v.label : String(o.value);
        }
        return o.value === undefined || o.value === null ? "-" : String(o.value);
    }

    function nextValue(o, dir) {
        if (o.type === "toggle")
            return !o.value;
        if (o.type === "choice" && o.values.length) {
            const i = o.values.findIndex((x) => x.value === o.value);
            return o.values[((i < 0 ? 0 : i) + dir + o.values.length) % o.values.length].value;
        }
        if (o.type === "slider") {
            const step = Number(o.step) || 1;
            const n = (Number(o.value) || 0) + dir * step;
            const lo = typeof o.min === "number" ? o.min : -Infinity;
            const hi = typeof o.max === "number" ? o.max : Infinity;
            return Math.round(Math.min(hi, Math.max(lo, n)) / step) * step;
        }
        return o.value;
    }

    function OptionRow(props) {
        const o = props.option;
        const set = (dir) => info.setOption(props.addon, o.key, nextValue(o, dir));
        const fixed = o.type === "fixed";
        return h("div", { className: "swofty-option" + (fixed ? " swofty-option-fixed" : "") + (props.focused ? " swofty-option-focused" : "") },
            h("div", { className: "swofty-row-main" },
                h("div", { className: "swofty-option-label" }, o.label),
                o.description ? h("div", { className: "swofty-row-subtitle" }, o.description) : null),
            fixed ? h("div", { className: "swofty-option-value" }, optionValueLabel(o)) :
                h("div", { className: "swofty-option-control" },
                    o.type === "toggle" ? null : h("div", { className: "swofty-option-step swofty-interactive", onClick: () => set(-1) }, "<"),
                    h("div", { className: "swofty-option-value swofty-interactive" + (o.type === "toggle" && o.value ? " swofty-option-on" : ""), onClick: () => set(1) }, optionValueLabel(o)),
                    o.type === "toggle" ? null : h("div", { className: "swofty-option-step swofty-interactive", onClick: () => set(1) }, ">")));
    }

    function AddonsPage() {
        const list = info.addons();
        const found = [];
        if (!list.length) {
            focusables = found;
            return h("div", { className: "swofty-empty" }, "No addons are on. Turn them on in Swofty Launcher's F1 Manager 2024 library.");
        }
        const rows = list.map((a) => {
            const options = a.status === "failed" || !info.options ? [] : info.options(a.id);
            return h("div", { key: a.id, className: "swofty-addon" },
                h(Row, {
                    className: a.status === "failed" ? "swofty-failed" : "",
                    title: a.name,
                    subtitle: [a.author ? "by " + a.author : null, a.status === "failed" ? "failed: " + a.error : null].filter(Boolean).join("  ·  "),
                    right: "v" + a.version,
                }),
                options.length ? h("div", { className: "swofty-options" }, options.map((o) => {
                    let focused = false;
                    if (o.type !== "fixed") {
                        focused = found.length === focus;
                        found.push({ addon: a.id, option: o });
                    }
                    return h(OptionRow, { key: o.key, addon: a.id, option: o, focused });
                })) : null);
        });
        focusables = found;
        if (focus >= found.length)
            focus = found.length - 1;
        const note = found.length && info.bridged && !info.bridged()
            ? h("div", { key: "swofty-note", className: "swofty-note" }, "Changes here apply in this screen; set them in Swofty Launcher to apply everywhere.")
            : null;
        return h("div", { className: "swofty-list" }, rows, note);
    }

    function TracksPage() {
        const list = info.tracks();
        if (!list.length)
            return h("div", { className: "swofty-empty" }, "No custom tracks are on. Turn a track addon on in Swofty Launcher's F1 Manager 2024 library.");
        return h("div", { className: "swofty-list" }, list.map((t) => h(Row, {
            key: t.addon + ":" + t.slot,
            icon: t.icon,
            title: t.name,
            subtitle: [t.country, t.place, t.laps ? t.laps + " laps" : null, t.lengthKm ? t.lengthKm.toFixed(3) + " km" : null, t.addonName].filter(Boolean).join("  ·  "),
            right: t.version ? "v" + t.version : null,
        })));
    }

    function AboutPage() {
        return h("div", { className: "swofty-about" },
            h(Row, { title: "Swofty Std", subtitle: "The standard library for F1 Manager 2024 addons", right: "v" + info.std }),
            h(Row, { title: "Swofty Core", subtitle: "The in-game loader", right: "v" + info.version }),
            info.launcher() ? h(Row, { title: "Swofty Launcher", subtitle: "Built this game session", right: "v" + info.launcher() }) : null,
            h("div", { className: "swofty-about-url" }, "launcher.swofty.net"));
    }

    let Panel = null;
    let LogPage = null;

    function definePanel() {
        LogPage = class extends preact.Component {
            componentDidMount() {
                this.handle = log.onLine(() => this.setState({ n: (this.state && this.state.n || 0) + 1 }));
            }
            componentWillUnmount() {
                if (this.handle)
                    this.handle.remove();
            }
            render() {
                const lines = log.lines().slice(-200);
                return h("div", { className: "swofty-log" }, lines.map((l, i) => h("div", { key: i, className: "swofty-log-line swofty-log-" + l.level }, log.format(l))));
            }
        };
        Panel = class extends preact.Component {
            constructor(props) {
                super(props);
                this.state = { tick: 0 };
            }
            componentDidMount() {
                panel = this;
            }
            componentWillUnmount() {
                if (panel === this)
                    panel = null;
            }
            renderPage(page) {
                const props = { close, tick: this.state.tick };
                try {
                    if (page.component)
                        return h(guard.guardType(preact, page.component, page.owner), props);
                    return page.render(props);
                }
                catch (e) {
                    log.scoped(page.owner).error("menu page " + page.id + " failed to render", e);
                    return h("div", { className: "swofty-empty swofty-failed" }, "This page failed to render. See the log.");
                }
            }
            render() {
                if (!isOpen)
                    return h("div", { className: "swofty-menu swofty-closed" });
                const list = ordered();
                const page = list.find((p) => p.id === current) || list[0];
                return h("div", { className: "swofty-menu" },
                    h("div", { className: "swofty-scrim", onClick: close }),
                    h("div", { className: "swofty-panel" },
                        h("div", { className: "swofty-header" },
                            h("div", { className: "swofty-mark" }, "SWOFTY"),
                            h("div", { className: "swofty-tabs" }, list.map((p) => h("div", {
                                key: p.id,
                                className: "swofty-tab" + (page && p.id === page.id ? " swofty-active" : ""),
                                onClick: () => { current = p.id; update(); },
                            }, p.title))),
                            h("div", { className: "swofty-close", onClick: close }, h("div", { className: "swofty-close-bar swofty-close-a" }), h("div", { className: "swofty-close-bar swofty-close-b" }))),
                        h("div", { className: "swofty-body", ref: (el) => { this.body = el; } }, page ? this.renderPage(page) : null),
                        h("div", { className: "swofty-footer" },
                            h("div", { className: "swofty-made" }, "Made with Swofty Launcher  ·  std v" + info.std),
                            h("div", { className: "swofty-hints" },
                                h("span", { className: "swofty-hint" }, "LB / RB  Pages"),
                                page && page.id === "addons" && focusables.length ? h("span", { className: "swofty-hint" }, "D-pad / A  Options") : null,
                                h("span", { className: "swofty-hint", onClick: close }, "B / Esc  Back")))));
            }
        };
    }

    function install() {
        definePanel();
        addPage({ id: "addons", title: "Addons", order: 0, component: AddonsPage });
        addPage({ id: "tracks", title: "Tracks", order: 1, component: TracksPage });
        addPage({ id: "about", title: "About", order: 100, component: AboutPage });
        addPage({ id: "log", title: "Log", order: 101, component: LogPage });
        document.addEventListener("keydown", onKey, true);
    }

    exports.setup = setup;
    exports.install = install;
    exports.addPage = addPage;
    exports.removeOwner = removeOwner;
    exports.open = open;
    exports.close = close;
    exports.command = command;
    exports.isOpen = () => isOpen;
    exports.on = (name, callback, owner) => bus.on(name, callback, owner);
    exports.refresh = () => update();
    exports.pages = () => ordered().map((p) => ({ id: p.id, title: p.title, owner: p.owner }));
});
