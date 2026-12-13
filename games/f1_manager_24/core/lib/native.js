// Swofty Std native's hello (STD-native.md), read by the core itself until lane mp's std.native lands in the runtime
// std: one WebSocket at a time to 127.0.0.1:47830-47839 at /swofty/std/hello, asking for the hello once and closing,
// each as one job of the core's loopback queue (lib/http.js) so it never overlaps another loopback request.
// A page without WebSocket reads the same hello with a plain GET. Nothing found after three passes resolves to null.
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

    function overSocket(port) {
        return new Promise((resolve) => {
            let socket = null;
            let done = false;
            let timer = 0;
            const finish = (hello) => {
                if (done)
                    return;
                done = true;
                clearTimeout(timer);
                try {
                    if (socket)
                        socket.close();
                }
                catch (e) { }
                resolve(hello);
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

    function scan(port) {
        if (port > LAST_PORT)
            return Promise.resolve(null);
        const ask = typeof WebSocket !== "undefined" ? () => http.exclusive(() => overSocket(port), null, PORT_TIMEOUT_MS) : () => overGet(port);
        return ask().then((hello) => hello || scan(port + 1), () => scan(port + 1));
    }

    function attempt(n) {
        return scan(FIRST_PORT).then((hello) => {
            if (hello || n + 1 >= PASSES)
                return hello;
            return new Promise((resolve) => setTimeout(resolve, PASS_GAP_MS)).then(() => attempt(n + 1));
        });
    }

    function hello() {
        if (!pending)
            pending = attempt(0);
        return pending;
    }

    exports.hello = hello;
});
