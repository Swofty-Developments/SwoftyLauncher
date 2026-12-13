// Loopback and coui:// requests for the core: one XMLHttpRequest wrapper with a timeout, used by the options bridge,
// the registry read and the main menu's home panel.
define(["require", "exports"], function (require, exports) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const TIMEOUT_MS = 5000;

    function request(method, url, body, timeoutMs) {
        return new Promise((resolve, reject) => {
            let finished = false;
            let guard = 0;
            const finish = (err, reply) => {
                if (finished)
                    return;
                finished = true;
                clearTimeout(guard);
                if (err)
                    reject(err);
                else
                    resolve(reply);
            };
            const limit = timeoutMs === undefined ? TIMEOUT_MS : timeoutMs;
            if (limit)
                guard = setTimeout(() => finish(new Error("no reply in " + limit / 1000 + " s")), limit);
            try {
                const xhr = new XMLHttpRequest();
                xhr.open(method, url, true);
                if (body !== undefined)
                    xhr.setRequestHeader("Content-Type", "text/plain");
                xhr.onreadystatechange = () => {
                    if (xhr.readyState !== 4)
                        return;
                    let json = null;
                    try {
                        json = JSON.parse(xhr.responseText);
                    }
                    catch (e) { }
                    finish(null, { status: xhr.status, text: xhr.responseText, json });
                };
                xhr.send(body === undefined ? null : (typeof body === "string" ? body : JSON.stringify(body)));
            }
            catch (e) {
                finish(e);
            }
        });
    }

    function failure(reply) {
        const err = new Error("HTTP " + reply.status + (reply.json && reply.json.error ? ": " + reply.json.error : ""));
        err.status = reply.status;
        return err;
    }

    function readText(url) {
        return request("GET", url, undefined, 0).then((reply) => {
            if ((reply.status === 0 || (reply.status >= 200 && reply.status < 300)) && reply.text)
                return reply.text;
            throw new Error("status " + reply.status);
        });
    }

    function loopback(url) {
        return typeof url === "string" && /^http:\/\/127\.0\.0\.1:\d+\//.test(url) ? url : null;
    }

    exports.request = request;
    exports.failure = failure;
    exports.readText = readText;
    exports.loopback = loopback;
});
