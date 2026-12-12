#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "version_forward.h"
#include "sha256.h"
#include "arm_gate.h"
#include "boot.h"

/* Swofty Std native's loader for F1 Manager 2024: a proxy for the system version.dll (the game's exe imports it) that
   forwards every export through the stubs it shares with F1 25's loader (src/loader/version_forward.h). In any
   process but F1Manager24.exe, or when swofty\native\arm.json beside the exe is missing, it does nothing else. When
   that file names this exe's SHA-256 and at least one capability, a thread of its own loads swofty_std.dll from the
   same folder, starts it, then has it load every DLL in swofty\native\plugins\ in name order. */

#define HOST_EXE L"F1Manager24.exe"
#define MAX_PLUGINS 64
#define HASH_CHUNK (4u << 20)

static wchar_t exe_path[MAX_PATH], native_dir[MAX_PATH];
static int forwards_missing;
static HANDLE log_file = INVALID_HANDLE_VALUE;
static char lines[16384];
static size_t lines_len;

static void note(const char *fmt, ...)
{
    char body[1024];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(body, sizeof body, fmt, ap);
    va_end(ap);
    if (n < 0)
        return;
    size_t len = (size_t)n < sizeof body ? (size_t)n : sizeof body - 1;
    if (lines_len + len + 2 < sizeof lines) {
        memcpy(lines + lines_len, body, len);
        lines_len += len;
        lines[lines_len++] = '\n';
        lines[lines_len] = 0;
    }
    if (log_file != INVALID_HANDLE_VALUE) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        char line[1100];
        int m = snprintf(line, sizeof line, "%02u:%02u:%02u.%03u %.*s\r\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds,
                         (int)len, body);
        DWORD wrote;
        if (m > 0)
            WriteFile(log_file, line, (DWORD)((size_t)m < sizeof line ? (size_t)m : sizeof line - 1), &wrote, NULL);
    }
}

/* %LOCALAPPDATA%\F1Manager24\Saved\Swofty\loader.log, beside the game's own logs; the core writes its log there too
   unless the launcher's session grant names the session folder. */
static void open_log(void)
{
    wchar_t path[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", path, MAX_PATH);
    if (!n || n + 48 >= MAX_PATH)
        return;
    wcscpy(path + n, L"\\F1Manager24");
    CreateDirectoryW(path, NULL);
    wcscat(path, L"\\Saved");
    CreateDirectoryW(path, NULL);
    wcscat(path, L"\\Swofty");
    CreateDirectoryW(path, NULL);
    wcscat(path, L"\\loader.log");
    log_file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
}

/* The file at path, up to cap - 1 bytes, NUL-terminated in buf. 0 when it can't be read or is longer. */
static int read_small(const wchar_t *path, char *buf, DWORD cap)
{
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    DWORD got = 0;
    BOOL ok = ReadFile(h, buf, cap - 1, &got, NULL);
    char extra;
    DWORD more = 0;
    if (ok && got == cap - 1)
        ReadFile(h, &extra, 1, &more, NULL);
    CloseHandle(h);
    if (!ok || more)
        return 0;
    buf[got] = 0;
    return 1;
}

static int hash_file(const wchar_t *path, char hex[65], double *seconds)
{
    LARGE_INTEGER freq, t0, t1;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t0);
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                           FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    unsigned char *buf = (unsigned char *)VirtualAlloc(NULL, HASH_CHUNK, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!buf) {
        CloseHandle(h);
        return 0;
    }
    SwoftySha256 s;
    swofty_sha256_init(&s);
    int ok = 1;
    for (;;) {
        DWORD got = 0;
        if (!ReadFile(h, buf, HASH_CHUNK, &got, NULL)) {
            ok = 0;
            break;
        }
        if (!got)
            break;
        swofty_sha256_update(&s, buf, got);
    }
    VirtualFree(buf, 0, MEM_RELEASE);
    CloseHandle(h);
    if (!ok)
        return 0;
    swofty_sha256_hex(&s, hex);
    QueryPerformanceCounter(&t1);
    *seconds = (double)(t1.QuadPart - t0.QuadPart) / (double)freq.QuadPart;
    return 1;
}

static int by_name(const void *a, const void *b) { return _wcsicmp((const wchar_t *)a, (const wchar_t *)b); }

