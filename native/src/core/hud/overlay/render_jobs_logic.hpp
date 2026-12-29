#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <swofty_api.h>

#include "core/frontend/view_state.hpp"
#include "core/hud/overlay/seq_view.hpp"
#include "core/runtime/json.hpp"
#include "core/runtime/sha256.hpp"

// Videos the launcher renders for addons (render_jobs.cpp; the contract is docs/reference/std/render.md). The core
// writes a job file per request under <data>/render/jobs/<addon>/, reads the launcher's state file beside it, and while
// a job of this game waits writes the 64-byte gate record the launcher reads to know when the player is not driving.
// No game calls, so the unit test runs on the host.

namespace hud::render_jobs {

constexpr size_t JOB_FILE_MAX = size_t(64) << 10;
constexpr size_t STATE_FILE_MAX = size_t(8) << 10;
constexpr size_t PAGE_MAX = 240;
constexpr size_t ADDON_MAX = 128;
constexpr size_t INPUT_DEPTH_MAX = 64;
constexpr size_t STATE_DEPTH_MAX = 4;
constexpr size_t JOB_CHARS = 32;

// A folder or file name of letters, digits, '.', '_' and '-'.
inline bool name_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
}

inline bool addon_ok(std::string_view id)
{
    if (id.empty() || id.size() > ADDON_MAX || id == "." || id == "..")
        return false;
    for (char c : id)
        if (!name_char(c))
            return false;
    return true;
}

inline bool page_ok(std::string_view page, std::string &why)
{
    if (page.empty())
        return why = "the page is empty", false;
    if (page.size() > PAGE_MAX)
        return why = "the page path is longer than " + std::to_string(PAGE_MAX) + " bytes", false;
    if (page.front() == '/')
        return why = "the page is an absolute path; give it relative to the addon's folder", false;
    for (char c : page)
        if (c != '/' && !name_char(c))
            return why = "the page path holds '" + std::string(1, c) +
                         "'; use letters, digits, '.', '_', '-' and '/' between folders",
                   false;
    size_t at = 0;
    for (;;) {
        size_t end = page.find('/', at);
        std::string_view part = page.substr(at, end == std::string_view::npos ? std::string_view::npos : end - at);
        if (part.empty() || part == "." || part == "..")
            return why = "the page path has an empty, '.' or '..' folder", false;
        if (end == std::string_view::npos)
            return true;
        at = end + 1;
    }
}

inline bool job_ok(std::string_view job)
{
    if (job.size() != JOB_CHARS)
        return false;
    for (char c : job)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')))
            return false;
    return true;
}

// The first 32 hex digits of sha256(addon "\n" page "\n" input), the input as the addon gave it.
inline std::string job_id(std::string_view addon, std::string_view page, std::string_view input)
{
    ::runtime::Sha256 h;
    h.update(addon.data(), addon.size());
    h.update("\n", 1);
    h.update(page.data(), page.size());
    h.update("\n", 1);
    h.update(input.data(), input.size());
    return h.finish().substr(0, JOB_CHARS);
}

namespace detail {

inline void ws(std::string_view t, size_t &i)
{
    while (i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '\n' || t[i] == '\r'))
        i++;
}

inline bool digit(std::string_view t, size_t i) { return i < t.size() && t[i] >= '0' && t[i] <= '9'; }

inline bool hex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

inline bool string(std::string_view t, size_t &i)
{
    if (i >= t.size() || t[i] != '"')
        return false;
    i++;
    while (i < t.size()) {
        unsigned char c = static_cast<unsigned char>(t[i++]);
        if (c == '"')
            return true;
        if (c < 0x20)
            return false;
        if (c != '\\')
            continue;
        if (i >= t.size())
            return false;
        char e = t[i++];
        if (e == 'u') {
            for (int k = 0; k < 4; k++, i++)
                if (i >= t.size() || !hex(t[i]))
                    return false;
        } else if (e != '"' && e != '\\' && e != '/' && e != 'b' && e != 'f' && e != 'n' && e != 'r' && e != 't') {
            return false;
        }
    }
    return false;
}

inline bool number(std::string_view t, size_t &i)
{
    if (i < t.size() && t[i] == '-')
        i++;
    if (!digit(t, i))
        return false;
    if (t[i] == '0')
        i++;
    else
        while (digit(t, i))
            i++;
    if (i < t.size() && t[i] == '.') {
        i++;
        if (!digit(t, i))
            return false;
        while (digit(t, i))
            i++;
    }
    if (i < t.size() && (t[i] == 'e' || t[i] == 'E')) {
        i++;
        if (i < t.size() && (t[i] == '+' || t[i] == '-'))
            i++;
        if (!digit(t, i))
            return false;
        while (digit(t, i))
            i++;
    }
    return true;
}

inline bool key(std::string_view t, size_t &i)
{
    ws(t, i);
    if (!string(t, i))
        return false;
    ws(t, i);
    if (i >= t.size() || t[i] != ':')
        return false;
    i++;
    return true;
}

