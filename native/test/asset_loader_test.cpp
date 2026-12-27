// Host-native unit test for the load-stall report's asset loader and memory section
// (native/src/core/diagnostics/asset_loader_logic.hpp): every loader state, the queue and the unfinished files, the resource
// the loader waits with, a swap, requests left behind, the temporary memory's figures, unreadable and moved fields, and the
// sums of the memory line. Built and run by native/test/run_tests.sh asset_loader.

#include "core/diagnostics/asset_loader_logic.hpp"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace al = runtime::asset_loader;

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
        if (!p) {
            std::printf("FAIL test setup: put outside memory at 0x%llx\n", (unsigned long long)a);
            g_fail++;
            return;
        }
        std::memcpy(p, &v, sizeof v);
    }

    void text(uint64_t a, const char *s)
    {
        for (size_t i = 0; i <= std::strlen(s); i++)
            put<char>(a + i, s[i]);
    }

    auto reader()
    {
        return [this](uint64_t a, void *out, size_t n) {
            uint8_t *p = at(a, n);
            if (p)
                std::memcpy(out, p, n);
            return p != nullptr;
        };
    }
};

struct Game {
    Mem m;
    static constexpr uint64_t global = 0x1000, module = 0x2000, loader = 0x3000, heap = 0x4000, tree = 0x5000, queue = 0x6000,
                              pending = 0x7000, info = 0x8000, list = 0x9000, resource = 0xa000, name = 0xb000;
    static constexpr uint64_t MB = 1024 * 1024;

    Game()
    {
        for (uint64_t a = global; a <= name; a += 0x1000)
            m.map(a, 0x800);
        m.put<uint64_t>(global, module);
        m.put<uint64_t>(module + al::kLoader, loader);
        m.put<uint64_t>(loader + al::kTemp, heap);
        m.put<uint32_t>(loader + al::kState, al::kIdle);
        m.put<uint64_t>(loader + al::kQueue, queue);
        m.put<uint64_t>(loader + al::kQueueEnd, queue);
        m.put<uint64_t>(loader + al::kPending, pending);
        m.put<uint64_t>(loader + al::kPendingEnd, pending);
        m.put<uint8_t>(heap + al::kHeapMade, 1);
        m.put<uint64_t>(heap + al::kHeapSize, 64 * MB);
        m.put<uint64_t>(heap + al::kHeapUsed, 40 * MB);
        m.put<uint64_t>(heap + al::kHeapUsedMore, 8 * MB);
        m.put<uint64_t>(heap + al::kHeapTree, tree);
        m.put<uint64_t>(heap + al::kHeapHeader, 0x20);
        m.put<uint64_t>(tree + 8, (4 * MB + 0x50) << 0x1c);
    }

    void waits()
    {
        m.put<uint32_t>(loader + al::kState, al::kWaiting);
        m.put<uint64_t>(loader + al::kFile, info);
        m.put<uint32_t>(info + al::kResources, 9);
        m.put<uint32_t>(info + al::kDone, 3);
        m.put<uint64_t>(info + al::kResourceList, list);
        m.put<uint64_t>(loader + al::kIndex, 5);
        m.put<uint64_t>(list + 5 * 8, resource);
        for (uint64_t at : {resource, loader + al::kBlocked}) {
            m.put<uint64_t>(at, 0x1234567890abcdef);
            m.put<uint64_t>(at + al::kResourceName, name);
        }
        m.text(name, "eaid://some_package/some.image");
        m.put<uint8_t>(resource + al::kPieces, 4);
        piece(0, 0x64617461, 90 * MB);
        piece(1, 0x706d6574, 2 * MB);
        piece(2, 0x30706d74, 12 * MB);
        piece(3, 0x31706d74, 5 * MB);
    }

    void piece(uint64_t i, uint32_t kind, uint64_t size)
    {
        m.put<uint64_t>(resource + al::kPiece + i * al::kPieceStep + al::kPieceSize, size);
        m.put<uint32_t>(resource + al::kPiece + i * al::kPieceStep + al::kPieceKind, kind);
    }

    al::Loader loader_now()
    {
        al::Loader l;
        al::capture(m.reader(), global, l);
        return l;
    }

    std::string text()
    {
        char b[4096];
        runtime::stall_order::Out o(b, sizeof b);
        al::text(o, loader_now());
        return std::string(b, o.size());
    }
};

static bool has(const std::string &s, const char *t) { return s.find(t) != std::string::npos; }

static void test_idle()
{
    Game g;
    CHECK(g.text() == "  asset loader: state 3 (has nothing in hand); waiting requests 0; files read but not finished 0\n"
                      "    temporary memory: 48.00 of 64.00 MB used, largest free piece 4.00 MB\n");
    al::Loader l = g.loader_now();
    l.thread_id = 4711;
    char b[1024];
    runtime::stall_order::Out o(b, sizeof b);
    al::text(o, l);
    CHECK(has(b, "(has nothing in hand), thread 4711; waiting requests 0"));
}

