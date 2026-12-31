// Host-native unit test for the core's decal material guard (native/src/core/guards/session/decal_body_logic.hpp).
// Built and run by native/test/run_tests.sh decal_body.

#include "core/guards/session/decal_body_logic.hpp"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>

namespace db = runtime::decal_body;

static int failures;

static void expect(bool ok, const char *what)
{
    if (!ok) {
        std::printf("FAIL %s\n", what);
        failures++;
    }
}

static std::map<uint64_t, uint8_t> memory;

template <class V> static void put(uint64_t at, const V &value)
{
    uint8_t bytes[sizeof value];
    std::memcpy(bytes, &value, sizeof value);
    for (size_t i = 0; i < sizeof value; i++)
        memory[at + i] = bytes[i];
}

static const auto peek = [](uint64_t from, auto &to) {
    uint8_t bytes[sizeof to];
    for (size_t i = 0; i < sizeof to; i++) {
        const auto found = memory.find(from + i);
        if (found == memory.end())
            return false;
        bytes[i] = found->second;
    }
    std::memcpy(&to, bytes, sizeof to);
    return true;
};

constexpr uint64_t SERVICE = 0x10000, COMPONENT = 0x20000, HANDLE = 0x30000, NAME = 0x40000;

static void build()
{
    memory.clear();
    put<uint8_t>(SERVICE + db::STATE, db::STATE_PART);
    put<uint64_t>(SERVICE + db::LIST, 7);
    put<uint64_t>(SERVICE + db::HANDLE, 0);
    put<uint8_t>(SERVICE + db::DEACTIVATE, 0);
    put<uint64_t>(SERVICE + db::COMPONENT, COMPONENT);
    put<uint8_t>(COMPONENT + db::ACTIVE, 1);
    put<uint8_t>(COMPONENT + db::READY, 1);
    put<uint8_t>(COMPONENT + db::CHANGED, 0);
    put<uint64_t>(COMPONENT + db::PENDING_BEGIN, 0x500);
    put<uint64_t>(COMPONENT + db::PENDING_END, 0x500);
}

static db::Look seen() { return db::look(peek, SERVICE); }

static void looks()
{
    build();
    expect(seen().missing, "a null handle with the rest met is missing");
    put<uint64_t>(SERVICE + db::HANDLE, HANDLE);
    expect(!seen().missing, "a handle that is there and still loading is not missing");
    put<uint64_t>(HANDLE + db::HANDLE_RESOURCE, 0);
    expect(!seen().missing, "nor one whose resource is null");
    build();
    put<uint8_t>(COMPONENT + db::READY, 0);
    expect(!seen().missing, "not while the component is not ready");
    build();
    put<uint8_t>(COMPONENT + db::ACTIVE, 0);
    expect(!seen().missing, "not where the game skips by itself");
    build();
    put<uint8_t>(COMPONENT + db::CHANGED, 1);
    expect(!seen().missing, "not with a change not taken");
    build();
    put<uint64_t>(COMPONENT + db::PENDING_END, 0x540);
    expect(!seen().missing, "not with a piece pending");
    build();
    put<uint8_t>(SERVICE + db::DEACTIVATE, 1);
    expect(!seen().missing, "not while the service is being released");
    build();
    put<uint64_t>(SERVICE + db::COMPONENT, 0);
    expect(!seen().missing, "not without a component");
    build();
    memory.erase(SERVICE + db::HANDLE);
    expect(!seen().missing, "not where the handle does not read");
}

static const db::Look MISSING{true, db::STATE_PART, 7, 0, true};

static void retries()
{
    db::Tracker t;
    expect(t.step(SERVICE, MISSING, 1000).act == db::Act::none, "the first sight only starts the timer");
    expect(t.step(SERVICE, MISSING, 10999).act == db::Act::none, "nothing before 10 s");
    for (uint32_t i = 1; i <= db::TRIES; i++) {
        const db::Step s = t.step(SERVICE, MISSING, 1000 + i * db::WAIT_MS);
        expect(s.act == db::Act::retry && s.tries == i, "a try each 10 s");
        expect(t.step(SERVICE, MISSING, 1001 + i * db::WAIT_MS).act == db::Act::none, "once");
    }
    const db::Step s = t.step(SERVICE, MISSING, 1000 + (db::TRIES + 1) * db::WAIT_MS);
    expect(s.act == db::Act::skip && s.tries == db::TRIES, "skip 10 s after the last try");
    expect(t.idle(), "and the service is forgotten");
}

