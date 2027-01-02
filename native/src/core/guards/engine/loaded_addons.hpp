#pragma once

#include "core/guards/engine/phys_list_logic.hpp"

#include <windows.h>

#include <tlhelp32.h>

#include <string>
#include <vector>

namespace runtime {

// The add-on and swofty modules in the process, for a guard's line to name.
inline std::string loaded_addons()
{
    std::vector<std::string> paths;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, GetCurrentProcessId());
    if (snap != INVALID_HANDLE_VALUE) {
        MODULEENTRY32 m;
        m.dwSize = sizeof m;
        for (BOOL ok = Module32First(snap, &m); ok; ok = Module32Next(snap, &m))
            paths.emplace_back(m.szExePath);
        CloseHandle(snap);
    }
    return phys_list::addon_names(paths);
}

}
