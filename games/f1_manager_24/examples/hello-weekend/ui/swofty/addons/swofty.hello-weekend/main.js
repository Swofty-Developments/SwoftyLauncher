define(["require", "exports"], function (require, exports) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const CORNERS = ["top-right", "top-left", "bottom-left", "bottom-right"];

    function sessionLabel(session) {
        switch (session.kind) {
            case "practice": return "Practice";
            case "qualifying": return "Qualifying";
            case "sprint-qualifying": return "Sprint Qualifying";
            case "sprint": return "Sprint";
            case "race": return "Race";
            default: return session.stageName || "Race weekend";
        }
    }

    function lapLabel(session) {
        if (session.lap === null)
            return "-";
        return session.totalLaps ? session.lap + " / " + session.totalLaps : String(session.lap);
    }

    exports.load = function (api) {
        const h = api.h;
        const corner = CORNERS.indexOf(api.option("corner")) >= 0 ? api.option("corner") : "top-right";
        const showFlag = api.option("show_flag", true) !== false;
        let laps = 0;
        let lastFlag = "None";

        api.css("main.css");

        const box = () => {
            const s = api.session;
            return h("div", { className: "hello-weekend" },
                h("div", { className: "hello-weekend-title" }, "HELLO WEEKEND"),
                h("div", { className: "hello-weekend-row" },
                    h("span", { className: "hello-weekend-label" }, sessionLabel(s)),
                    h("span", { className: "hello-weekend-value" }, "Lap " + lapLabel(s))),
                showFlag ? h("div", { className: "hello-weekend-flag hello-weekend-flag-" + s.flagName }, s.flagName) : null);
        };
        api.slots.mount("weekend." + corner, () => api.ui.ticker(250, box));

        api.on("lap", () => { laps++; });
        api.on("flag", (e) => {
            lastFlag = e.name;
            api.log.info("flag " + e.previousName + " -> " + e.name);
        });
        api.on("session:start", (e) => api.log.info("session " + e.name + " (" + e.kind + ") started"));

        api.menu.addPage({
            id: "hello",
            title: "Hello",
            render: () => h("div", { className: "hello-weekend-page" },
                h("div", { className: "hello-weekend-page-title" }, "Hello from " + api.addon.name + " " + api.addon.version),
                h("div", null, "Box corner: " + corner + ", flag " + (showFlag ? "shown" : "hidden") + "."),
                h("div", null, laps + " laps completed by all cars since the view loaded; last flag " + lastFlag + ".")),
        });

        api.log.info("loaded in " + api.screen.view + ", box in weekend." + corner);
    };
});
