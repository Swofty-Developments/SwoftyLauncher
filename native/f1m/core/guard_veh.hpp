#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "../common/track_guard.h"

// track.guard's side of the Windows exception system: a vectored handler that answers an access violation reading at a
// guarded instruction, through a null base register, by pointing the register at a zeroed stand-in entry and running
// the instruction again (track_guard.h). Anything else, at any other address or through any other register, is passed
// on untouched. Header only, so win.cpp and its Wine test (native/test/f1m/guard_wine_test.cpp) run the same code.
namespace f1m::guard {

static_assert(offsetof(CONTEXT, R15) - offsetof(CONTEXT, Rax) == (SWOFTY_F1M_GUARD_REGS - 1) * sizeof(DWORD64),
              "CONTEXT holds Rax to R15 in encoding order");

inline constexpr size_t SITES = 8;

struct State {
    alignas(16) uint8_t standin[SWOFTY_F1M_GUARD_STANDIN_BYTES];
    uintptr_t sites[SITES];
    std::atomic<size_t> count{0};
    void *handler = nullptr;
    void (*caught)(uintptr_t) = nullptr;
};

inline State &state()
{
    static State s;
    return s;
}

inline bool copy(void *to, const void *from, size_t n)
{
    __try {
        std::memcpy(to, from, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline LONG CALLBACK fault(EXCEPTION_POINTERS *info)
{
    const EXCEPTION_RECORD *rec = info->ExceptionRecord;
    if (rec->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || rec->NumberParameters < 2 || rec->ExceptionInformation[0] != 0)
        return EXCEPTION_CONTINUE_SEARCH;
    State &s = state();
    auto at = reinterpret_cast<uintptr_t>(rec->ExceptionAddress);
    bool site = false;
    for (size_t i = 0, n = s.count.load(std::memory_order_acquire); i < n; i++)
        site = site || s.sites[i] == at;
    if (!site)
        return EXCEPTION_CONTINUE_SEARCH;
    uint8_t code[16];
    if (!copy(code, rec->ExceptionAddress, sizeof code))
        return EXCEPTION_CONTINUE_SEARCH;
    SwoftyF1mGuardRegs regs;
    std::memcpy(&regs, &info->ContextRecord->Rax, sizeof regs);
    if (!swofty_f1m_guard_repair(&regs, code, sizeof code, rec->ExceptionInformation[1], reinterpret_cast<uint64_t>(s.standin)))
        return EXCEPTION_CONTINUE_SEARCH;
    std::memcpy(&info->ContextRecord->Rax, &regs, sizeof regs);
    if (s.caught)
        s.caught(at);
    return EXCEPTION_CONTINUE_EXECUTION;
}

// Guards the instruction at `at`; `caught` is called with its address each time the guard answers a fault there. "" once
// it is in, else why not.
inline std::string add_site(uintptr_t at, void (*caught)(uintptr_t))
{
    State &s = state();
    size_t n = s.count.load();
    if (!at || n >= SITES)
        return "no room for another guarded instruction";
    if (!s.handler) {
        s.handler = AddVectoredExceptionHandler(1, fault);
        if (!s.handler)
            return "the exception handler would not register";
    }
    s.caught = caught;
    s.sites[n] = at;
    s.count.store(n + 1, std::memory_order_release);
    return {};
}

} // namespace f1m::guard
