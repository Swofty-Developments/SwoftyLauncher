// The New Career season picker: two real frontend screens (the picker, id 900, and the team step, id 901) built from
// the game's own components, in the look of the Scenario Mode selection and the team select, plus the "Building your
// season" overlay and the start flow around the stock career creation. With no career type in the registry nothing
// here is installed and New Career is stock. Stock pictures are referenced by the game's own paths at runtime.
define(["require", "exports", "./log", "./game", "./style", "../std/strings", "../std/career"], function (require, exports, log, game, style, strings, career) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const PICKER_ID = 900;
    const TEAMS_ID = 901;
    const STOCK_TEXTURE = "Frontend/NewCareer";
    const CAREER_SETTINGS_CSS = "project/components/Frontend/ScenarioMode/ScenarioDLCSelection";

    const MODULES = {
        preact: "common/lib/preact",
        Focusable: "common/components/Focusable",
        FDiv: "common/components/FDiv",
        Focus: "common/core/Focus",
        Input: "common/core/Input",
        InputTypes: "common/core/InputTypes",
        Engine: "common/core/Engine",
        Localisation: "common/core/Localisation",
        CSSUtil: "common/util/CSSUtil",
        classnames: "common/lib/classnames",
        StandardBackground: "common/components/StandardBackground",
        Layer: "common/components/Layer",
        Icon: "common/components/Icon",
        ButtonBehaviour: "common/components/ButtonBehaviour",
        Nav: "project/utils/FrontendNavigation",
        Screens: "project/data/FrontendScreens",
        FrontendData: "project/data/FrontendData",
        Header: "project/modules/teamManagement/TeamManagementHeader",
        ContinueButton: "project/components/ContinueButton",
        ContinueButtonHeader: "project/components/ContinueButtonHeader",
        FrontendTextureButton: "project/modules/frontend/components/FrontendTextureButton",
        FadeToBlack: "project/modules/frontend/components/FadeToBlack",
        SimpleButton: "project/components/SimpleButton",
        Priority: "project/utils/VoltaModuleFocusPriority",
        LayerPriority: "project/utils/VoltaLayerPriority",
    };
    const STYLES = [CAREER_SETTINGS_CSS, "project/components/Frontend/TeamSelectMenu", "project/components/TeamIconButton"];

    let m = null;
    let h = null;
    let uiRoot = "";
    let selected = 0;
    let teamPick = 0;
    let host = null;
    let overlayRoot = null;
    let overlay = null;
    let dropPlay = false;
    let inFlow = false;
    let flowTeam = null;
    let installed = false;
    const SAVE_SETTLE_MS = 2000;
    const MENU_WAIT_MS = 20000;
    let calls = {
        save: () => {
            m.Engine.sendEvent("NewSave");
            return new Promise((resolve) => setTimeout(resolve, SAVE_SETTLE_MS));
        },
        quitToMenu: () => new Promise((resolve, reject) => {
            const timer = setTimeout(() => { m.Nav.onChange.remove(watch); reject(new Error("the game did not return to the main menu")); }, MENU_WAIT_MS);
            const watch = (change) => {
                if (change.screenID === m.Screens.ScreenID.MainMenu) {
                    clearTimeout(timer);
                    m.Nav.onChange.remove(watch);
                    resolve();
                }
            };
            m.Nav.onChange.add(watch);
            m.Engine.sendEvent("QuitGame");
        }),
        start: () => career.start(),
        load: () => {
            m.Engine.sendEvent("ContinueGame");
            return Promise.resolve();
        },
    };

    function text(value) {
        return strings.text(value);
    }

    function url(path) {
        if (typeof path !== "string" || !path)
            return null;
        if (/^[a-z][a-z0-9+.-]*:/i.test(path) || path.charAt(0) === "/")
            return path;
        return uiRoot + path.replace(/^\/+/, "");
    }

    function ours(id) {
        return id === PICKER_ID || id === TEAMS_ID;
    }

    function initials(name) {
        const words = String(name || "").split(/\s+/).filter(Boolean);
        return (words.length > 1 ? words[0][0] + words[1][0] : String(name || "?").slice(0, 2)).toUpperCase();
    }

    function proceedStock() {
        flowTeam = null;
        career.set("stock", false);
        goStock();
    }

    function goStock() {
        dropPlay = false;
        m.Nav.set(m.Screens.ScreenID.FrontendCinematics);
        m.Engine.sendEvent("FrontendCinematicsPlay");
    }

    function proceedType(type) {
        career.set(type.id, true);
        if (Array.isArray(type.teams) && type.teams.length) {
            teamPick = 0;
            m.Nav.set(TEAMS_ID);
            return;
        }
        flowTeam = null;
        goStock();
    }

    function proceedTeam(type, team) {
        flowTeam = Number(team.team);
        goStock();
    }

    function define() {
        const preact = m.preact;
        const classNames = m.classnames.classNames;
        const Priority = m.Priority.VoltaModuleFocusPriority;

        class _Picker extends preact.Component {
            constructor(props) {
                super(props);
                this.state = { index: Math.min(selected, career.list().length - 1) };
                this.continueKey = Symbol("SwoftyPicker:Continue");
                this.backKey = Symbol("SwoftyPicker:Back");
                this.cards = [];
                this.onBack = () => m.Nav.goToPrevious();
                this.onContinue = () => this.choose(this.state.index);
                this.onFocused = (e) => {
                    if (e && e.focused && typeof e.userData === "number" && e.userData !== this.state.index) {
                        selected = e.userData;
                        this.setState({ index: e.userData });
                    }
                };
            }
            componentWillMount() {
                m.Input.onInputMethodChanged.add(this.onInput);
            }
            componentWillUnmount() {
                m.Input.onInputMethodChanged.remove(this.onInput);
            }
            onInput = () => this.forceUpdate();
            choose(index) {
                const type = career.list()[index];
                if (!type)
                    return;
                selected = index;
                if (type.stock)
                    proceedStock();
                else
                    proceedType(type);
            }
            handleInput(e) {
                if (m.Focus.getFocusable(this.continueKey) && m.Focus.getFocusable(this.continueKey).handleInput(e))
                    return true;
                const back = m.Focus.getFocusable(this.backKey);
                return !!(back && back.handleInput(e));
            }
            render(props, state) {
                const types = career.list();
                const type = types[Math.min(state.index, types.length - 1)];
                const background = type.art && type.art.background ? url(type.art.background) : null;
                return h(m.FDiv.FDiv, { rootClassName: "SwoftyPicker_root", focusModulePriority: Priority.CareerSettings },
                    h(m.StandardBackground.StandardBackground, { modifiers: "frontEnd noteamGradient", disableBackgroundAnims: true }),
                    h("div", { key: type.id, className: classNames("SwoftyPicker_artBackground", { show: !!background }), style: background ? { backgroundImage: "url(" + background + ")" } : undefined }),
                    h(m.Header.TeamManagementHeader, {
                        breadcrumbs: [{ label: m.Localisation.translate("[NEW_CAREER]"), descr: text("Choose the season your career starts in") }],
                        onBack: this.onBack, alwaysShowBackButton: true, manualFocusKey: this.backKey, outcome: "MainMenu",
                    }),
                    h(m.ContinueButtonHeader.ContinueButtonHeader, null,
                        h(m.ContinueButton.ContinueButton, {
                            label: "[CONTINUE]", subLabel: text(type.stock ? "Start the stock career" : (Array.isArray(type.teams) && type.teams.length ? "Choose your team" : "Choose your team in the game")),
                            alwaysShowInputIcon: true, manualFocusKey: this.continueKey, onSelect: this.onContinue, focusable: false,
                        })),
                    h("div", { className: "SwoftyPicker_content" },
                        h("div", { className: "SwoftyPicker_cards" }, types.map((t, i) => this.card(t, i, state.index))),
                        this.info(type)));
            }
            card(t, i, current) {
                const art = t.art && t.art.card ? url(t.art.card) : null;
                return h("div", { key: t.id, className: classNames("SwoftyPicker_cardSlot", { current: i === current }) },
                    h(m.FrontendTextureButton.FrontendTextureButton, {
                        rootClassName: "SwoftyPicker_card", label: text(t.name), texture: STOCK_TEXTURE,
                        showImage: !!art, image: art || undefined, imageModifiers: "SwoftyPicker_cardArt",
                        modifiers: "size-40 height-200 SwoftyPicker_cardButton" + (t.stock ? " stock" : ""),
                        defaultFocus: i === current, userData: i, onFocusChanged: this.onFocused, onSelect: () => this.choose(i),
                    }, h("div", { className: "SwoftyPicker_year" }, String(t.year || ""))));
            }
            info(t) {
                const facts = Array.isArray(t.facts) ? t.facts.slice(0, 4) : [];
                const tagline = t.stock ? "The stock career, exactly as the game ships it." : t.tagline;
                const description = t.stock ? "Start in the 2024 season with the 2024 teams, drivers and calendar." : t.description;
                return h("div", { className: "ScenarioDLCSelection_focusInfo SwoftyPicker_info" },
                    h("div", { className: "ScenarioDLCSelection_focusInfoLine" }),
                    h("div", { className: "SwoftyPicker_infoMain" },
                        h("div", { className: "ScenarioDLCSelection_focusInfoTitle" }, t.addonName && !t.stock ? t.name + "  ·  " + t.addonName : t.name),
                        tagline ? h("div", { className: "SwoftyPicker_tagline" }, tagline) : null,
                        description ? h("div", { className: "ScenarioDLCSelection_focusInfoText" }, description) : null),
                    facts.length ? h("div", { className: "SwoftyPicker_facts" }, facts.map((f, i) => h("div", { key: i, className: "SwoftyPicker_fact" },
                        h("div", { className: "SwoftyPicker_factLabel" }, String(f.label)),
                        h("div", { className: "SwoftyPicker_factValue" }, String(f.value))))) : null);
            }
        }
        const Picker = m.Focusable.decorate(_Picker);

        class _TeamToggle extends preact.Component {
            render(props, state, context) {
                const { team, focused, toggled } = props;
                const modifiers = classNames(props.modifiers, context && context.theme, { notFocused: !focused }, { focused, toggled });
                const logo = team.logo ? url(team.logo) : null;
                return h(m.ButtonBehaviour.ButtonBehaviour, {
                    rootClassName: "TeamIconToggle_root SwoftyTeams_toggle", modifiers, focused, toggled, toggleable: true,
                    onSelect: props.onSelect, onToggle: props.onToggle, onHover: this.onHover, inputName: m.InputTypes.InputName.Select,
                },
                    h("div", { className: classNames("TeamIconToggle_teamColorBackground", { focused, toggled }), style: { backgroundColor: team.colour || undefined } }),
                    logo ? h(m.Icon.Icon, { rootClassName: "TeamIconToggle_teamIcon SwoftyTeams_logo", src: logo, modifiers: classNames(modifiers, "hasTeamColorBackground") })
                        : h("div", { className: "SwoftyTeams_initials" }, initials(team.name)),
                    toggled ? h("div", { className: "TeamIconToggle_toggleBorder" }) : null);
            }
            onHover = () => {
                m.Focus.set(this.props.focusKey, m.Focus.ChangeReason.Hover);
            };
        }
        const TeamToggle = m.Focusable.decorate(_TeamToggle);

        class _Teams extends preact.Component {
            constructor(props) {
                super(props);
                this.state = { index: Math.min(teamPick, Math.max(0, this.teams().length - 1)) };
                this.continueKey = Symbol("SwoftyTeams:Continue");
                this.backKey = Symbol("SwoftyTeams:Back");
                this.onBack = () => {
                    career.set("stock", false);
                    m.Nav.goToPrevious();
                };
                this.onContinue = () => {
                    const type = career.current();
                    const team = this.teams()[this.state.index];
                    if (type && team)
                        proceedTeam(type, team);
                };
            }
            teams() {
                const t = career.current();
                return t && Array.isArray(t.teams) ? t.teams : [];
            }
            toggle(index) {
                if (index === this.state.index)
                    return;
                teamPick = index;
                this.setState({ index });
            }
            handleInput(e) {
                const cont = m.Focus.getFocusable(this.continueKey);
                if (cont && cont.handleInput(e))
                    return true;
                const back = m.Focus.getFocusable(this.backKey);
                return !!(back && back.handleInput(e));
            }
            render(props, state) {
                const type = career.current();
                const teams = this.teams();
                const team = teams[Math.min(state.index, teams.length - 1)];
                return h(m.FDiv.FDiv, { rootClassName: "TeamSelectMenu_root SwoftyTeams_root", focusModulePriority: Priority.CareerSettings },
                    h(m.StandardBackground.StandardBackground, { modifiers: "LGradient noteamGradient" }),
                    h("div", { className: "TeamSelectMenu_content" },
                        h("div", { className: "TeamSelectMenu_infoContent" }, team ? this.panel(type, team) : null),
                        h("div", { className: "TeamSelectMenu_teams SwoftyTeams_row" }, teams.map((t, i) => h(TeamToggle, {
                            key: t.team + ":" + i, team: t, toggled: i === state.index, defaultFocus: i === state.index,
                            onToggle: () => this.toggle(i), onSelect: () => this.toggle(i), onFocusChanged: (e) => { if (e && e.focused) this.toggle(i); },
                        })))),
                    h(m.Header.TeamManagementHeader, {
                        breadcrumbs: [{ label: m.Localisation.translate("[CHOOSE_TEAM]"), descr: text(type ? type.name : "") }],
                        onBack: this.onBack, alwaysShowBackButton: true, manualFocusKey: this.backKey, outcome: "back",
                    }),
                    h(m.ContinueButtonHeader.ContinueButtonHeader, null,
                        h(m.ContinueButton.ContinueButton, {
                            label: "[CONTINUE]", subLabel: "[SET_CAREER_SETTINGS]", alwaysShowInputIcon: true,
                            manualFocusKey: this.continueKey, onSelect: this.onContinue, focusable: false,
                        })));
            }
            panel(type, team) {
                const logo = team.logo ? url(team.logo) : null;
                const colour = team.colour || "#ffffff";
                return h("div", { className: "SwoftyTeams_panel", style: { "--swoftyTeamColour": colour } },
                    h("div", { className: "SwoftyTeams_panelWash", style: { backgroundImage: "linear-gradient(90deg, " + colour + "66, transparent 70%)" } }),
                    h("div", { className: "SwoftyTeams_emblem" }, logo ? h(m.Icon.Icon, { rootClassName: "SwoftyTeams_emblemLogo", src: logo }) : h("div", { className: "SwoftyTeams_emblemInitials" }, initials(team.name))),
                    h("div", { className: "SwoftyTeams_text" },
                        h("div", { className: "SwoftyTeams_season" }, type ? type.name : ""),
                        h("div", { className: "SwoftyTeams_name" }, team.name),
                        h("div", { className: "SwoftyTeams_accent", style: { backgroundColor: colour } }),
                        h("div", { className: "SwoftyTeams_driversTitle" }, "Drivers"),
                        h("div", { className: "SwoftyTeams_drivers" }, (team.drivers || []).map((d, i) => h("div", { key: i, className: "SwoftyTeams_driver" },
                            h("div", { className: "SwoftyTeams_driverNumber" }, String(i + 1)),
                            h("div", { className: "SwoftyTeams_driverName" }, d))))));
            }
        }
        const Teams = m.Focusable.decorate(_Teams);

        class Building extends preact.Component {
            render(props) {
                const o = props.state;
                return h("div", { className: "SwoftyBuild_root" },
                    o.error ? null : h(m.FadeToBlack.FadeToBlack, { showFadeToBlack: true, focusable: false }),
                    h(m.Layer.Layer, { layerPriority: m.LayerPriority.VoltaLayerPriority.SavingNotification, blockPointerEvents: true },
                        o.error ? h("div", { className: "SwoftyBuild_black" }) : null,
                        h("div", { className: "SwoftyBuild_text" },
                            h("div", { className: classNames("SwoftyBuild_title", { failed: !!o.error }) }, o.error ? "Could not build your " + o.year + " season" : "Building your " + o.year + " season"),
                            h("div", { className: "SwoftyBuild_step" }, o.error ? o.error : o.step),
                            o.error ? h(m.SimpleButton.SimpleButton, { rootClassName: "SwoftyBuild_button", modifiers: "border", label: text("Back to the menu"), onSelect: props.onClose, defaultFocus: true, alwaysShowInputIcon: true, inputName: m.InputTypes.InputName.Select }) : null)));
            }
        }

        class OverlayHost extends preact.Component {
            constructor(props) {
                super(props);
                this.state = { o: null };
                host = this;
            }
            render(props, state) {
                return state.o ? h(Building, { state: state.o, onClose: closeOverlay }) : null;
            }
        }

        return { Picker, Teams, OverlayHost };

    }

    function ensureHost() {
        if (host && overlayRoot && overlayRoot.parentNode)
            return;
        overlayRoot = document.createElement("div");
        overlayRoot.className = "swofty-build-root";
        document.body.appendChild(overlayRoot);
        m.preact.render(h(overlay.OverlayHost, null), overlayRoot);
    }

    function setOverlay(state) {
        ensureHost();
        host.setState({ o: state ? Object.assign({}, host.state.o || {}, state) : null });
    }

    function closeOverlay() {
        inFlow = false;
        setOverlay(null);
        career.reset();
        m.Nav.set(m.Screens.ScreenID.MainMenu);
    }

    function runFlow(type) {
        const steps = [
            ["Saving your career", () => calls.save(type)],
            ["Returning to the main menu", () => calls.quitToMenu(type)],
            ["Building the " + type.year + " season", () => calls.start(type)],
            ["Loading your career", () => calls.load(type)],
        ];
        inFlow = true;
        setOverlay({ year: type.year, step: steps[0][0], error: null });
        let chain = Promise.resolve();
        steps.forEach((s) => {
            chain = chain.then(() => {
                setOverlay({ step: s[0] });
                log.core.info("career start: " + s[0]);
                return s[1]();
            });
        });
        return chain.then(() => {
            career.set(type.id, false);
            inFlow = false;
            setOverlay(null);
        }, (e) => {
            log.core.error("career start failed at " + (host && host.state.o && host.state.o.step), e);
            setOverlay({ error: String((e && e.message) || e) });
        });
    }

    function hookNavigation() {
        const Nav = m.Nav;
        const ID = m.Screens.ScreenID;
        const set = Nav.set;
        Nav.set = function (id, props) {
            if (id === ID.FrontendCinematics && Nav.get() === ID.MainMenu && !inFlow && career.hasTypes()) {
                dropPlay = true;
                return set.call(Nav, PICKER_ID, props);
            }
            if (id === ID.NewGame && career.isPending() && flowTeam !== null) {
                const team = flowTeam;
                m.Engine.sendEvent("ChangeTeam", team);
                const out = set.call(Nav, ID.NewGameSettings, props);
                Nav.popPrevScreen();
                return out;
            }
            return set.apply(Nav, arguments);
        };
        Nav.set.__swofty = true;
        Nav.onChange.add((change) => {
            if (change.screenID === ID.MainMenu && !inFlow) {
                flowTeam = null;
                career.reset();
            }
        });
    }

    function hookEngine() {
        const Engine = m.Engine;
        const send = Engine.sendEvent;
        Engine.sendEvent = function (name, arg) {
            try {
                if (name === "FrontendScreenChanged" && (arg === "CareerPicker" || arg === "CareerTeams"))
                    return undefined;
                if (name === "FrontendCinematicsPlay" && dropPlay) {
                    dropPlay = false;
                    return undefined;
                }
                if (name === "LoadGame")
                    career.resolveLoaded(arg);
                else if (name === "ContinueGame")
                    career.resolveLoaded(null);
            }
            catch (e) {
                log.core.error("the career hook for " + name + " failed", e);
            }
            const out = send.apply(this, arguments);
            if (name === "NewCareer" && career.isPending() && !inFlow) {
                const type = career.current();
                setTimeout(() => runFlow(type), 0);
            }
            return out;
        };
        Engine.sendEvent.__swofty = true;
    }

    function addScreens() {
        const ID = m.Screens.ScreenID;
        ID[ID.CareerPicker = PICKER_ID] = "CareerPicker";
        ID[ID.CareerTeams = TEAMS_ID] = "CareerTeams";
        const c = define();
        overlay = { OverlayHost: c.OverlayHost };
        for (const [id, component] of [[PICKER_ID, c.Picker], [TEAMS_ID, c.Teams]]) {
            const entry = { id, parent: ID.None, component };
            m.FrontendData.screens.push(entry);
            m.FrontendData.screensLUT[id] = entry;
        }
    }

    function install(opts) {
        if (installed || !career.hasTypes())
            return Promise.resolve(false);
        installed = true;
        uiRoot = opts.uiRoot;
        return game.loadAll(Object.values(MODULES)).then((loaded) => {
            const out = {};
            const missing = [];
            for (const name of Object.keys(MODULES)) {
                out[name] = loaded[MODULES[name]];
                if (!out[name])
                    missing.push(MODULES[name]);
            }
            if (missing.length) {
                log.core.error("the season picker needs the game's frontend components; missing: " + missing.join(", "));
                installed = false;
                return false;
            }
            m = out;
            h = m.preact.h;
            for (const css of STYLES) {
                try {
                    m.CSSUtil.loadCSS(css);
                }
                catch (e) { }
            }
            try {
                style.link(opts.base + "css/picker.css", "picker-css");
            }
            catch (e) {
                log.core.error("cannot load the picker's stylesheet", e);
            }
            addScreens();
            hookNavigation();
            hookEngine();
            log.core.info("season picker installed: " + career.list().length + " career type(s) including stock");
            return true;
        });
    }

    function setCalls(overrides) {
        calls = Object.assign({}, calls, overrides || {});
    }

    exports.install = install;
    exports.setCalls = setCalls;
    exports.PICKER_ID = PICKER_ID;
    exports.TEAMS_ID = TEAMS_ID;
    exports.state = () => ({ selected, teamPick, inFlow, flowTeam });
});