static void test_waits_for_room()
{
    Game g;
    g.waits();
    g.m.put<uint64_t>(Game::loader + al::kQueueEnd, Game::queue + 3 * 8);
    CHECK(g.text() == "  asset loader: state 2 (waits for room in its temporary memory); waiting requests 3; files read but not "
                      "finished 0\n"
                      "    file in hand: resources done 3 of 9\n"
                      "    waits with resource eaid://some_package/some.image, temporary pieces 3, together "
                      "19.00 MB, biggest 12.00 MB\n"
                      "    temporary memory: 48.00 of 64.00 MB used, largest free piece 4.00 MB\n");
    g.m.put<uint64_t>(Game::resource, 1);
    CHECK(has(g.text(), "waits with resource eaid://some_package/some.image\n"));
    g.m.put<uint64_t>(Game::loader + al::kIndex, ~0ull);
    CHECK(has(g.text(), "waits with resource eaid://some_package/some.image\n"));
    g.m.put<uint64_t>(Game::loader + al::kBlocked + 8, 0xdead0000);
    CHECK(!has(g.text(), "waits with resource"));
}

static void test_swap()
{
    Game g;
    g.waits();
    constexpr uint64_t swap = Game::info + 0x400;
    g.m.put<uint64_t>(Game::loader + al::kFile, 0);
    g.m.put<uint64_t>(Game::loader + al::kBlocked + 8, 0xdead0000);
    g.m.put<uint64_t>(Game::loader + al::kSwap, swap);
    g.m.put<uint64_t>(swap + al::kSwapResource, Game::resource);
    g.m.put<uint8_t>(Game::resource + al::kStatus, 4);
    CHECK(has(g.text(), "state 2 (waits for the old data of a resource it swaps)"));
    CHECK(has(g.text(), "waits with resource eaid://some_package/some.image\n"));
    g.m.put<uint8_t>(Game::resource + al::kStatus, 0);
    CHECK(has(g.text(), "state 2 (waits for room in its temporary memory, to swap a resource)"));
    CHECK(has(g.text(), "some.image, temporary pieces 3, together 19.00 MB, biggest 12.00 MB\n"));
    g.m.put<uint64_t>(swap + al::kSwapResource, 0xdead0000);
    CHECK(has(g.text(), "state 2 (waits, the reason is not readable)"));
    CHECK(!has(g.text(), "waits with resource"));
    g.m.put<uint64_t>(Game::loader + al::kSwap, 0xdead0000);
    CHECK(has(g.text(), "state 2 (waits, the reason is not readable)"));
}

static void test_other_states()
{
    Game g;
    g.waits();
    g.m.put<uint32_t>(Game::loader + al::kState, al::kReading);
    CHECK(has(g.text(), "state 1 (reads a file)"));
    CHECK(!has(g.text(), "waits with resource"));
    g.m.put<uint32_t>(Game::loader + al::kState, al::kStopped);
    CHECK(has(g.text(), "state 0 (stands still)"));
    g.m.put<uint64_t>(Game::loader + al::kSwap, 0x77);
    CHECK(has(g.text(), "state 0 (stands still after a look at a swap that was not ready)"));
    g.m.put<uint64_t>(Game::loader + al::kSwap, 0);
    g.m.put<uint32_t>(Game::loader + al::kState, al::kFailed);
    CHECK(has(g.text(), "state 4 (had a failed read)"));
    g.m.put<uint32_t>(Game::loader + al::kState, 5);
    CHECK(g.text() == "  asset loader: not readable\n");
}

static void test_left_behind()
{
    const char *line = "    requests wait although nothing is in hand: none is taken before another request comes\n";
    Game g;
    CHECK(!has(g.text(), line));
    g.m.put<uint64_t>(Game::loader + al::kQueueEnd, Game::queue + 5 * 8);
    CHECK(has(g.text(), "state 3 (has nothing in hand); waiting requests 5;"));
    CHECK(has(g.text(), line));
    g.m.put<uint64_t>(Game::loader + al::kSwap, 0x77);
    CHECK(!has(g.text(), line));
    g.m.put<uint64_t>(Game::loader + al::kSwap, 0);
    g.m.put<uint64_t>(Game::loader + al::kFile, Game::info);
    CHECK(!has(g.text(), line));
}

static void test_unfinished_files()
{
    Game g;
    for (uint32_t i = 0; i < 6; i++) {
        uint64_t f = Game::info + 0x100 + i * 0x40;
        g.m.put<uint64_t>(Game::pending + i * 8, f);
        g.m.put<uint32_t>(f + al::kResources, 10 + i);
        g.m.put<uint32_t>(f + al::kDone, i);
    }
    g.m.put<uint64_t>(Game::loader + al::kPendingEnd, Game::pending + 6 * 8);
    std::string t = g.text();
    CHECK(has(t, "files read but not finished 6\n"));
    CHECK(has(t, "    not finished: resources done 0 of 10, 1 of 11, 2 of 12, 3 of 13 (2 more not shown)\n"));
    g.m.put<uint64_t>(Game::pending + 8, 0xdead0000);
    CHECK(has(g.text(), "resources done 0 of 10, not readable, 2 of 12"));
    g.m.put<uint64_t>(Game::loader + al::kPendingEnd, Game::pending + 9);
    CHECK(has(g.text(), "files read but not finished not readable"));
    g.m.put<uint64_t>(Game::loader + al::kQueueEnd, Game::queue - 8);
    CHECK(has(g.text(), "waiting requests not readable"));
}

