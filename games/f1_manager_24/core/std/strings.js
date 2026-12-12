define(["require", "exports", "../lib/log"], function (require, exports, log) {
    "use strict";
    Object.defineProperty(exports, "__esModule", { value: true });

    const strings = new Map();
    let System = null;
    let Localisation = null;

    function language() {
        try {
            const code = System && System.LanguageCode && System.LanguageCode[System.getLanguage()];
            return typeof code === "string" ? code : "en";
        }
        catch (e) {
            return "en";
        }
    }

    function lookup(key) {
        const entry = strings.get(key);
        if (!entry)
            return undefined;
        const lang = language();
        if (typeof entry.data[lang] === "string")
            return entry.data[lang];
        return typeof entry.data.en === "string" ? entry.data.en : undefined;
    }

    function tokenOf(str) {
        return typeof str === "string" && str.length > 2 && str.charAt(0) === "[" && str.charAt(str.length - 1) === "]" ? str.slice(1, -1) : null;
    }

    const STRING_LITERAL = /^\[STRING_LITERAL:Value=\|([^|]*)\|\]$/;

    function unresolved(out, raw) {
        return out === raw || (out.length > 1 && out.charAt(0) === "!" && out.charAt(out.length - 1) === "!");
    }

    function display(raw) {
        if (typeof raw !== "string" || raw === "")
            return { value: null, ok: true };
        if (tokenOf(raw) === null)
            return { value: raw, ok: true };
        let out = null;
        let ok = true;
        try {
            out = Localisation && typeof Localisation.translate === "function" ? Localisation.translate(raw) : null;
        }
        catch (e) {
            ok = false;
        }
        if (typeof out === "string" && out !== "" && !unresolved(out, raw))
            return { value: out, ok: true };
        const m = STRING_LITERAL.exec(raw);
        if (m)
            return { value: m[1], ok: true };
        return { value: raw, ok: ok && !!Localisation };
    }

    function literal(text) {
        return "|" + String(text).replace(/[|\[\]]/g, "") + "|";
    }

    function nested(str) {
        if (str.indexOf("[", 1) < 0)
            return null;
        let changed = false;
        const inner = str.slice(1, -1).replace(/\[([A-Za-z0-9_]+)\]/g, (whole, key) => {
            const value = lookup(key);
            if (value === undefined)
                return whole;
            changed = true;
            return literal(value);
        });
        return changed ? "[" + inner + "]" : null;
    }

    function install(localisation, system) {
        System = system || null;
        Localisation = localisation || null;
        if (!Localisation || typeof Localisation.translate !== "function" || Localisation.translate.__swofty)
            return !!(Localisation && Localisation.translate && Localisation.translate.__swofty);
        const translate = Localisation.translate;
        const wrapped = function (str) {
            const key = strings.size ? tokenOf(str) : null;
            if (key !== null) {
                const value = lookup(key);
                if (value !== undefined)
                    return value;
                const rewritten = nested(str);
                if (rewritten !== null)
                    return translate.call(this, rewritten);
            }
            return translate.apply(this, arguments);
        };
        wrapped.__swofty = true;
        Localisation.translate = wrapped;
        const exists = Localisation.doesTextSymbolExist;
        if (typeof exists === "function") {
            const wrappedExists = function (id) {
                const key = tokenOf(id) || id;
                if (strings.has(key))
                    return true;
                return exists.apply(this, arguments);
            };
            wrappedExists.__swofty = true;
            Localisation.doesTextSymbolExist = wrappedExists;
        }
        return true;
    }

    function set(key, data, owner) {
        if (typeof key !== "string" || !key || !data || typeof data !== "object") {
            log.core.warn("string record " + key + " from " + owner + " has no text");
            return null;
        }
        const previous = strings.get(key);
        if (previous && previous.owner !== owner)
            log.core.warn("string " + key + ": " + owner + " replaces " + previous.owner);
        const entry = { owner, data };
        strings.set(key, entry);
        return { remove() { if (strings.get(key) === entry) strings.delete(key); } };
    }

    function removeOwner(owner) {
        for (const [key, entry] of Array.from(strings.entries())) {
            if (entry.owner === owner)
                strings.delete(key);
        }
    }

    exports.install = install;
    exports.set = set;
    exports.removeOwner = removeOwner;
    exports.lookup = lookup;
    exports.nested = nested;
    exports.display = display;
    exports.language = language;
    exports.keys = () => Array.from(strings.keys());
});
