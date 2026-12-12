// The core's own API object, for addon modules that are not the entry module: depend on it relatively, for example
// "../../api" from swofty/addons/<id>/main.js. Entry modules get a scoped API as the argument of load(api) instead.
define(["require", "exports", "./core"], function (require, exports, core) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });
    exports.api = core.api;
    exports.ready = core.ready;
    exports.VERSION = core.VERSION;
});
