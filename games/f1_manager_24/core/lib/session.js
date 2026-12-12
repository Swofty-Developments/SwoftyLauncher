// Race weekend state and the events derived from it by polling the DataStore: weekend and session changes, laps,
// flags and pit stops.
define(["require", "exports", "./data"], function (require, exports, data) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const FLAG_NAMES = {
        0: "None",
        1: "SessionEnd",
        2: "ChequeredFlag",
        3: "SessionStart",
        4: "RedFlag",
        12: "SafetyCarStart",
        13: "SafetyCarEndingSoon",
        14: "SafetyCarEnded",
        15: "VirtualSafetyCarStart",
        16: "VirtualSafetyCarEndingSoon",
        17: "VirtualSafetyCarEnded",
        89: "YellowFlag",
        161: "YellowFlagEnded",
        162: "RedFlagEnded",
    };
    const CAR_PROPS = ["carID", "driverID", "racePosition", "lapCount", "inPits", "inGarage", "lastLapTime", "bestLapTime", "raceCompleteState"];
    const MAX_CARS = 32;

    let stageNames = null;
    const state = {
        stage: null,
        stageName: null,
        inWeekend: false,
        inSession: false,
        flag: 0,
        flagName: "None",
        flagSector: null,
        lap: null,
        totalLaps: null,
        timeRemaining: null,
        paused: false,
        cars: [],
    };
    const cars = new Map();

    function setStageNames(gameTypes) {
        const e = gameTypes && gameTypes.EWeekendStage;
        stageNames = e && typeof e === "object" ? e : null;
    }

    function nameOf(stage) {
        if (stage === null || stage === undefined)
            return null;
        if (stageNames && typeof stageNames[stage] === "string")
            return stageNames[stage];
        return String(stage);
    }

    function kindOf(name) {
        const n = String(name || "").toLowerCase();
        if (!n)
            return null;
        if (n.indexOf("sprintquali") >= 0 || n.indexOf("sprint_quali") >= 0 || n.indexOf("shootout") >= 0)
            return "sprint-qualifying";
        if (n.indexOf("quali") >= 0)
            return "qualifying";
        if (n.indexOf("sprint") >= 0)
            return "sprint";
        if (n.indexOf("practice") >= 0 || /^fp\d/.test(n))
            return "practice";
        if (n.indexOf("race") >= 0)
            return "race";
        return null;
    }

    function truthy(v) {
        return v === true || v === 1;
    }

    function readCars() {
        let ids = data.children(["RaceSim", "RaceStandings"], { prop: "carID", limit: MAX_CARS });
        const out = [];
        for (const id of ids) {
            const v = data.getMany(["RaceSim", "RaceStandings", id], CAR_PROPS);
            if (v.carID === undefined || v.carID === null)
                continue;
            out.push({
                id: String(id),
                carId: v.carID,
                driverId: v.driverID,
                position: v.racePosition,
                lap: v.lapCount,
                inPits: truthy(v.inPits),
                inGarage: truthy(v.inGarage),
                lastLapTime: v.lastLapTime,
                bestLapTime: v.bestLapTime,
                finished: v.raceCompleteState,
            });
        }
        return out;
    }

    function poll(emit) {
        const stage = data.get(["Weekend"], "currentStage", null);
        if (stage !== state.stage) {
            const previous = state.stage;
            const previousKind = kindOf(state.stageName);
            const wasWeekend = state.inWeekend;
            state.stage = stage;
            state.stageName = nameOf(stage);
            state.kind = kindOf(state.stageName);
            state.inWeekend = stage !== null;
            state.inSession = !!state.kind;
            cars.clear();
            emit("stage", { stage, name: state.stageName, kind: state.kind, previous });
            if (previousKind)
                emit("session:end", { stage: previous, name: nameOf(previous), kind: previousKind });
            if (state.inWeekend && !wasWeekend)
                emit("weekend:start", { stage, name: state.stageName });
            if (!state.inWeekend && wasWeekend)
                emit("weekend:end", { stage: previous, name: nameOf(previous) });
            if (state.kind)
                emit("session:start", { stage, name: state.stageName, kind: state.kind });
        }
        if (!state.inWeekend)
            return;
        const sim = data.getMany(["RaceSim"], ["currentLap", "overallLaps", "timeRemaining", "isSimPaused"]);
        state.lap = sim.currentLap === undefined ? null : sim.currentLap;
        state.totalLaps = sim.overallLaps === undefined ? null : sim.overallLaps;
        state.timeRemaining = sim.timeRemaining === undefined ? null : sim.timeRemaining;
        state.paused = truthy(sim.isSimPaused);
        const flag = data.get(["RaceSim", "FlagState"], "type", 0);
        if (flag !== state.flag) {
            const previous = state.flag;
            state.flag = flag;
            state.flagName = FLAG_NAMES[flag] || String(flag);
            state.flagSector = data.get(["RaceSim", "FlagState"], "sector", null);
            emit("flag", { type: flag, name: state.flagName, sector: state.flagSector, previous, previousName: FLAG_NAMES[previous] || String(previous) });
        }
        if (!state.inSession)
            return;
        const list = readCars();
        state.cars = list;
        for (const car of list) {
            const before = cars.get(car.id);
            cars.set(car.id, car);
            if (!before)
                continue;
            if (typeof car.lap === "number" && typeof before.lap === "number" && car.lap > before.lap)
                emit("lap", { carId: car.carId, driverId: car.driverId, lap: car.lap, position: car.position, lastLapTime: car.lastLapTime });
            if (car.inPits && !before.inPits)
                emit("pit:in", { carId: car.carId, driverId: car.driverId, lap: car.lap });
            if (!car.inPits && before.inPits)
                emit("pit:out", { carId: car.carId, driverId: car.driverId, lap: car.lap });
        }
    }

    exports.FLAG_NAMES = FLAG_NAMES;
    exports.state = state;
    exports.poll = poll;
    exports.setStageNames = setStageNames;
    exports.kindOf = kindOf;
});