static void test_heap()
{
    Game g;
    g.m.put<uint64_t>(Game::tree + 8, uint64_t(0x40) << 0x1c);
    CHECK(has(g.text(), "largest free piece 0.00 MB"));
    g.m.put<uint64_t>(Game::heap + al::kHeapTree, 0);
    CHECK(has(g.text(), "largest free piece 0.00 MB"));
    g.m.put<uint64_t>(Game::heap + al::kHeapTree, 0xdead0000);
    CHECK(has(g.text(), "temporary memory: not readable"));
    g.m.put<uint8_t>(Game::heap + al::kHeapMade, 0);
    CHECK(has(g.text(), "temporary memory: not made yet"));
    g.m.put<uint64_t>(Game::loader + al::kTemp, 0);
    CHECK(has(g.text(), "temporary memory: not readable"));
}

static void test_not_readable()
{
    for (uint64_t at : {Game::global, Game::module + al::kLoader}) {
        Game g;
        g.m.put<uint64_t>(at, 0);
        CHECK(g.text() == "  asset loader: not readable\n");
        g.m.put<uint64_t>(at, 0xdead0000);
        CHECK(g.text() == "  asset loader: not readable\n");
    }
}

static std::string memory_text(const al::Memory &m)
{
    char b[1024];
    runtime::stall_order::Out o(b, sizeof b);
    al::text(o, m);
    return std::string(b, o.size());
}

static void test_memory()
{
    constexpr uint64_t GB = 1024ull * Game::MB;
    al::Memory m;
    CHECK(memory_text(m) == "  memory: not readable\n");
    m.system = m.game_read = m.launcher_read = true;
    m.limit = 44 * GB, m.free = GB, m.game = 18 * GB, m.launcher = 2 * GB, m.processes = 7;
    CHECK(memory_text(m) == "  memory Windows has promised: 43.0 of 44.0 GB; game 18.0 GB, launcher with its helpers 2.0 GB (7 "
                            "processes), everything else 23.0 GB\n");
    m.unread = 1;
    CHECK(has(memory_text(m), "(7 processes, 1 not readable)"));
    m.game = 60 * GB;
    CHECK(has(memory_text(m), "everything else 0.0 GB"));
    m.processes = 0;
    CHECK(has(memory_text(m), ", launcher not seen\n"));
    m.launcher_read = false;
    CHECK(!has(memory_text(m), "everything else"));
    CHECK(has(memory_text(m), "launcher not readable"));
}

static void test_launcher_processes()
{
    using P = al::Process;
    CHECK(al::kind_of("Swofty-Launcher.exe") == P::launcher);
    CHECK(al::kind_of("swofty-ui.exe") == P::launcher);
    CHECK(al::kind_of("f1op-prelaunch.exe") == P::launcher);
    CHECK(al::kind_of("msedgewebview2.exe") == P::webview);
    CHECK(al::kind_of("F1_25.exe") == P::other);
    CHECK(al::kind_of("") == P::other);
    P p[] = {{30, 20, P::webview}, {20, 10, P::webview}, {10, 1, P::launcher},
             {40, 1, P::webview},  {50, 40, P::webview}, {60, 10, P::other}};
    al::adopt(p, 6);
    CHECK(p[0].kind == P::launcher && p[1].kind == P::launcher && p[2].kind == P::launcher);
    CHECK(p[3].kind == P::webview && p[4].kind == P::webview && p[5].kind == P::other);
}

static void test_small_buffer()
{
    Game g;
    g.waits();
    std::string full = g.text();
    for (size_t cap : {size_t(1), size_t(40), size_t(200)}) {
        std::vector<char> b(cap + 4, '#');
        runtime::stall_order::Out o(b.data(), cap);
        al::text(o, g.loader_now());
        CHECK(o.size() < cap && b[o.size()] == 0 && b[cap] == '#');
        CHECK(full.compare(0, o.size(), b.data(), o.size()) == 0);
    }
}

int main()
{
    test_idle();
    test_waits_for_room();
    test_swap();
    test_other_states();
    test_left_behind();
    test_unfinished_files();
    test_heap();
    test_not_readable();
    test_memory();
    test_launcher_processes();
    test_small_buffer();
    if (g_fail) {
        std::printf("asset_loader: %d failure(s)\n", g_fail);
        return 1;
    }
    std::printf("asset_loader: ok\n");
    return 0;
}
