// Swofty Std native's hello (STD-native.md), read by the core itself until lane mp's std.native lands in the runtime
// std: one WebSocket at a time to 127.0.0.1:47830-47839 at /swofty/std/hello, asking for the hello once. Only the
// opening and the hello run as a job of the core's loopback queue (lib/http.js); after that the socket is outside it.
// hello() closes the socket again. connect() keeps it open and hands it over ({ port, socket, hello }, with no handlers
// left on it) for std.native's one persistent socket. A page without WebSocket reads the hello with a plain GET
// (hello() only). Nothing found after three passes resolves to null.
define(["require", "exports", "./http"], function (require, exports, http) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const FIRST_PORT = 47830;
    const LAST_PORT = 47839;
    const PATH = "/swofty/std/hello";
    const NAME = "swofty-std-native";
    const PORT_TIMEOUT_MS = 2000;
    const PASSES = 3;
    const PASS_GAP_MS = 5000;
    let pending = null;

    function ours(hello) {
        return hello && typeof hello === "object" && hello.name === NAME ? hello : null;
    }

    function overSocket(port, keep) {
        return new Promise((resolve) => {
            let socket = null;
            let done = false;
            let timer = 0;
            const finish = (hello) => {
                if (done)
                    return;
                done = true;
                clearTimeout(timer);
                if (socket) {
                    socket.onopen = socket.onmessage = socket.onerror = socket.onclose = null;
                    if (keep && hello)
                        return resolve({ port, socket, hello });
                    try {
                        socket.close();
                    }
                    catch (e) { }
                }
                resolve(keep ? null : hello);
            };
            timer = setTimeout(() => finish(null), PORT_TIMEOUT_MS);
            try {
                socket = new WebSocket("ws://127.0.0.1:" + port + PATH);
                socket.onopen = () => socket.send(JSON.stringify({ id: 1, addon: "swofty.core", capability: "", method: "hello", args: null }));
                socket.onmessage = (e) => {
                    let reply = null;
                    try {
                        reply = JSON.parse(e.data);
                    }
                    catch (err) { }
                    if (reply && reply.id === 1)
                        finish(reply.status === "ok" ? ours(reply.result) : null);
                };
                socket.onerror = () => finish(null);
                socket.onclose = () => finish(null);
            }
            catch (e) {
                finish(null);
            }
        });
    }

    function overGet(port) {
        return http.request("GET", "http://127.0.0.1:" + port + PATH, undefined, PORT_TIMEOUT_MS)
            .then((reply) => (reply.status === 200 ? ours(reply.json) : null), () => null);
    }

    function scan(port, keep) {
        if (port > LAST_PORT)
            return Promise.resolve(null);
        const socket = typeof WebSocket !== "undefined";
        if (keep && !socket)
            return Promise.resolve(null);
        const ask = socket ? () => http.exclusive(() => overSocket(port, keep), null, PORT_TIMEOUT_MS) : () => overGet(port);
        return ask().then((found) => found || scan(port + 1, keep), () => scan(port + 1, keep));
    }

    function attempt(n, keep) {
        return scan(FIRST_PORT, keep).then((found) => {
            if (found || n + 1 >= PASSES)
                return found;
            return new Promise((resolve) => setTimeout(resolve, PASS_GAP_MS)).then(() => attempt(n + 1, keep));
        });
    }

    function hello() {
        if (!pending)
            pending = attempt(0, false);
        return pending;
    }

    function connect() {
        const opened = attempt(0, true);
        if (!pending)
            pending = opened.then((c) => (c ? c.hello : null));
        return opened;
    }

    exports.hello = hello;
    exports.connect = connect;
});
