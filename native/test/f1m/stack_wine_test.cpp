// Fills a thread's stack by endless recursion with the core's handlers in, as the game's thread has them: argv[1] is the
// file the crash record goes to, argv[2] how many bytes reserve_stack keeps free (0 leaves the call out). The process
// ends on the overflow; what the record says is run_f1m_stack_wine_test.sh's to read.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <intrin.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <string>

#include "crash.hpp"
#include "exit_record.hpp"

__attribute__((noinline)) static char touch(const volatile char *at) { return *at; }

static uint32_t g_reserve = 0;
static volatile int g_forever = 1;

__attribute__((noinline)) static int climb(int left)
{
    volatile char used[1024];
    used[left % 1024] = 1;
    return left ? climb(left - 1) + used[left % 1024] : 0;
}

static LONG CALLBACK passes(EXCEPTION_POINTERS *) { return EXCEPTION_CONTINUE_SEARCH; }

// What reaches a handler at all: the exception, its address and how much stack is left to answer it with.
static HANDLE g_seen = INVALID_HANDLE_VALUE;
static char g_line[200];
static std::atomic<int> g_noted{0};
static LONG CALLBACK notes(EXCEPTION_POINTERS *p)
{
    if (g_noted.fetch_add(1) > 6)
        return EXCEPTION_CONTINUE_SEARCH;
    const EXCEPTION_RECORD *r = p->ExceptionRecord;
    const uint64_t bottom = __readgsqword(0x1478), limit = __readgsqword(0x10), here = reinterpret_cast<uint64_t>(&bottom);
    int n = wsprintfA(g_line, "seen exception %08lx, %lu bytes above the end of the stack, %ld above its limit, target %lu\r\n",
                      r->ExceptionCode, static_cast<unsigned long>(here - bottom), static_cast<long>(here - limit),
                      static_cast<unsigned long>(r->NumberParameters > 1 ? r->ExceptionInformation[1] - bottom : 0));
    DWORD wrote = 0;
    WriteFile(g_seen, g_line, static_cast<DWORD>(n), &wrote, nullptr);
    return EXCEPTION_CONTINUE_SEARCH;
}

static std::atomic<uint64_t> g_limit{0};
static std::atomic<bool> g_read{false};

__attribute__((noinline)) static void read_page(const volatile char *at)
{
    __try {
        touch(at);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// Another thread reads the page Windows keeps below this one's stack in use; then the stack grows past it, far from full.
static DWORD WINAPI grows(void *)
{
    if (g_reserve && !f1m::crash::reserve_stack(g_reserve))
        ExitProcess(94);
    g_limit = __readgsqword(0x10);
    while (!g_read)
        Sleep(1);
    return static_cast<DWORD>(climb(200));
}

__attribute__((noinline)) static int fill(int depth)
{
    volatile char used[200];
    used[depth % 200] = static_cast<char>(depth);
    return g_forever ? fill(depth + 1) + used[depth % 200] : 0;
}

__attribute__((noinline)) static int leads_to_it(int depth) { return fill(depth) + g_forever; }

static DWORD WINAPI overflow(void *)
{
    if (g_reserve && !f1m::crash::reserve_stack(g_reserve))
        ExitProcess(94);
    if (g_reserve) {
        // A smaller one never takes the larger back.
        ULONG has = 0;
        if (!f1m::crash::reserve_stack(1) || !SetThreadStackGuarantee(&has) || has < g_reserve)
            ExitProcess(95);
    }
    return static_cast<DWORD>(leads_to_it(1));
}

int wmain(int argc, wchar_t **argv)
{
    if (argc < 3)
        return 90;
    if (argc == 3) {
        // The real exit code: a shell shows a fault's as its own.
        std::wstring line = L"\"" + std::wstring(argv[0]) + L"\" " + argv[1] + L" " + argv[2] + L" run";
        STARTUPINFOW si = {};
        si.cb = sizeof si;
        PROCESS_INFORMATION pi = {};
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
        if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
            return 96;
        WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD code = 0;
        GetExitCodeProcess(pi.hProcess, &code);
        std::printf("exit code 0x%08lx\n", code);
        return code != 0;
    }
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    const std::wstring record = argv[1], log = record + L".native", flag = record + L".flag";
    g_reserve = static_cast<uint32_t>(_wtoi(argv[2]));
    HANDLE h = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return 91;
    CloseHandle(h);
    // The core's four handlers, in its order: the track guard's, the exit record's, the crash record's, the draw guard's.
    AddVectoredExceptionHandler(1, passes);
    f1m::exit_record::install(log.c_str());
    if (!f1m::crash::install(record.c_str(), nullptr))
        return 92;
    AddVectoredExceptionHandler(1, passes);
    f1m::crash::arm_fault_flag(flag.c_str());
    if (wcsstr(argv[1], L"noted")) {
        g_seen = CreateFileW((record + L".seen").c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
        AddVectoredExceptionHandler(1, notes);
    }
    const bool guard = wcsstr(argv[1], L"guard") != nullptr;
    // The size of the game's own main thread.
    HANDLE t = CreateThread(nullptr, 12000000, guard ? grows : overflow, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (!t)
        return 93;
    if (guard) {
        while (!g_limit)
            Sleep(1);
        const wchar_t *pages = wcsstr(argv[1], L"guard") + 5;
        for (int page = 1; page <= _wtoi(pages); page++)
            read_page(reinterpret_cast<const volatile char *>(g_limit.load() - 4096ull * page + 8));
        g_read = true;
    }
    WaitForSingleObject(t, INFINITE);
    return 0;
}
