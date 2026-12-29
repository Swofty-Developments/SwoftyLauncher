// Host-native unit test for the load-stall report's Team HQ scene section
// (native/src/core/diagnostics/team_hq_logic.hpp): a state that is not StateCareerHQWorld in Entering, the wait for the
// old scene, the HQ sub-task's unmet conditions, pending sub-tasks with what they wait for, all conditions met, unread
// memory, unresolved patterns and the long Entering lines. Built and run by native/test/run_tests.sh team_hq.

#include "core/diagnostics/team_hq_logic.hpp"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace th = runtime::team_hq;
namespace ms = runtime::menu_scene;

static int g_fail;

#define CHECK(c)                                                                                                                 \
    do {                                                                                                                         \
        if (!(c)) {                                                                                                              \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                                              \
            g_fail++;                                                                                                            \
        }                                                                                                                        \
    } while (0)

struct Mem {
    std::map<uint64_t, std::vector<uint8_t>> regions;

    void map(uint64_t a, size_t n) { regions[a] = std::vector<uint8_t>(n); }

    uint8_t *at(uint64_t a, size_t n)
    {
        auto it = regions.upper_bound(a);
        if (it == regions.begin())
            return nullptr;
        --it;
        if (a < it->first || a + n > it->first + it->second.size())
            return nullptr;
        return it->second.data() + (a - it->first);
    }

    template <class T> void put(uint64_t a, T v)
    {
        uint8_t *p = at(a, sizeof v);
        CHECK(p);
        if (p)
            std::memcpy(p, &v, sizeof v);
    }

    void text(uint64_t a, const char *s)
    {
        map(a, std::strlen(s) + 1);
        std::memcpy(at(a, 1), s, std::strlen(s));
    }

    bool operator()(uint64_t a, void *out, size_t n)
    {
        uint8_t *p = at(a, n);
        if (p)
            std::memcpy(out, p, n);
        return p != nullptr;
    }
};

constexpr uint64_t kNode = 0x10000, kManager = 0x20000, kSystem = 0x30000, kHq = 0x40000, kOther = 0x41000;
constexpr uint64_t kPendingVec = 0x50000, kActiveVec = 0x51000, kBlockVec = 0x52000;

static void vector_at(Mem &m, uint64_t field, uint64_t vec, const std::vector<uint64_t> &items)
{
    m.put<uint64_t>(kNode + field, vec);
    m.map(vec, 0x20);
    m.map(vec + 0x100, items.size() * 8 + 8);
    m.put<uint64_t>(vec + 8, vec + 0x100);
    m.put<uint64_t>(vec + 0x10, vec + 0x100 + items.size() * 8);
    for (size_t i = 0; i < items.size(); i++)
        m.put<uint64_t>(vec + 0x100 + i * 8, items[i]);
}

static Mem game()
{
    Mem m;
    m.map(kNode, 0x1000);
    m.map(kManager, 0x7200);
    m.map(kSystem, 0x1100);
    m.map(kHq, 0x200);
    m.map(kOther, 0x200);
    m.put<uint32_t>(kNode + th::kNodeHash, th::kState);
    m.put<uint32_t>(kNode + th::kStatus, th::kEntering);
    m.put<uint8_t>(kNode + th::kAdded, 1);
    m.put<uint32_t>(kNode + th::kPhase, 2);
    m.put<uint64_t>(kNode + th::kManager, kManager);
    m.put<uint64_t>(kManager + ms::kSystem, kSystem);
    m.put<uint8_t>(kSystem + ms::kScene, 4);
    m.put<uint8_t>(kSystem + ms::kSceneWanted, 4);
    m.put<uint8_t>(kSystem + ms::kCameras, 3);
    m.put<uint64_t>(kHq + th::kTaskName, 0x60000);
    m.text(0x60000, th::kHqTask);
    m.put<uint64_t>(kHq + th::kTaskSystem, kSystem);
    m.put<uint64_t>(kHq + th::kTaskManager, kManager);
    m.put<uint8_t>(kHq + th::kTaskSetup, 1);
    m.put<uint64_t>(kOther + th::kTaskName, 0x61000);
    m.text(0x61000, "FlowChangeSubTask");
    vector_at(m, th::kPending, kPendingVec, {});
    vector_at(m, th::kActive, kActiveVec, {kHq});
    vector_at(m, th::kBlockers, kBlockVec, {});
    return m;
}

static std::string report(Mem &m, bool worlds = true)
{
    static th::Snapshot s;
    th::capture(m, kNode, worlds, s);
    char out[8192];
    size_t n = th::text(s, 47000, nullptr, out, sizeof out);
    return std::string(out, n);
}

static bool has(const std::string &s, const char *part) { return s.find(part) != std::string::npos; }