static void load_plugins(HMODULE core)
{
    SwoftyF1mCoreLoadPluginFn load = (SwoftyF1mCoreLoadPluginFn)(void *)GetProcAddress(core, "SwoftyF1mCoreLoadPlugin");
    static wchar_t names[MAX_PLUGINS][MAX_PATH];
    int count = 0;
    wchar_t pattern[MAX_PATH];
    swprintf(pattern, MAX_PATH, L"%ls\\plugins\\*.dll", native_dir);
    WIN32_FIND_DATAW fd;
    HANDLE find = FindFirstFileW(pattern, &fd);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                continue;
            if (count == MAX_PLUGINS) {
                note("plugins: more than %d, the rest stay unloaded", MAX_PLUGINS);
                break;
            }
            wcsncpy(names[count], fd.cFileName, MAX_PATH - 1);
            names[count++][MAX_PATH - 1] = 0;
        } while (FindNextFileW(find, &fd));
        FindClose(find);
    }
    if (!count)
        return;
    if (!load) {
        note("plugins: swofty_std.dll has no SwoftyF1mCoreLoadPlugin; %d plugin(s) stay unloaded", count);
        return;
    }
    qsort(names, (size_t)count, sizeof names[0], by_name);
    for (int i = 0; i < count; i++) {
        wchar_t path[MAX_PATH];
        swprintf(path, MAX_PATH, L"%ls\\plugins\\%ls", native_dir, names[i]);
        load(path);
    }
}

static DWORD WINAPI arm_worker(LPVOID param)
{
    (void)param;
    open_log();
    note("swofty std native loader (version.dll proxy), pid %lu", GetCurrentProcessId());
    note("host: %ls", exe_path);
    note("forwards: %d of %d resolved", (int)NFWD - forwards_missing, (int)NFWD);

    wchar_t arm_path[MAX_PATH];
    swprintf(arm_path, MAX_PATH, L"%ls\\arm.json", native_dir);
    static char arm_text[SWOFTY_F1M_ARM_MAX_BYTES];
    if (!read_small(arm_path, arm_text, sizeof arm_text)) {
        note("not armed: %ls could not be read, or is larger than %d bytes", arm_path, SWOFTY_F1M_ARM_MAX_BYTES - 1);
        return 0;
    }
    SwoftyF1mArm arm;
    int code = swofty_f1m_arm_read(arm_text, &arm);
    if (code != SWOFTY_F1M_ARM_OK) {
        note("not armed: arm.json: %s", swofty_f1m_arm_why(code));
        return 0;
    }
    char sha[65];
    double seconds = 0;
    if (!hash_file(exe_path, sha, &seconds)) {
        note("not armed: the exe could not be read to hash it, error %lu", GetLastError());
        return 0;
    }
    note("exe sha256 %s (hashed in %.2f s)", sha, seconds);
    code = swofty_f1m_arm_for_exe(&arm, sha);
    if (code != SWOFTY_F1M_ARM_OK) {
        note("not armed: arm.json: %s (it names %s)", swofty_f1m_arm_why(code), arm.exe_sha256);
        return 0;
    }
    char caps[512] = "";
    for (int i = 0; i < arm.count; i++) {
        if (strlen(caps) + strlen(arm.capabilities[i]) + 3 >= sizeof caps)
            break;
        if (i)
            strcat(caps, ", ");
        strcat(caps, arm.capabilities[i]);
    }
    note("armed for %s", caps);

    wchar_t core_path[MAX_PATH];
    swprintf(core_path, MAX_PATH, L"%ls\\swofty_std.dll", native_dir);
    HMODULE core = LoadLibraryW(core_path);
    if (!core) {
        note("core: %ls failed to load, error %lu", core_path, GetLastError());
        return 0;
    }
    SwoftyF1mCoreStartFn start = (SwoftyF1mCoreStartFn)(void *)GetProcAddress(core, "SwoftyF1mCoreStart");
    if (!start) {
        note("core: %ls has no SwoftyF1mCoreStart", core_path);
        return 0;
    }
    note("core: loaded %ls", core_path);
    SwoftyF1mBoot boot = {sizeof boot, SWOFTY_F1M_BOOT_VERSION, exe_path, native_dir, sha, lines, seconds};
    int started = start(&boot);
    if (started != 0) {
        note("core: SwoftyF1mCoreStart returned %d; plugins stay unloaded", started);
        return 0;
    }
    load_plugins(core);
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    DisableThreadLibraryCalls(self);

    wchar_t sys[MAX_PATH * 2];
    SWOFTY_FWD_ATTACH(self, sys, real, missing)
    forwards_missing = missing;

    GetModuleFileNameW(NULL, exe_path, MAX_PATH);
    wchar_t *slash = wcsrchr(exe_path, L'\\');
    if (!slash || _wcsicmp(slash + 1, HOST_EXE) != 0)
        return TRUE;
    size_t dir = (size_t)(slash - exe_path);
    if (dir + 32 >= MAX_PATH)
        return TRUE;
    wmemcpy(native_dir, exe_path, dir);
    wcscpy(native_dir + dir, L"\\swofty\\native");
    wchar_t arm_path[MAX_PATH];
    swprintf(arm_path, MAX_PATH, L"%ls\\arm.json", native_dir);
    if (GetFileAttributesW(arm_path) == INVALID_FILE_ATTRIBUTES)
        return TRUE;
    HANDLE t = CreateThread(NULL, 0, arm_worker, NULL, 0, NULL);
    if (t)
        CloseHandle(t);
    return TRUE;
}
