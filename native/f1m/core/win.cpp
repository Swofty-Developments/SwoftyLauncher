// swofty_std.dll's Windows side: the exports the loader calls (boot.h), what the core reads of the running game and
// the system, and the plugin loads, each under a fault guard so a plugin that faults is unloaded instead of taking the
// game with it.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "../common/boot.h"
#include "conflicts.hpp"
#include "core.hpp"
#include "log.hpp"
#include "paths.hpp"

namespace {

std::vector<f1m::Section> image_sections()
{
    std::vector<f1m::Section> out;
    auto *base = reinterpret_cast<const uint8_t *>(GetModuleHandleW(nullptr));
    auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
    if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE)
        return out;
    auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS64 *>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return out;
    const IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; i++, s++) {
        if (!(s->Characteristics & IMAGE_SCN_MEM_READ))
            continue;
        char name[9] = {};
        std::memcpy(name, s->Name, 8);
        out.push_back({name, base + s->VirtualAddress, s->Misc.VirtualSize});
    }
    return out;
}

std::filesystem::path local_app_data()
{
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH * 2);
    if (!n || n >= MAX_PATH * 2)
        return {};
    return std::filesystem::path(buf);
}

using PluginLoad = int (*)(const SwoftyF1mHost *);
using PluginUnload = void (*)();

int guarded_load(PluginLoad load, const SwoftyF1mHost *host, DWORD *fault)
{
    __try {
        return load(host);
    } __except (*fault = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void guarded_unload(PluginUnload unload, DWORD *fault)
{
    __try {
        unload();
    } __except (*fault = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
    }
}

} // namespace

extern "C" {

SWOFTY_F1M_EXPORT int SwoftyF1mCoreStart(const SwoftyF1mBoot *boot)
{
    if (!boot || boot->size < sizeof(SwoftyF1mBoot) || boot->version != SWOFTY_F1M_BOOT_VERSION || !boot->exe_path ||
        !boot->native_dir || !boot->exe_sha256)
        return 1;
    f1m::Env env;
    env.exe = std::filesystem::path(boot->exe_path);
    env.native_dir = std::filesystem::path(boot->native_dir);
    env.paks_dir = env.exe.parent_path().parent_path().parent_path() / L"Content" / L"Paks";
    auto local = local_app_data();
    if (!local.empty())
        env.saved_dir = local / L"F1Manager24" / L"Saved";
    env.exe_sha256 = boot->exe_sha256;
    env.now = static_cast<int64_t>(std::time(nullptr));
    if (f1m::known_build(env.exe_sha256))
        env.sections = image_sections();
    env.port_answers = [](uint16_t port) { return f1m::http_answers(port, 300); };
    env.loader_log = boot->loader_log ? boot->loader_log : "";
    env.hash_seconds = boot->hash_seconds;
    return f1m::core().start(env);
}

SWOFTY_F1M_EXPORT int SwoftyF1mCoreLoadPlugin(const wchar_t *path)
{
    if (!path)
        return 1;
    std::filesystem::path p(path);
    std::string name = f1m::utf8(p.filename());
    HMODULE m = LoadLibraryW(path);
    if (!m) {
        f1m::log().line("plugin %s: did not load (error %lu)", name.c_str(), GetLastError());
        return 1;
    }
    auto load = reinterpret_cast<PluginLoad>(reinterpret_cast<void *>(GetProcAddress(m, "swofty_f1m_plugin_load")));
    auto unload = reinterpret_cast<PluginUnload>(reinterpret_cast<void *>(GetProcAddress(m, "swofty_f1m_plugin_unload")));
    if (!load) {
        f1m::log().line("plugin %s: no swofty_f1m_plugin_load export; unloaded", name.c_str());
        FreeLibrary(m);
        return 1;
    }
    DWORD fault = 0;
    int rc = guarded_load(load, f1m::host_for(name.c_str()), &fault);
    if (fault) {
        f1m::log().line("plugin %s: faulted in swofty_f1m_plugin_load (0x%08lx); unloaded", name.c_str(), fault);
    } else if (rc != 0) {
        f1m::log().line("plugin %s: swofty_f1m_plugin_load returned %d; unloaded", name.c_str(), rc);
    } else {
        f1m::log().line("plugin %s: loaded", name.c_str());
        return 0;
    }
    size_t dropped = f1m::core().unserve_where([m](void *fn) {
        HMODULE owner = nullptr;
        return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                  static_cast<LPCWSTR>(fn), &owner) &&
               owner == m;
    });
    if (dropped)
        f1m::log().line("plugin %s: dropped the %zu services it served", name.c_str(), dropped);
    if (unload) {
        DWORD ufault = 0;
        guarded_unload(unload, &ufault);
        if (ufault)
            f1m::log().line("plugin %s: faulted in swofty_f1m_plugin_unload too (0x%08lx)", name.c_str(), ufault);
    }
    FreeLibrary(m);
    return 1;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { return TRUE; }
}