static void resets()
{
    db::Tracker t;
    t.step(SERVICE, MISSING, 1000);
    t.step(SERVICE, {true, 1, 7, 0, false}, 5000);
    expect(t.idle(), "another state drops the wait");
    t.step(SERVICE, MISSING, 6000);
    expect(t.step(SERVICE, MISSING, 12000).act == db::Act::none, "and it starts again");

    db::Tracker other;
    other.step(SERVICE, MISSING, 1000);
    expect(other.step(SERVICE, {true, db::STATE_PART, 8, 0, true}, 11000).act == db::Act::none, "another list starts again");

    db::Tracker pieces;
    pieces.step(SERVICE, MISSING, 1000);
    pieces.step(SERVICE, {true, db::STATE_PART, 7, 0, false}, 8000);
    expect(pieces.step(SERVICE, MISSING, 12000).act == db::Act::none, "an unmet condition restarts the timer");
    expect(pieces.step(SERVICE, MISSING, 22000).act == db::Act::retry, "which then runs the full 10 s");

    db::Tracker unread;
    unread.step(SERVICE, MISSING, 1000);
    expect(unread.step(SERVICE, {}, 11000).act == db::Act::none, "a look that did not read does nothing");
}

static void resolves()
{
    db::Tracker t;
    t.step(SERVICE, MISSING, 0 + 1);
    t.step(SERVICE, MISSING, 1 + db::WAIT_MS);
    const db::Step s = t.step(SERVICE, {true, db::STATE_BAKE, 0, HANDLE, false}, 2 + db::WAIT_MS);
    expect(s.act == db::Act::resolved && s.tries == 1 && t.idle(), "a try that finds the material is reported once");
    db::Tracker untried;
    untried.step(SERVICE, MISSING, 1);
    expect(untried.step(SERVICE, {true, db::STATE_BAKE, 0, HANDLE, false}, 2).act == db::Act::none,
           "a wait that ended by itself is not");
}

static void several()
{
    db::Tracker t;
    t.step(1, MISSING, 1000);
    t.step(2, MISSING, 6000);
    expect(t.step(1, MISSING, 11000).act == db::Act::retry, "the first car's try");
    expect(t.step(2, MISSING, 11000).act == db::Act::none, "not the second's yet");
    expect(t.step(2, MISSING, 16000).act == db::Act::retry, "then the second's");
    for (uint64_t i = 0; i < db::SERVICES + 4; i++)
        t.step(100 + i, MISSING, 20000 + i);
    expect(t.step(100 + db::SERVICES + 3, MISSING, 40000).act == db::Act::retry, "a full table takes the oldest's place");
}

static void names()
{
    char out[db::NAME_MAX_CHARS];
    build();
    db::material(peek, SERVICE, out);
    expect(std::string(out) == "(not read)", "no name pointer");
    put<uint64_t>(SERVICE + db::NAME, NAME);
    const char good[] = "vehicles/a_b=livery";
    for (size_t i = 0; i < sizeof good; i++)
        put<char>(NAME + i, good[i]);
    db::material(peek, SERVICE, out);
    expect(std::string(out) == good, "a path is kept");
    put<char>(NAME + 1, ' ');
    db::material(peek, SERVICE, out);
    expect(std::string(out) == "(text)", "other text is not");
    build();
    put<uint64_t>(SERVICE + db::HANDLE, HANDLE);
    put<uint64_t>(HANDLE + db::HANDLE_RESOURCE, 0x99);
    const db::Handle h = db::handle(peek, SERVICE);
    expect(h.handle == HANDLE && h.resource == 0x99, "the handle and its resource");
}

int main()
{
    looks();
    retries();
    resets();
    resolves();
    several();
    names();
    if (!failures)
        std::printf("all checks passed\n");
    return failures ? 1 : 0;
}
