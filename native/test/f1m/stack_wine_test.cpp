// Fills a thread's stack by endless recursion with the core's handlers in, as the game's thread has them: argv[1] is the
// file the crash record goes to, argv[2] how many bytes reserve_stack keeps free (0 leaves the call out). The process
// ends on the overflow; what the record says is run_f1m_stack_wine_test.sh's to read.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <string>

#include "crash.hpp"
#include "exit_record.hpp"

static uint32_t g_reserve = 0;
static volatile int g_forever = 1;

static LONG CALLBACK passes(EXCEPTION_POINTERS *) { return EXCEPTION_CONTINUE_SEARCH; }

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
    // The size of the game's own main thread.
    HANDLE t = CreateThread(nullptr, 12000000, overflow, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (!t)
        return 93;
    WaitForSingleObject(t, INFINITE);
    return 0;
}