inline bool utf8(std::string_view t)
{
    for (size_t i = 0; i < t.size();) {
        unsigned char c = static_cast<unsigned char>(t[i]);
        size_t n = c < 0x80 ? 0 : (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : (c & 0xf8) == 0xf0 ? 3 : 4;
        if (n == 4 || i + n >= t.size())
            return false;
        uint32_t cp = n == 0 ? c : n == 1 ? (c & 0x1f) : n == 2 ? (c & 0x0f) : (c & 0x07);
        for (size_t k = 1; k <= n; k++) {
            unsigned char d = static_cast<unsigned char>(t[i + k]);
            if ((d & 0xc0) != 0x80)
                return false;
            cp = cp << 6 | (d & 0x3f);
        }
        if ((n == 1 && cp < 0x80) || (n == 2 && cp < 0x800) || (n == 3 && cp < 0x10000) || cp > 0x10ffff ||
            (cp >= 0xd800 && cp < 0xe000))
            return false;
        i += n + 1;
    }
    return true;
}

}

// Strict JSON (RFC 8259) in UTF-8, nested at most max_depth deep, read without recursion: what the launcher's parser
// takes, and safe to hand the core's recursive parser after.
inline bool json_ok(std::string_view t, size_t max_depth)
{
    if (!detail::utf8(t))
        return false;
    std::string open;
    size_t i = 0;
    for (;;) {
        detail::ws(t, i);
        if (i >= t.size())
            return false;
        char c = t[i];
        bool done = true;
        if (c == '{' || c == '[') {
            if (open.size() >= max_depth)
                return false;
            open += c;
            i++;
            detail::ws(t, i);
            if (i < t.size() && t[i] == (c == '{' ? '}' : ']')) {
                open.pop_back();
                i++;
            } else {
                if (c == '{' && !detail::key(t, i))
                    return false;
                done = false;
            }
        } else if (c == '"') {
            if (!detail::string(t, i))
                return false;
        } else if (t.substr(i, 4) == "true" || t.substr(i, 4) == "null") {
            i += 4;
        } else if (t.substr(i, 5) == "false") {
            i += 5;
        } else if (!detail::number(t, i)) {
            return false;
        }
        if (!done)
            continue;
        for (;;) {
            detail::ws(t, i);
            if (open.empty())
                return i == t.size();
            if (i >= t.size())
                return false;
            if (t[i] == ',') {
                i++;
                if (open.back() == '{' && !detail::key(t, i))
                    return false;
                break;
            }
            if (t[i] != (open.back() == '{' ? '}' : ']'))
                return false;
            open.pop_back();
            i++;
        }
    }
}

// The job file: {"version": 1, "addon": ..., "job": ..., "page": ..., "input": <input as given>}. addon and page pass
// addon_ok and page_ok, so they need no escapes.
inline std::string job_file(std::string_view addon, std::string_view job, std::string_view page, std::string_view input)
{
    std::string out = "{\"version\": 1, \"addon\": \"";
    out += addon;
    out += "\", \"job\": \"";
    out += job;
    out += "\", \"page\": \"";
    out += page;
    out += "\", \"input\": ";
    out += input;
    out += "}\n";
    return out;
}

inline const char *state_name(uint32_t s)
{
    return s == SWOFTY_RENDER_QUEUED        ? "queued"
           : s == SWOFTY_RENDER_RENDERING   ? "rendering"
           : s == SWOFTY_RENDER_DONE        ? "done"
           : s == SWOFTY_RENDER_FAILED      ? "failed"
           : s == SWOFTY_RENDER_UNAVAILABLE ? "unavailable"
                                            : "?";
}

// done, failed and unavailable: the launcher does nothing more for the job.
inline bool settled(uint32_t s) { return s == SWOFTY_RENDER_DONE || s == SWOFTY_RENDER_FAILED || s == SWOFTY_RENDER_UNAVAILABLE; }

struct JobState {
    uint32_t state = SWOFTY_RENDER_QUEUED;
    uint32_t frame = 0, frames = 0;
    std::string error;
    // The launcher's own path for the pack, only logged: under Proton it may be a Linux path the game can not open.
    std::string launcher_pack;
};

namespace detail {

inline bool count(const json::Value &v, uint32_t &out)
{
    if (v.type == json::Value::Null)
        return out = 0, true;
    if (v.type != json::Value::Num || !(v.n >= 0) || v.n > 4294967295.0 || std::floor(v.n) != v.n)
        return false;
    out = uint32_t(v.n);
    return true;
}

}

