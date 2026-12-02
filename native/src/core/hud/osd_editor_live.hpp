#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/hud/slots_logic.hpp"

// The live HUD under the HUD editor. In a session the editor previews the HUD screen the game built for that session
// (HudScreenViewModel::onScreenActivated builds its dynamic layout from hud_layouts/<session>/default), so the game's
// own layout switch moves the selection boxes and not the art. The editor rebuilds that dynamic layout for the tab it
// shows, with the same game function and the same path the HUD screen uses, and builds the session's own path again
// when it closes.
namespace hud::osd {

inline constexpr const char *LIVE_ROOT = "hud_layouts";
inline constexpr const char *LIVE_DEFAULT = "default";
inline constexpr uintptr_t LIVE_DYNAMIC = 0x440, LIVE_CTX = 0x740, LIVE_INDEX_NODE = 0x3f0, LIVE_DATA = 0x290;
inline constexpr uintptr_t PATH_ROOT = 0x0, PATH_PARTS = 0x10, PATH_COUNT = 0x30, PATH_SIZE = 0x38;
inline constexpr size_t PATH_MAX_PARTS = 4;
inline constexpr uintptr_t STR_CHARS = 9;

struct LivePath {
    std::string root;
    std::vector<std::string> parts;

    std::string layout() const { return parts.size() > 1 ? parts.front() : std::string(); }
    std::string text() const
    {
        std::string out = root;
        for (const std::string &p : parts)
            out += "/" + p;
        return out;
    }
    bool operator==(const LivePath &o) const { return root == o.root && parts == o.parts; }
};

inline LivePath live_path(const std::string &root, const std::string &layout)
{
    LivePath p;
    p.root = root.empty() ? LIVE_ROOT : root;
    if (!layout.empty())
        p.parts.push_back(layout);
    p.parts.push_back(LIVE_DEFAULT);
    return p;
}

struct LiveHud {
    uintptr_t dynamic = 0, ctx = 0, dynamic_vt = 0, screen_vt = 0;
    uint64_t serial = 0;
    LivePath session, shown;

    uintptr_t screen() const { return dynamic ? dynamic - LIVE_DYNAMIC : 0; }
    bool known() const { return dynamic && !session.parts.empty(); }
};

inline bool is_live_hud(uintptr_t dynamic, uintptr_t ctx, bool attach_only)
{
    return !attach_only && dynamic > LIVE_DYNAMIC && ctx == dynamic - LIVE_DYNAMIC + LIVE_CTX;
}

inline bool steer(const LiveHud &h, bool open, const std::string &editor_layout, LivePath &want)
{
    if (!h.known())
        return false;
    want = open && !editor_layout.empty() ? live_path(h.session.root, editor_layout) : h.session;
    return !(want == h.shown);
}

template <class Mem> std::string game_text(const slots::Reader<Mem> &r, uintptr_t s)
{
    std::string out;
    if (!s)
        return out;
    for (size_t n = 0; n < 127; n++) {
        char c = 0;
        if (!r.get(s + STR_CHARS + n, c) || !c)
            break;
        out += c;
    }
    return out;
}

template <class Mem> bool read_path(const slots::Reader<Mem> &r, uintptr_t path, LivePath &out)
{
    uint64_t count = 0;
    if (!path || !r.get(path + PATH_COUNT, count) || count == 0 || count > PATH_MAX_PARTS)
        return false;
    LivePath p;
    p.root = game_text(r, r.ptr(path + PATH_ROOT));
    for (uint64_t i = 0; i < count; i++) {
        std::string part = game_text(r, r.ptr(path + PATH_PARTS + i * 8));
        if (part.empty())
            return false;
        p.parts.push_back(part);
    }
    out = p;
    return true;
}

}
