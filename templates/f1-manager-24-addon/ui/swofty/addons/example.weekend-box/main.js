define(["require", "exports"], function (require, exports) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    function leaderName(api) {
        const leader = api.session.cars.find((car) => car.position === 1);
        if (!leader)
            return null;
        return api.data.get(["DriverData", String(leader.driverId)], "driverLastName", null);
    }

    exports.load = function (api) {
        const h = api.h;
        const showLeader = api.option("show_leader", true);

        api.css("main.css");

        const render = () => {
            const s = api.session;
            const lap = s.lap === null ? "-" : s.totalLaps ? s.lap + " / " + s.totalLaps : String(s.lap);
            const leader = showLeader ? leaderName(api) : null;
            return h("div", { className: "weekend-box" },
                h("div", { className: "weekend-box-session" }, s.stageName || "Race weekend"),
                h("div", { className: "weekend-box-lap" }, "Lap " + lap),
                leader ? h("div", { className: "weekend-box-leader" }, "Leader " + leader) : null);
        };

        api.slots.mount("weekend.top-right", () => api.ui.ticker(500, render));
        api.on("session:start", (e) => api.log.info(e.name + " started"));
    };
});
