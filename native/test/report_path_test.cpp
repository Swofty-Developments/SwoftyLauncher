// The load-stall report runs while other threads may hold the loader, heap, log or DXGI lock for good, and must change
// nothing in the game. No function on its path may wait on an object or call the loader or DXGI, and until the file is
// written none may log or take from the heap. This reads the sources of the functions named below and fails on a call by
// those names, and on a listed function it no longer finds. It does not follow calls: a new function on the path has to
// be added here. It can't see inside Windows calls (the thread list and file opens may use the process heap), the game
// log's own report callbacks, or the C library's formatting. Built and run by native/test/run_tests.sh report_path.

#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

static int g_fail;

static std::string slurp(const std::string &path)
{
    std::ifstream in(path);
    std::stringstream out;
    out << in.rdbuf();
    if (!in) {
        std::printf("FAIL cannot read %s\n", path.c_str());
        g_fail++;
    }
    return out.str();
}

// The definition of `name`: from its line, which starts with a type, to the closing brace in the same column.
static std::string body(const std::string &source, const std::string &name)
{
    for (size_t at = source.find(name + "("); at != std::string::npos; at = source.find(name + "(", at + 1)) {
        const size_t line = source.rfind('\n', at) + 1;
        const size_t open = source.find_first_of("{;", at);
        const bool whole = at == 0 || (!std::isalnum(static_cast<unsigned char>(source[at - 1])) && source[at - 1] != '_');
        if (!whole || source[line] == ' ' || open == std::string::npos || source[open] != '{')
            continue;
        const size_t end = source.find("\n}\n", open);
        if (end != std::string::npos)
            return source.substr(line, end - line);
    }
    return {};
}

static void check(const std::string &what, const std::string &text, bool before_the_file = true)
{
    static const char *const waits[] = {"WaitFor",    "Wait(",      "LoadLibrary",    "GetProcAddress", "GetModuleHandleW",
                                        "CreateDXGI", "QueryVideo", "sysmem::sample", "walk_adapters",  "lock_guard<std"};
    static const char *const takes[] = {"swofty::log",
                                        " cl(",
                                        "std::string",
                                        "std::wstring",
                                        "std::vector",
                                        "std::to_",
                                        "std::make_",
                                        "malloc",
                                        "HeapAlloc",
                                        "LocalFree",
                                        "narrow(",
                                        "graphics_heap_poll",
                                        "GetThreadDescription(",
                                        "data_folder()"};
    if (text.empty()) {
        std::printf("FAIL %s not found\n", what.c_str());
        g_fail++;
        return;
    }
    auto ban = [&](const char *word) {
        if (text.find(word) != std::string::npos) {
            std::printf("FAIL %s uses %s\n", what.c_str(), word);
            g_fail++;
        }
    };
    for (const char *word : waits)
        ban(word);
    if (before_the_file)
        for (const char *word : takes)
            ban(word);
}

int main(int argc, char **argv)
{
    const std::string core = argc > 1 ? argv[1] : "../src/core";
    const std::string diagnostics = core + "/diagnostics/";
    const struct {
        const char *file;
        std::vector<const char *> functions;
    } parts[] = {
        {"team_hq.cpp",
         {"team_hq_report", "try_missing_now", "read_game", "scene_name", "game_log_text", "memory_now", "event_state"}},
        {"cutscene_wait.cpp", {"cutscene_sets_report", "state_of"}},
        {"cutscene_wait_logic.hpp", {"state_into", "waited_line"}},
        {"crash/stall_report.cpp",
         {"thread_name", "stall_sample", "stall_threads_text", "stall_core_text", "stall_locks_text", "stall_samples_text",
          "sample_thread", "sample_text", "create_stall"}},
        {"crash/stall_frames.cpp", {"stall_lookup", "stall_tables", "export_near", "export_of", "stall_frame"}},
        {"crash/symbolizer.cpp", {"where_into", "ModuleMap::snapshot"}},
        {"crash/crash_dir.hpp", {"to_state"}},
        {"session_loader.cpp", {"session_loader_report", "session_load_summary"}},
        {"boot_route.cpp", {"boot_route_report"}},
        {"graphics_heap.cpp", {"graphics_heap_report"}},
        {"asset_loader.cpp", {"asset_loader_report", "memory", "launcher_memory"}},
        {"perf/sysmem.cpp", {"last_video"}},
        {"../render/postfx.cpp", {"core_locks_report"}},
        {"../runtime/loader/mixin_queries.cpp", {"MixinManager::code_owner_into"}},
        {"../runtime/loader/patch_set.cpp", {"PatchSet::trampoline_owner_into"}},
    };
    for (const auto &part : parts) {
        const std::string source = slurp(diagnostics + part.file);
        for (const char *name : part.functions)
            check(std::string(part.file) + " " + name, body(source, name));
    }
    // The report itself logs once the file is written: only what comes between the buffers being there (without them
    // there is no file and it says so) and that is held to the second list.
    const std::string report = body(slurp(diagnostics + "crash/stall_report.cpp"), "stall_report");
    const size_t from = report.find("modules.snapshot();"), written = report.find("static char where[");
    check("stall_report", report, false);
    check("stall_report before the file is written",
          from == std::string::npos || written == std::string::npos ? std::string() : report.substr(from, written - from));
    for (const char *file : {"team_hq_logic.hpp", "team_hq_cars_logic.hpp", "team_hq_waiting_logic.hpp", "scene_change_logic.hpp",
                             "crash/stall_spin_logic.hpp"})
        check(file, slurp(diagnostics + file));
    std::printf(g_fail ? "%d check(s) failed\n" : "all checks passed\n", g_fail);
    return g_fail ? 1 : 0;
}
