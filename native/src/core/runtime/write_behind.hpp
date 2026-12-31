#pragma once

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <string>

#include <swofty/mixin.hpp>

#include "core/runtime/write_queue.hpp"

// The core's one write queue (write_queue.hpp) over the Win32 file calls. Header only, so a test that builds one core
// file alone needs no other source for it.
namespace runtime::write_behind {

constexpr uint64_t EXIT_WAIT_MS = 2000;

// Writes a temporary file next to path, then renames it over path. False with the error in GetLastError().
inline bool write_whole(const std::wstring &path, const std::string &data)
{
    std::wstring tmp = path + L".tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    size_t done = 0;
    bool ok = true;
    while (ok && done < data.size()) {
        DWORD put = 0, want = DWORD(std::min<size_t>(data.size() - done, 1u << 30));
        ok = WriteFile(f, data.data() + done, want, &put, nullptr) && put;
        done += put;
    }
    CloseHandle(f);
    if (!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DWORD e = GetLastError();
        DeleteFileW(tmp.c_str());
        SetLastError(e);
        return false;
    }
    return true;
}

// A failed append is cut off again, so trying it again never writes a part of it twice.
inline bool append_to(const std::wstring &path, const std::string &data)
{
    HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA | FILE_READ_ATTRIBUTES, FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER before{};
    bool sized = GetFileSizeEx(f, &before), ok = sized;
    for (size_t off = 0; ok && off < data.size();) {
        DWORD put = 0, want = DWORD(std::min<size_t>(data.size() - off, 1u << 30));
        ok = WriteFile(f, data.data() + off, want, &put, nullptr) && put;
        off += put;
    }
    DWORD e = GetLastError();
    CloseHandle(f);
    if (!ok && sized) {
        HANDLE cut = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (cut != INVALID_HANDLE_VALUE) {
            if (SetFilePointerEx(cut, before, nullptr, FILE_BEGIN))
                SetEndOfFile(cut);
            CloseHandle(cut);
        }
    }
    SetLastError(e);
    return ok;
}

inline uint32_t on_disk(const std::wstring &path, write_queue::Kind kind, const std::string &data, size_t floor)
{
    if (floor && floor <= path.size() && GetFileAttributesW(path.substr(0, floor - 1).c_str()) == INVALID_FILE_ATTRIBUTES) {
        DWORD e = GetLastError();
        if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND)
            return write_queue::FOLDER_GONE;
    }
    if (kind == write_queue::Kind::remove) {
        if (DeleteFileW(path.c_str()))
            return 0;
        DWORD e = GetLastError();
        return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? 0 : uint32_t(e);
    }
    for (size_t i = path.find_first_of(L"\\/", floor ? floor : 3); i != std::wstring::npos; i = path.find_first_of(L"\\/", i + 1))
        CreateDirectoryW(path.substr(0, i).c_str(), nullptr);
    bool ok = kind == write_queue::Kind::append ? append_to(path, data) : write_whole(path, data);
    if (ok)
        return 0;
    DWORD e = GetLastError();
    return uint32_t(e ? e : ERROR_WRITE_FAULT);
}

inline std::atomic<bool> used{false};

// Never destroyed: its threads may still be in a write when the process ends.
inline write_queue::Queue &queue()
{
    static write_queue::Queue *q =
        new write_queue::Queue({on_disk, [](const std::string &line) { swofty::log("%s", line.c_str()); }});
    used = true;
    return *q;
}

// Replaces one of the core's own files later, atomically. `what` names the file in the log, which never gets the path.
inline void write_later(const std::wstring &path, const char *what, std::string data)
{
    queue().replace(path, what, std::move(data), 0, false);
}

inline void close_at_exit()
{
    if (!used)
        return;
    if (size_t left = queue().close(EXIT_WAIT_MS))
        swofty::log("[write] %zu file(s) were still not written after %llu s; the game closes without them", left,
                    (unsigned long long)(EXIT_WAIT_MS / 1000));
}

}
