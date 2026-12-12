define(["require", "exports", "../lib/data"], function (require, exports, data) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const FLAGS = {
        0: "none",
        1: "session-end",
        2: "chequered",
        3: "session-start",
        4: "red",
        12: "safety-car",
        13: "safety-car-ending",
        14: "safety-car-ended",
        15: "vsc",
        16: "vsc-ending",
        17: "vsc-ended",
        89: "yellow",
        161: "yellow-ended",
        162: "red-ended",
    };
    const KINDS = {
        P1: "practice", P2: "practice", P3: "practice",
        Q1: "qualifying", Q2: "qualifying", Q3: "qualifying",
        SQ1: "sprint-qualifying", SQ2: "sprint-qualifying", SQ3: "sprint-qualifying",
        Sprint: "sprint",
        Race: "race",
    };
    const SESSION_STATES = {
        0: "inactive",
        1: "active",
        2: "waiting-for-lights",
        3: "chequered",
        4: "finishing",
        5: "finished",
    };
    const TYRES = { 0: "hard", 1: "medium", 2: "soft", 3: "inter", 4: "wet" };
    const STATUS = { 0: "running", 1: "finished", 2: "lapped", 3: "dnf" };
    const SECTOR_STATES = {
        0: "open",
        1: "done",
        2: "session-best",
        3: "personal-best",
        4: "pit-out",
        5: "race-start",
        6: "stopped",
        7: "pit-in",
        8: "personal-best",
    };
    const WEEKEND_TYPES = { 0: "normal", 1: "sprint", 2: "rqf" };
    const CAR_PROPS = ["carID", "driverID", "racePosition", "startingPosition", "lapCount", "lapsBehind", "timeDeltaFromLead",
        "bestLapTime", "lastLapTime", "sector1Time", "sector2Time", "sector3Time", "sector1State", "sector2State", "sector3State",
        "tyresType", "tyreWearPercentage", "pitStopHadNum", "inPits", "inGarage", "penaltyTime", "hasFinished",
        "raceCompleteState", "isPlayer"];
    const DRIVER_PROPS = ["driverFirstName", "driverLastName", "driverFullName", "driverCode", "teamID", "staffID"];
    const TEAM_PROPS = ["teamName", "formula", "driver1ID", "driver2ID"];
    const PLAYER_PROPS = ["index", "driverIndex", "racePos", "lapCount", "speed", "gear", "RPM", "DRSState", "ersState",
        "ersCharge", "ersDeploy", "batteryPercentage", "fuelPercentage", "lapsWithFuelLoad", "distanceToPit", "isFinalLapOfRace"];
    const SIM_PROPS = ["sessionState", "currentLap", "overallLaps", "timeRemaining", "isSimPaused", "safetyCarActive",
        "virtualSafetyCarActive", "fastestLapTime", "fastestLapDriverID", "focusedDriver", "trackTemp", "ambientTemp",
        "waterOnTrack", "playerTeamID"];
    const MAX_CARS = 40;

    let stageNames = null;
    let sender = null;
    let teamImage = null;
    const session = {
        stage: null,
        stageName: null,
        kind: null,
        state: null,
        inWeekend: false,
        inSession: false,
        weekendType: null,
        lap: null,
        totalLaps: null,
        timeRemaining: null,
        paused: false,
        flag: Object.freeze({ type: 0, name: "none", sector: null }),
        safetyCar: false,
        vsc: false,
        fastestLap: null,
        focusedCar: null,
        trackId: null,
        trackName: null,
        raceName: null,
        country: null,
        trackTemp: null,
        airTemp: null,
        wetness: null,
        playerTeamId: null,
    };
    let cars = [];
    let carsFrom = null;
    let player = [];
    const drivers = new Map();
    const teams = new Map();

    function setStageNames(gameTypes) {
        const e = gameTypes && gameTypes.EWeekendStage;
        stageNames = e && typeof e === "object" ? e : null;
    }

    function setTeamImage(fn) {
        teamImage = typeof fn === "function" ? fn : null;
    }

    function stageName(stage) {
        if (stage === null || stage === undefined)
            return null;
        if (stageNames && typeof stageNames[stage] === "string")
            return stageNames[stage];
        return String(stage);
    }

    function kindOf(name) {
        return name && Object.prototype.hasOwnProperty.call(KINDS, name) ? KINDS[name] : null;
    }

    function truthy(v) {
        return v === true || v === 1;
    }

    function num(v) {
        return typeof v === "number" && isFinite(v) ? v : null;
    }

    function time(v) {
        const n = num(v);
        return n !== null && n > 0 ? n : null;
    }

    function str(v) {
        return typeof v === "string" && v !== "" ? v : null;
    }

    function flagOf(type, sector) {
        return Object.freeze({ type, name: FLAGS[type] || String(type), sector: sector === undefined ? null : sector });
    }

    function driver(id) {
        if (id === null || id === undefined)
            return null;
        const key = String(id);
        let d = drivers.get(key);
        if (d)
            return d;
        const v = data.getMany(["DriverData", key], DRIVER_PROPS);
        if (v.driverLastName === undefined && v.driverFullName === undefined)
            return null;
        const staffId = num(v.staffID);
        const number = staffId !== null ? num(data.get(["Staff", String(staffId)], "driverNumber", null)) : null;
        d = Object.freeze({
            id: Number(key),
            firstName: str(v.driverFirstName),
            lastName: str(v.driverLastName),
            fullName: str(v.driverFullName),
            code: str(v.driverCode),
            number,
            teamId: num(v.teamID),
            staffId,
        });
        drivers.set(key, d);
        return d;
    }

    function team(id) {
        if (id === null || id === undefined)
            return null;
        const key = String(id);
        let t = teams.get(key);
        if (t)
            return t;
        const v = data.getMany(["Teams", "TeamsList", key], TEAM_PROPS);
        if (v.teamName === undefined)
            return null;
        const tid = Number(key);
        const logos = teamImage ? teamImage(tid) : {};
        t = Object.freeze({
            id: tid,
            name: str(v.teamName),
            colour: "var(--team" + tid + ")",
            className: "team" + tid,
            formula: num(v.formula),
            driverIds: [num(v.driver1ID), num(v.driver2ID)].filter((x) => x !== null),
            logo: logos.medium || null,
            logoSmall: logos.small || null,
            logoLarge: logos.large || null,
        });
        teams.set(key, t);
        return t;
    }

    function readCar(key) {
        const v = data.getMany(["RaceSim", "RaceStandings", key], CAR_PROPS);
        if (v.carID === undefined || v.carID === null)
            return null;
        const d = driver(v.driverID);
        const t = d ? team(d.teamId) : null;
        const finished = truthy(v.hasFinished);
        return {
            carId: num(v.carID),
            driverId: num(v.driverID),
            teamId: t ? t.id : (d ? d.teamId : null),
            driver: d,
            team: t,
            position: num(v.racePosition),
            startPosition: num(v.startingPosition),
            lap: num(v.lapCount),
            lapsBehind: num(v.lapsBehind),
            gap: num(v.timeDeltaFromLead),
            interval: null,
            lastLap: time(v.lastLapTime),
            bestLap: time(v.bestLapTime),
            sectors: [time(v.sector1Time), time(v.sector2Time), time(v.sector3Time)],
            sectorStates: [SECTOR_STATES[v.sector1State] || null, SECTOR_STATES[v.sector2State] || null, SECTOR_STATES[v.sector3State] || null],
            tyre: TYRES[v.tyresType] || null,
            tyreWear: num(v.tyreWearPercentage),
            tyreAge: null,
            stops: num(v.pitStopHadNum),
            inPit: truthy(v.inPits),
            inGarage: truthy(v.inGarage),
            penalty: num(v.penaltyTime),
            finished,
            status: STATUS[v.raceCompleteState] || (finished ? "finished" : "running"),
            isPlayer: truthy(v.isPlayer),
        };
    }

    const stints = new Map();

    function tyreAge(car, prev) {
        if (car.carId === null || car.lap === null)
            return null;
        if (!prev) {
            if (!stints.has(car.carId))
                stints.set(car.carId, car.stops === 0 && (session.kind === "race" || session.kind === "sprint") ? 0 : null);
        }
        else if (car.stops !== prev.stops || car.tyre !== prev.tyre) {
            stints.set(car.carId, car.lap);
        }
        const start = stints.get(car.carId);
        return start === null || start === undefined ? null : Math.max(0, car.lap - start);
    }

    function readCars() {
        const keys = data.children(["RaceSim", "RaceStandings"], { prop: "carID", limit: MAX_CARS, sort: "carID" });
        const out = [];
        for (const key of keys) {
            const car = readCar(key);
            if (car)
                out.push(car);
        }
        out.sort((a, b) => (a.position === null ? 999 : a.position) - (b.position === null ? 999 : b.position));
        const before = new Map(cars.map((c) => [c.carId, c]));
        for (let i = 0; i < out.length; ++i) {
            const car = out[i];
            car.tyreAge = tyreAge(car, before.get(car.carId));
            const ahead = out[i - 1];
            if (ahead && car.gap !== null && ahead.gap !== null && !car.lapsBehind && !ahead.lapsBehind)
                car.interval = car.gap - ahead.gap;
            Object.freeze(car.sectors);
            Object.freeze(car.sectorStates);
            Object.freeze(car);
        }
        return out;
    }

    function readPlayer() {
        const out = [];
        for (const name of ["PlayerCar1", "PlayerCar2"]) {
            const v = data.getMany(["RaceSim", name], PLAYER_PROPS);
            if (v.index === undefined && v.speed === undefined)
                continue;
            out.push(Object.freeze({
                index: num(v.index),
                position: num(v.racePos),
                lap: num(v.lapCount),
                speed: num(v.speed),
                gear: num(v.gear),
                rpm: num(v.RPM),
                drs: v.DRSState === undefined ? null : v.DRSState,
                ersMode: v.ersState === undefined ? null : v.ersState,
                ersCharge: num(v.ersCharge),
                ersDeploy: num(v.ersDeploy),
                battery: num(v.batteryPercentage),
                fuel: num(v.fuelPercentage),
                fuelLaps: num(v.lapsWithFuelLoad),
                distanceToPit: num(v.distanceToPit),
                finalLap: truthy(v.isFinalLapOfRace),
            }));
        }
        return out;
    }

    function readTrack() {
        const v = data.getMany(["Weekend", "TrackData"], ["trackID", "name", "raceName", "country"]);
        session.trackId = num(v.trackID);
        session.trackName = str(v.name);
        session.raceName = str(v.raceName);
        session.country = str(v.country);
        session.weekendType = WEEKEND_TYPES[data.get(["Weekend"], "weekendType", null)] || null;
    }

    function setFlag(type, sector, emit) {
        const flag = Number(type) || 0;
        if (flag === session.flag.type)
            return;
        const previous = session.flag;
        session.flag = flagOf(flag, sector);
        emit("flag", { type: flag, name: session.flag.name, sector: session.flag.sector, previous: previous.name });
    }

    function flagFrom(context, emit) {
        setFlag(data.get(context, "type", 0), data.get(context, "sector", null), emit);
    }

    function onStage(stage, emit) {
        const previous = session.stage;
        const previousName = session.stageName;
        const previousKind = session.kind;
        const wasWeekend = session.inWeekend;
        session.stage = stage;
        session.stageName = stageName(stage);
        session.kind = kindOf(session.stageName);
        session.inWeekend = stage !== null;
        session.inSession = !!session.kind;
        if (session.inSession || !session.inWeekend) {
            session.fastestLap = null;
            drivers.clear();
            teams.clear();
            stints.clear();
            cars = [];
            player = [];
            carsFrom = session.inSession ? Object.freeze({ stage, name: session.stageName, kind: session.kind }) : null;
        }
        if (session.inWeekend)
            readTrack();
        emit("stage", { stage, name: session.stageName, kind: session.kind, previous, previousName });
        if (previousKind)
            emit("session:end", { stage: previous, name: previousName, kind: previousKind });
        if (session.inWeekend && !wasWeekend)
            emit("weekend:start", { stage, name: session.stageName, trackId: session.trackId });
        if (!session.inWeekend && wasWeekend)
            emit("weekend:end", { stage: previous, name: previousName });
        if (session.kind)
            emit("session:start", { stage, name: session.stageName, kind: session.kind });
    }

    function compare(before, after, emit) {
        const old = new Map();
        for (const car of before)
            old.set(car.carId, car);
        for (const car of after) {
            const prev = old.get(car.carId);
            if (!prev)
                continue;
            if (car.lap !== null && prev.lap !== null && car.lap > prev.lap)
                emit("lap", { carId: car.carId, driverId: car.driverId, lap: car.lap, position: car.position, time: car.lastLap });
            if (car.inPit && !prev.inPit)
                emit("pit:in", { carId: car.carId, driverId: car.driverId, lap: car.lap });
            if (!car.inPit && prev.inPit)
                emit("pit:out", { carId: car.carId, driverId: car.driverId, lap: car.lap, tyre: car.tyre, stops: car.stops });
            if (car.status === "dnf" && prev.status !== "dnf")
                emit("retirement", { carId: car.carId, driverId: car.driverId, lap: car.lap });
            if (session.kind === "race" || session.kind === "sprint") {
                if (car.position !== null && prev.position !== null && car.position < prev.position && !car.inPit) {
                    const passed = after.filter((o) => o !== car && o.position !== null && o.position > car.position && old.get(o.carId) && old.get(o.carId).position !== null && old.get(o.carId).position < prev.position && !o.inPit && o.status === "running");
                    for (const o of passed)
                        emit("overtake", { carId: car.carId, driverId: car.driverId, position: car.position, passedCarId: o.carId, passedDriverId: o.driverId });
                }
            }
        }
    }

    function poll(emit) {
        const stage = data.get(["Weekend"], "currentStage", null);
        if (stage !== session.stage)
            onStage(stage, emit);
        if (!session.inWeekend)
            return;
        const sim = data.getMany(["RaceSim"], SIM_PROPS);
        session.state = SESSION_STATES[sim.sessionState] || null;
        session.lap = num(sim.currentLap);
        session.totalLaps = num(sim.overallLaps);
        session.timeRemaining = num(sim.timeRemaining);
        session.paused = truthy(sim.isSimPaused);
        session.safetyCar = truthy(sim.safetyCarActive);
        session.vsc = truthy(sim.virtualSafetyCarActive);
        session.focusedCar = num(sim.focusedDriver);
        session.trackTemp = num(sim.trackTemp);
        session.airTemp = num(sim.ambientTemp);
        session.wetness = num(sim.waterOnTrack);
        session.playerTeamId = num(sim.playerTeamID);
        flagFrom(["RaceSim", "FlagState"], emit);
        if (!session.inSession)
            return;
        const before = cars;
        cars = readCars();
        player = readPlayer();
        compare(before, cars, emit);
        const fastestDriver = num(sim.fastestLapDriverID);
        const fastestTime = time(sim.fastestLapTime);
        const prev = session.fastestLap;
        if (fastestDriver !== null && fastestTime !== null && (!prev || prev.driverId !== fastestDriver || prev.time !== fastestTime)) {
            const car = cars.find((c) => c.driverId === fastestDriver) || null;
            session.fastestLap = Object.freeze({ driverId: fastestDriver, carId: car ? car.carId : null, time: fastestTime, lap: car ? car.lap : null });
            if (prev)
                emit("fastest-lap", { driverId: fastestDriver, carId: session.fastestLap.carId, time: fastestTime, lap: session.fastestLap.lap });
        }
    }

    function snapshot() {
        return Object.freeze(Object.assign({}, session));
    }

    function unique(list) {
        const out = [];
        for (const x of list) {
            if (x && out.indexOf(x) < 0)
                out.push(x);
        }
        return out;
    }

    function follow(carId) {
        if (!sender || typeof carId !== "number")
            return false;
        try {
            sender("SetCameraTarget", carId);
            return true;
        }
        catch (e) {
            return false;
        }
    }

    const view = Object.freeze({
        get session() { return snapshot(); },
        get cars() { return cars.slice(); },
        get player() { return player.slice(); },
        get carsFrom() { return carsFrom; },
        get drivers() { return unique(cars.map((c) => c.driver)); },
        get teams() { return unique(cars.map((c) => c.team)); },
        car(carId) { return cars.find((c) => c.carId === carId) || null; },
        carOfDriver(driverId) { return cars.find((c) => c.driverId === driverId) || null; },
        leader() { return cars.find((c) => c.position === 1) || null; },
        driver,
        team,
        follow,
    });

    exports.FLAGS = FLAGS;
    exports.KINDS = KINDS;
    exports.TYRES = TYRES;
    exports.view = view;
    exports.session = session;
    exports.poll = poll;
    exports.flagFrom = flagFrom;
    exports.setStageNames = setStageNames;
    exports.setTeamImage = setTeamImage;
    exports.setSender = (fn) => { sender = typeof fn === "function" ? fn : null; };
    exports.kindOf = kindOf;
});