int main()
{
    {
        Mem m = game();
        m.put<uint32_t>(kNode + th::kStatus, 2);
        static th::Snapshot s;
        th::capture(m, kNode, true, s);
        CHECK(!s.read);
    }
    {
        Mem m = game();
        m.put<uint32_t>(kManager + th::kScreen + th::kScreenSecond, 1);
        m.put<uint8_t>(kSystem + ms::kScene, 3);
        std::string r = report(m);
        CHECK(has(r, "Entering for 47 s"));
        CHECK(has(r, "sub-task phase +0xc18: 2 (3) UNMET"));
        CHECK(has(r, "active sub-tasks: 1\n    TeamHQSceneSystemSubTask\n"));
        CHECK(has(r, "states +0xb0 0, +0xb4 1 (each 0 or 2) UNMET"));
        CHECK(has(r, "scene +0x1048 3 (4) UNMET"));
        CHECK(has(r, "unmet: the screen component is in states 0 and 1; the scene is at step 3 wanted 4, not 4;"));
        CHECK(has(r, "scene worlds: 0"));
        CHECK(has(report(m, false), "scene worlds: not read"));
    }
    {
        Mem m = game();
        m.put<uint8_t>(kNode + th::kAdded, 0);
        std::string r = report(m);
        CHECK(has(r, "added +0xcb8: 0 (1) UNMET"));
        CHECK(has(r, "unmet: the old front end scene is not gone (step 4 wanted 4);"));
        CHECK(!has(r, "needs all of"));
    }
    {
        Mem m = game();
        vector_at(m, th::kPending, kPendingVec, {kHq});
        vector_at(m, th::kActive, kActiveVec, {});
        vector_at(m, th::kBlockers, kBlockVec, {kHq, kOther});
        std::string r = report(m);
        CHECK(has(r, "pending sub-tasks: 1\n    TeamHQSceneSystemSubTask, waits for FlowChangeSubTask\n"));
        CHECK(has(r, "unmet: TeamHQSceneSystemSubTask is still pending;"));
    }
    {
        Mem m = game();
        std::string r = report(m);
        CHECK(has(r, "unmet: the sub-task phase is 2, and nothing read here says why"));
        m.put<uint32_t>(kNode + th::kPhase, 3);
        CHECK(has(report(m), "unmet: none of the conditions read here"));
    }
    {
        Mem m = game();
        m.put<uint32_t>(kNode + th::kPhase, 3);
        m.put<uint32_t>(kManager + ms::kChange, 1);
        m.put<uint8_t>(kSystem + ms::kScene, 3);
        std::string r = report(m);
        CHECK(has(r, "scene +0x1048 3 (4) UNMET"));
        CHECK(has(r, "unmet: the scene manager's change is 1;\n"));
    }
    {
        Mem m = game();
        m.regions.erase(kNode);
        CHECK(has(report(m), "the state is not readable"));
    }
    {
        Mem m = game();
        m.regions.erase(kSystem);
        std::string r = report(m);
        CHECK(has(r, "its scene system: not readable"));
        CHECK(has(r, "scene worlds: not read"));
        CHECK(has(r, "unmet: the sub-task phase is 2"));
        m.put<uint8_t>(kNode + th::kAdded, 0);
        CHECK(has(report(m), "old scene: not readable"));
    }
    {
        Mem m = game();
        m.regions[kHq].resize(th::kTaskName + 8);
        std::string r = report(m);
        CHECK(has(r, "its flags +0x170 and +0x171: not readable"));
        CHECK(has(r, "its scene system: not readable"));
        m.regions.erase(kHq);
        r = report(m);
        CHECK(has(r, "(no name)"));
        CHECK(has(r, "TeamHQSceneSystemSubTask: in neither list"));
    }
    {
        static th::Snapshot s;
        char out[512];
        size_t n = th::text(s, 31000, "x matched 0 time(s) on this build", out, sizeof out);
        CHECK(has(std::string(out, n), "not read: x matched 0 time(s) on this build"));
        CHECK(th::text(s, 31000, nullptr, out, 16) == 15);
    }
    {
        th::Waits w;
        char line[192];
        CHECK(!w.flow(1, th::kEntering, "StateFrontend", "Entering", 0, line, sizeof line));
        CHECK(!w.due(100000, line, sizeof line));
        CHECK(!w.flow(2, th::kEntering, "StateCareerHQWorld", "Entering", 1000, line, sizeof line));
        CHECK(!w.due(31000, line, sizeof line));
        CHECK(w.due(32000, line, sizeof line));
        CHECK(std::string(line) == "[stall] StateCareerHQWorld has been Entering for 31 s");
        CHECK(!w.due(40000, line, sizeof line));
        CHECK(w.flow(2, 2, "StateCareerHQWorld", "Updating", 43500, line, sizeof line));
        CHECK(std::string(line) == "[stall] StateCareerHQWorld left Entering for Updating after 42.5 s");
        CHECK(!w.flow(2, th::kEntering, "StateCareerHQWorld", "Entering", 50000, line, sizeof line));
        CHECK(!w.flow(2, 2, "StateCareerHQWorld", "Updating", 51000, line, sizeof line));
    }
    if (g_fail)
        return 1;
    std::printf("team_hq: ok\n");
    return 0;
}
