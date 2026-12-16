// track.guard on the Windows exception system (native/f1m/core/guard_veh.hpp, the code win.cpp runs): a load through a
// null base register at a guarded instruction is answered by the stand-in entry and runs on; the same fault at an
// instruction that is not guarded, or through a register that is not null, reaches the program's own handler.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdio>

#include "guard_veh.hpp"

extern "C" {
uint32_t guarded_load(void);
uint32_t unguarded_load(void);
uint32_t bad_base_load(void);
void guarded_site(void);
}

__asm__(".text\n"
        ".globl guarded_load\n"
        "guarded_load:\n"
        "  push %r13\n"
        "  xor %r13d, %r13d\n"
        ".globl guarded_site\n"
        "guarded_site:\n"
        "  movzbl 0x110(%r13), %eax\n"
        "  pop %r13\n"
        "  ret\n"
        ".globl unguarded_load\n"
        "unguarded_load:\n"
        "  push %r13\n"
        "  xor %r13d, %r13d\n"
        "  movzbl 0x110(%r13), %eax\n"
        "  pop %r13\n"
        "  ret\n"
        ".globl bad_base_load\n"
        "bad_base_load:\n"
        "  push %r13\n"
        "  mov $8, %r13d\n"
        ".globl bad_base_site\n"
        "bad_base_site:\n"
        "  movzbl 0x110(%r13), %eax\n"
        "  pop %r13\n"
        "  ret\n");

extern "C" void bad_base_site(void);

static int fails = 0;
static int caught_count = 0;
static uintptr_t caught_at = 0;

static void check(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        fails++;
}

static DWORD faults(uint32_t (*fn)(void), uint32_t *out)
{
    DWORD code = 0;
    __try {
        *out = fn();
    } __except (code = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
    }
    return code;
}

int main()
{
    auto &st = f1m::guard::state();
    st.standin[0x110] = 0x5a;
    uint32_t got = 0;
    check(faults(guarded_load, &got) == EXCEPTION_ACCESS_VIOLATION,
          "before the guard is in, the null load is the game's own crash");
    auto why = f1m::guard::add_site(reinterpret_cast<uintptr_t>(&guarded_site), [](uintptr_t at) {
        caught_count++;
        caught_at = at;
    });
    check(why.empty(), "a site goes in");
    got = 0;
    check(faults(guarded_load, &got) == 0 && got == 0x5a,
          "a null base at the guarded instruction reads the stand-in entry and runs on");
    check(caught_count == 1 && caught_at == reinterpret_cast<uintptr_t>(&guarded_site),
          "the catch is reported with the site's address");
    got = 0;
    check(faults(guarded_load, &got) == 0 && got == 0x5a && caught_count == 2, "it answers every time");
    check(faults(unguarded_load, &got) == EXCEPTION_ACCESS_VIOLATION, "the same fault at another instruction is not answered");
    check(faults(bad_base_load, &got) == EXCEPTION_ACCESS_VIOLATION, "a base register that is not null is not answered");
    check(caught_count == 2, "only the guarded fault was counted");
    check(!f1m::guard::add_site(0, nullptr).empty(), "no site at address 0");
    std::printf("f1m track guard (wine): %s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