// The launcher's state file. False for a file that is not a whole, valid state (the caller then reports queued). The
// file's "pack" goes to launcher_pack for the log only: the core builds the pack's path from its own data folder.
inline bool parse_state(std::string_view text, JobState &out)
{
    if (text.empty() || text.size() > STATE_FILE_MAX || !json_ok(text, STATE_DEPTH_MAX))
        return false;
    json::Value doc;
    if (!json::parse(std::string(text), doc) || doc.type != json::Value::Obj)
        return false;
    const json::Value &s = doc["state"];
    if (s.type != json::Value::Str)
        return false;
    JobState j;
    j.state = 0;
    for (uint32_t k = SWOFTY_RENDER_QUEUED; k <= SWOFTY_RENDER_UNAVAILABLE; k++)
        if (s.s == state_name(k))
            j.state = k;
    if (!j.state || !detail::count(doc["frame"], j.frame) || !detail::count(doc["frames"], j.frames))
        return false;
    const json::Value &e = doc["error"];
    if (e.type != json::Value::Null && e.type != json::Value::Str)
        return false;
    j.error = e.str();
    const json::Value &p = doc["pack"];
    if (p.type != json::Value::Null && p.type != json::Value::Str)
        return false;
    j.launcher_pack = p.str();
    out = std::move(j);
    return true;
}

// The gate record, <data>/render/gate: 64 bytes, little-endian.
constexpr uint8_t GATE_MAGIC[8] = {0x53, 0x57, 0x47, 0x41, 0x54, 0x45, 0x00, 0x01};
constexpr size_t GATE_BYTES = 64;
enum GateFlag : uint32_t {
    GATE_VIEW_KNOWN = 1,
    GATE_COVERABLE = 2,
    GATE_PAUSED = 4,
    GATE_ONLINE = 8,
};

struct GateRecord {
    uint8_t magic[8];
    uint32_t pid, seq;
    uint64_t unix_ms;
    uint32_t flags, held_ms;
    uint64_t gpu_budget, gpu_usage;
    uint32_t vendor, device;
    uint64_t reserved;
};
static_assert(sizeof(GateRecord) == GATE_BYTES && alignof(GateRecord) == 8);
static_assert(offsetof(GateRecord, pid) == 8 && offsetof(GateRecord, seq) == 12 && offsetof(GateRecord, unix_ms) == 16);
static_assert(offsetof(GateRecord, flags) == 24 && offsetof(GateRecord, held_ms) == 28);
static_assert(offsetof(GateRecord, gpu_budget) == 32 && offsetof(GateRecord, gpu_usage) == 40);
static_assert(offsetof(GateRecord, vendor) == 48 && offsetof(GateRecord, device) == 52 && offsetof(GateRecord, reserved) == 56);

inline void encode_gate(const GateRecord &r, uint8_t out[GATE_BYTES])
{
    auto put = [&](size_t at, uint64_t v, size_t n) {
        for (size_t k = 0; k < n; k++)
            out[at + k] = uint8_t(v >> (8 * k));
    };
    for (size_t k = 0; k < 8; k++)
        out[k] = GATE_MAGIC[k];
    put(offsetof(GateRecord, pid), r.pid, 4);
    put(offsetof(GateRecord, seq), r.seq, 4);
    put(offsetof(GateRecord, unix_ms), r.unix_ms, 8);
    put(offsetof(GateRecord, flags), r.flags, 4);
    put(offsetof(GateRecord, held_ms), r.held_ms, 4);
    put(offsetof(GateRecord, gpu_budget), r.gpu_budget, 8);
    put(offsetof(GateRecord, gpu_usage), r.gpu_usage, 8);
    put(offsetof(GateRecord, vendor), r.vendor, 4);
    put(offsetof(GateRecord, device), r.device, 4);
    put(offsetof(GateRecord, reserved), 0, 8);
}

// The gate's flags from the view the overlay reads (live_hud.hpp from_view): known is flow_seen, hidden_by the live HUD's
// SWOFTY_LIVE_HUD_* bits, view_flags frontend::view::current().flags.
inline uint32_t gate_flags(bool known, uint8_t hidden_by, uint32_t view_flags, bool online)
{
    uint32_t f = 0;
    if (known)
        f |= GATE_VIEW_KNOWN;
    if (hud::seq::coverable(known, hidden_by))
        f |= GATE_COVERABLE;
    if (known && (view_flags & frontend::view::PAUSED))
        f |= GATE_PAUSED;
    if (online)
        f |= GATE_ONLINE;
    return f;
}

// How long the view has been coverable or paused without a break, in ms, saturating.
class Hold {
public:
    uint32_t step(uint32_t flags, uint64_t now_ms)
    {
        if (!(flags & (GATE_COVERABLE | GATE_PAUSED))) {
            on_ = false;
            return 0;
        }
        if (!on_) {
            on_ = true;
            since_ = now_ms;
        }
        uint64_t held = now_ms >= since_ ? now_ms - since_ : 0;
        return held > 0xffffffffull ? 0xffffffffu : uint32_t(held);
    }

private:
    bool on_ = false;
    uint64_t since_ = 0;
};

// Write the record at least this often while a job waits, and at once when the flags change.
constexpr uint64_t GATE_EVERY_MS = 250;

inline bool gate_due(uint32_t flags, uint32_t last_flags, bool written, uint64_t now_ms, uint64_t last_ms)
{
    return !written || flags != last_flags || now_ms - last_ms >= GATE_EVERY_MS;
}

}
