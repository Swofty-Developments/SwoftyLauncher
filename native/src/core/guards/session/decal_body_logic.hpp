#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace runtime::decal_body {

constexpr uint64_t VEHICLE = 0x10;
constexpr uint64_t STATE = 0xd8;
constexpr uint64_t DEACTIVATE = 0xda;
constexpr uint64_t COMPONENT = 0x8;
constexpr uint64_t LIVERY = 0x12a;
constexpr uint64_t LIST = 0x188;
constexpr uint64_t REQUESTED = 0x1d0;
constexpr uint64_t NAME = 0x1d8;
constexpr uint64_t HANDLE = 0x1e8;
constexpr uint64_t HANDLE_RESOURCE = 0x28;
constexpr uint64_t ACTIVE = 0x80;
constexpr uint64_t PENDING_BEGIN = 0x190;
constexpr uint64_t PENDING_END = 0x198;
constexpr uint64_t CHANGED = 0x1a8;
constexpr uint64_t READY = 0x1a9;
constexpr uint8_t STATE_PART = 3;
constexpr uint8_t STATE_BAKE = 4;
constexpr uint8_t STATE_READY = 9;
constexpr uint64_t WAIT_MS = 10000;
constexpr uint32_t TRIES = 3;
constexpr size_t SERVICES = 64;
constexpr size_t NAME_MAX_CHARS = 200;

struct Look {
    bool read = false;
    uint8_t state = 0;
    uint64_t list = 0;
    uint64_t handle = 0;
    bool missing = false;
};

template <class Read> Look look(Read &read, uint64_t service)
{
    Look out;
    if (!read(service + STATE, out.state))
        return out;
    out.read = true;
    if (out.state != STATE_PART) {
        if (out.state == STATE_BAKE)
            read(service + HANDLE, out.handle);
        return out;
    }
    uint64_t component = 0, begin = 0, end = 0;
    uint8_t deactivate = 0, active = 0, ready = 0, changed = 0;
    if (!read(service + LIST, out.list) || !read(service + HANDLE, out.handle) || !read(service + DEACTIVATE, deactivate) ||
        !read(service + COMPONENT, component) || !component || !read(component + ACTIVE, active) ||
        !read(component + READY, ready) || !read(component + CHANGED, changed) || !read(component + PENDING_BEGIN, begin) ||
        !read(component + PENDING_END, end))
        return out;
    out.missing = !out.handle && !deactivate && active && ready && !changed && begin == end;
    return out;
}

enum class Act : uint8_t { none, retry, skip, resolved };

struct Step {
    Act act = Act::none;
    uint32_t tries = 0;
};

class Tracker {
public:
    Step step(uint64_t service, const Look &look, uint64_t now)
    {
        if (!look.read)
            return {};
        Entry *e = find(service);
        if (look.state != STATE_PART) {
            Step out;
            if (e && e->tries && look.state == STATE_BAKE && look.handle)
                out = {Act::resolved, e->tries};
            if (e)
                *e = {};
            return out;
        }
        if (e && e->list != look.list)
            *e = {};
        if (e && !e->service)
            e = nullptr;
        if (!e) {
            if (!look.missing)
                return {};
            e = &take();
            *e = {service, look.list, now, now, 0};
            return {};
        }
        e->seen = now;
        if (!look.missing) {
            e->since = 0;
            if (look.handle && e->tries) {
                const Step out{Act::resolved, e->tries};
                *e = {};
                return out;
            }
            return {};
        }
        if (!e->since) {
            e->since = now;
            return {};
        }
        if (now - e->since < WAIT_MS)
            return {};
        if (e->tries < TRIES) {
            e->since = now;
            return {Act::retry, ++e->tries};
        }
        const Step out{Act::skip, e->tries};
        *e = {};
        return out;
    }

    bool idle() const
    {
        for (const Entry &e : entries_)
            if (e.service)
                return false;
        return true;
    }

private:
    struct Entry {
        uint64_t service = 0, list = 0, since = 0, seen = 0;
        uint32_t tries = 0;
    };

    Entry *find(uint64_t service)
    {
        for (Entry &e : entries_)
            if (e.service == service)
                return &e;
        return nullptr;
    }

    Entry &take()
    {
        Entry *oldest = &entries_[0];
        for (Entry &e : entries_) {
            if (!e.service)
                return e;
            if (e.seen < oldest->seen)
                oldest = &e;
        }
        return *oldest;
    }

    std::array<Entry, SERVICES> entries_{};
};

template <class Read> void material(Read &read, uint64_t service, char (&out)[NAME_MAX_CHARS])
{
    auto say = [&](const char *words) {
        size_t i = 0;
        for (; words[i] && i + 1 < NAME_MAX_CHARS; i++)
            out[i] = words[i];
        out[i] = 0;
    };
    uint64_t at = 0;
    if (!read(service + NAME, at) || !at)
        return say("(not read)");
    for (size_t i = 0; i + 1 < NAME_MAX_CHARS; i++) {
        char c = 0;
        if (!read(at + i, c))
            return say("(not read)");
        out[i] = c;
        if (!c)
            return;
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.' ||
                           c == '/' || c == '-' || c == '=' || c == ':' || c == '<' || c == '>';
        if (!plain)
            return say("(text)");
    }
    out[NAME_MAX_CHARS - 1] = 0;
}

struct Handle {
    uint64_t handle = 0, resource = 0;
};

template <class Read> Handle handle(Read &read, uint64_t service)
{
    Handle out;
    if (read(service + HANDLE, out.handle) && out.handle)
        read(out.handle + HANDLE_RESOURCE, out.resource);
    return out;
}

}
