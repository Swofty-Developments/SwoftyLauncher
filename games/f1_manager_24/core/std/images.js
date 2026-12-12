define(["require", "exports", "../lib/log"], function (require, exports, log) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const VARIANTS = ["small-light", "small-dark", "medium", "large", "large-dark", "minimap", "sectors", "speed", "background"];
    const images = new Map();

    function texture(url) {
        return "'" + url + "'";
    }

    function find(key) {
        const entry = images.get(key);
        return entry ? entry.url : null;
    }

    function wrap(module, name, keyOf, asTexture) {
        const original = module && module[name];
        if (typeof original !== "function" || original.__swofty)
            return false;
        const wrapped = function () {
            if (images.size) {
                try {
                    const url = find(keyOf.apply(null, arguments));
                    if (url)
                        return asTexture ? texture(url) : url;
                }
                catch (e) { }
            }
            return original.apply(this, arguments);
        };
        wrapped.__swofty = true;
        module[name] = wrapped;
        return true;
    }

    function variant(type) {
        const v = VARIANTS[Number(type)];
        return v || "medium";
    }

    function installTracks(TrackUtil) {
        wrap(TrackUtil, "getTrackImage", (id, type) => "track." + id + ".minimap." + variant(type === undefined ? 2 : type), false);
        wrap(TrackUtil, "getTextureURLForTrackImage", (id) => "track." + id + ".banner", true);
        wrap(TrackUtil, "getTextureURLForLargeTrackImage", (id) => "track." + id + ".background", true);
        wrap(TrackUtil, "getFlagTexture", (id) => "track." + id + ".flag", true);
        wrap(TrackUtil, "getTextureURLForScenarioImage", (id, deluxe) => "track." + id + (deluxe ? ".scenario-deluxe" : ".scenario"), true);
    }

    function installTeams(TeamLogoConfig) {
        wrap(TeamLogoConfig, "getSmallIconURLForFTeam", (id) => "team." + id + ".logo-small", true);
        wrap(TeamLogoConfig, "getIconURLForFTeam", (id) => "team." + id + ".logo", true);
        wrap(TeamLogoConfig, "getLargeIconURLForFTeam", (id) => "team." + id + ".logo-large", true);
    }

    function set(key, url, owner) {
        if (typeof key !== "string" || !key || typeof url !== "string" || !url) {
            log.core.warn("image record " + key + " from " + owner + " has no file");
            return null;
        }
        const previous = images.get(key);
        if (previous && previous.owner !== owner)
            log.core.warn("image " + key + ": " + owner + " replaces " + previous.owner);
        const entry = { owner, url };
        images.set(key, entry);
        return { remove() { if (images.get(key) === entry) images.delete(key); } };
    }

    function removeOwner(owner) {
        for (const [key, entry] of Array.from(images.entries())) {
            if (entry.owner === owner)
                images.delete(key);
        }
    }

    function teamLogos(id) {
        return {
            small: find("team." + id + ".logo-small"),
            medium: find("team." + id + ".logo"),
            large: find("team." + id + ".logo-large"),
        };
    }

    exports.VARIANTS = VARIANTS;
    exports.installTracks = installTracks;
    exports.installTeams = installTeams;
    exports.set = set;
    exports.find = find;
    exports.removeOwner = removeOwner;
    exports.teamLogos = teamLogos;
    exports.keys = () => Array.from(images.keys());
});
