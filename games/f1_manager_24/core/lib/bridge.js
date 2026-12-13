// The options bridge: the launcher's loopback endpoint that holds every addon's option values while the game runs.
// Each Gameface view has its own localStorage, so this is how a change made in one view reaches the others and the
// launcher. GET returns { options: { <addon>: { <key>: value } } }; POST { addon, key, value } saves one and returns
// the same. One poll at a time, once a second; a reply that started before a newer local change is dropped.
define(["require", "exports"], function (require, exports) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const POLL_MS = 1000;
    const RETRY_MAX_MS = 10000;
    const TIMEOUT_MS = 5000;
    let url = null;
    let handlers = null;
    let busy = false;
    let timer = 0;
    let failures = 0;
    let connected = false;
    let generation = 0;

    function request(method, body, done) {
        let finished = false;
        let guard = 0;
        const finish = (err, options) => {
            if (finished)
                return;
            finished = true;
            clearTimeout(guard);
            done(err, options);
        };
        guard = setTimeout(() => finish(new Error("no reply in " + TIMEOUT_MS / 1000 + " s")), TIMEOUT_MS);
        try {
            const xhr = new XMLHttpRequest();
            xhr.open(method, url, true);
            if (body !== undefined)
                xhr.setRequestHeader("Content-Type", "text/plain");
            xhr.onreadystatechange = () => {
                if (xhr.readyState !== 4)
                    return;
                let reply = null;
                try {
                    reply = JSON.parse(xhr.responseText);
                }
                catch (e) { }
                if (xhr.status !== 200) {
                    const err = new Error("HTTP " + xhr.status + (reply && reply.error ? ": " + reply.error : ""));
                    err.status = xhr.status;
                    return finish(err);
                }
                if (reply === null)
                    return finish(new Error("the reply is not JSON"));
                if (!reply || !reply.options || typeof reply.options !== "object")
                    return finish(new Error("the reply has no options"));
                finish(null, reply.options);
            };
            xhr.send(body === undefined ? null : JSON.stringify(body));
        }
        catch (e) {
            finish(e);
        }
    }

    function report(err) {
        if (err) {
            failures++;
            if (failures === 1)
                handlers.status(false, err);
            connected = false;
            return;
        }
        if (!connected) {
            connected = true;
            handlers.status(true, null);
        }
        failures = 0;
    }

    function schedule(ms) {
        clearTimeout(timer);
        timer = setTimeout(poll, ms);
    }

    function poll() {
        if (!url)
            return;
        if (busy)
            return schedule(POLL_MS);
        busy = true;
        const started = generation;
        request("GET", undefined, (err, options) => {
            busy = false;
            report(err);
            if (!err && started === generation)
                handlers.state(options);
            schedule(err ? Math.min(RETRY_MAX_MS, POLL_MS * Math.pow(2, failures)) : POLL_MS);
        });
    }

    function set(addon, key, value) {
        if (!url)
            return false;
        const sent = ++generation;
        request("POST", { addon, key, value }, (err, options) => {
            if (err && err.status >= 400 && err.status < 500) {
                handlers.refused(addon, key, err);
                return;
            }
            report(err);
            if (!err && sent === generation)
                handlers.state(options);
        });
        return true;
    }

    function start(address, on) {
        url = typeof address === "string" && /^http:\/\/127\.0\.0\.1:\d+\//.test(address) ? address : null;
        if (!url)
            return false;
        handlers = on;
        schedule(0);
        return true;
    }

    exports.start = start;
    exports.set = set;
    exports.configured = () => !!url;
    exports.connected = () => connected;
});
