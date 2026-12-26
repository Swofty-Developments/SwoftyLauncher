// Stands in for the game under Wine: the block maker and the pool thread's order with the game's own bytes at the places
// the core and the plugin look at, the core's three hooks, and the loader's API. Usage: fake_game.exe <case>
#include <windows.h>

#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "safetyhook.hpp"
#include "swofty_api.h"

extern "C" {
extern char game_code[], game_code_end[], game_maker[], game_order[];
uint32_t order_spare(void *pool);
uint32_t order_needed(void *pool);
uint32_t create_heap(void *device, const uint64_t *desc, const void *iid, void **heap);
extern uint64_t default_bytes;
uint64_t default_bytes = 128ull << 20;
extern uint64_t made_block[32];
uint64_t made_block[32];
void *device_table[32] = {};
extern void *device_object[1];
void *device_object[1] = {device_table};
extern char device_state[0x900];
char device_state[0x900];
}

asm(R"(
    .section .xtls,"xr"
    .globl game_code, game_code_end, game_maker, game_order, order_spare, order_needed
    .p2align 4
game_code:
game_maker:
    push %r15
    push %r14
    push %r12
    push %rsi
    push %rdi
    push %rbx
    sub $0x68, %rsp
    mov %rcx, %rsi
    lea device_state(%rip), %rbx
    lea device_object(%rip), %r14
    lea made_block(%rip), %rdi
    mov default_bytes(%rip), %r15
    mov %r15, 0x38(%rsp)
    mov (%r14), %rax
    .org game_maker + 0x15d, 0x90
    lea 0x38(%rsp), %rdx
    mov %r14, %rcx
    mov %rdi, %r9
    call *0xe0(%rax)
    mov 0x880(%rbx), %ecx
    lea -0x8086(%rcx), %edx
    cmp $2, %edx
    jb 1f
1:
    add $0x68, %rsp
    pop %rbx
    pop %rdi
    pop %rsi
    pop %r12
    pop %r14
    pop %r15
    ret
    .p2align 4
order_spare:
    push %rsi
    push %r13
    sub $0x48, %rsp
    movups %xmm6, 0x20(%rsp)
    movups %xmm7, 0x30(%rsp)
    mov %rcx, %rsi
    xor %r13d, %r13d
    mov $0x3f800000, %eax
    movd %eax, %xmm6
    pxor %xmm7, %xmm7
    .byte 0x45,0x85,0xed,0x75,0x10,0xc5,0xf8,0x2e,0xf7,0x76,0x0a
game_order:
    .byte 0x48,0x89,0xf1,0x31,0xd2
    call game_maker
    .byte 0x48,0x8b,0x8e,0x10,0x01,0x00,0x00
    movups 0x20(%rsp), %xmm6
    movups 0x30(%rsp), %xmm7
    add $0x48, %rsp
    pop %r13
    pop %rsi
    ret
    .p2align 4
order_needed:
    sub $0x28, %rsp
    call game_maker
    add $0x28, %rsp
    ret
game_code_end:
    .text
)");

namespace {

constexpr uint32_t OUT_OF_MEMORY = 0x8007000e;
CRITICAL_SECTION lines_lock;
std::vector<std::string> lines;
int asked, seen_by_log, seen_by_guard, failed;
uint64_t asked_bytes;
safetyhook::MidHook log_hook, guard_hook, order_hook;

void expect(bool ok, const char *what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failed += !ok;
}

void game_log(const char *fmt, ...)
{
    char text[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(text, sizeof text, fmt, args);
    va_end(args);
    std::printf("     log: %s\n", text);
    EnterCriticalSection(&lines_lock);
    lines.push_back(text);
    LeaveCriticalSection(&lines_lock);
}

int told(const char *part)
{
    EnterCriticalSection(&lines_lock);
    int n = 0;
    for (const auto &l : lines)
        n += l.find(part) != std::string::npos;
    LeaveCriticalSection(&lines_lock);
    return n;
}

bool wait_for(const char *part)
{
    for (int i = 0; i < 300 && !told(part); i++)
        Sleep(20);
    return told(part) == 1;
}

uintptr_t module_base() { return uintptr_t(GetModuleHandleW(nullptr)); }

int scan(const char *, const char *pattern, uintptr_t *out)
{
    std::vector<int> want;
    for (const char *p = pattern; *p;) {
        if (*p == ' ') {
            p++;
            continue;
        }
        want.push_back(*p == '?' ? -1 : int(std::strtoul(std::string(p, 2).c_str(), nullptr, 16)));
        p += 2;
    }
    int hits = 0;
    for (const char *at = game_code; at + want.size() <= game_code_end; at++) {
        size_t i = 0;
        while (i < want.size() && (want[i] < 0 || uint8_t(at[i]) == want[i]))
            i++;
        if (i == want.size() && !hits++)
            *out = uintptr_t(at);
    }
    return hits;
}

void after_call(safetyhook::Context &c) { seen_by_log += uint32_t(c.rax) == OUT_OF_MEMORY; }
void at_guard(safetyhook::Context &c) { seen_by_guard += uint32_t(c.rax) == OUT_OF_MEMORY; }
void at_order(safetyhook::Context &) {}

bool core_hooks()
{
    const auto put = [](safetyhook::MidHook &h, char *at, safetyhook::MidHookFn fn) {
        auto made = safetyhook::MidHook::create(at, fn);
        if (made)
            h = std::move(*made);
        return made.has_value() && uint8_t(*at) == 0xe9;
    };
    return put(log_hook, game_maker + 0x16e, after_call) && put(guard_hook, game_maker + 0x174, at_guard) &&
           put(order_hook, game_order, at_order);
}

}

uint32_t create_heap(void *device, const uint64_t *desc, const void *, void **heap)
{
    asked++;
    asked_bytes = *desc;
    if (device != device_object || heap != reinterpret_cast<void **>(made_block))
        asked_bytes = 0;
    return 0;
}

int main(int argc, char **argv)
{
    const std::string which = argc > 1 ? argv[1] : "";
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    InitializeCriticalSection(&lines_lock);
    device_table[0xe0 / 8] = reinterpret_cast<void *>(create_heap);
    static char pool[0x200];
    const std::string before(game_maker, 0x174);

    HMODULE m = LoadLibraryW(L"swofty_refuse_spare.dll");
    const auto init = m ? reinterpret_cast<SwoftyAddonInitFn>(reinterpret_cast<void *>(GetProcAddress(m, "SwoftyAddonInit"))) : nullptr;
    expect(init, "the plugin loads");
    if (!init)
        return 1;
    static SwoftyApi api{};
    api.version = 1;
    api.log = game_log;
    api.module_base = module_base;
    api.scan = scan;
    expect(init(&api) == 1, "the plugin starts");

    if (which == "armed") {
        Sleep(400);
        expect(before == std::string(game_maker, 0x174), "it changes no code before the core's hooks are there");
        expect(core_hooks(), "the stand-ins for the core's hooks are in");
        expect(wait_for("TEST BUILD: the next 3 spare block(s)"), "it says that it is armed");
        expect(order_needed(pool) == 0 && asked == 1 && asked_bytes == 128ull << 20, "a needed block reaches Windows");
        expect(order_spare(pool) == OUT_OF_MEMORY && asked == 1, "the first spare is refused and Windows is not asked");
        expect(order_needed(pool) == 0 && asked == 2, "a needed block after it reaches Windows");
        default_bytes = 256ull << 20;
        expect(order_spare(pool) == 0 && asked == 3 && asked_bytes == default_bytes, "a spare of 256 MiB reaches Windows");
        default_bytes = 128ull << 20;
        expect(order_spare(pool) == OUT_OF_MEMORY && order_spare(pool) == OUT_OF_MEMORY && asked == 3, "two more are refused");
        expect(order_spare(pool) == 0 && asked == 4 && order_spare(pool) == 0 && asked == 5, "every later spare reaches Windows");
        expect(seen_by_log == 3 && seen_by_guard == 3, "both hooks after the call see exactly the three refusals");
        expect(wait_for("all 3 refusals are done"), "it says that it is done");
        expect(told("FORCED refusal") == 3 && told("FORCED refusal 1 of 3") == 1 && told("FORCED refusal 3 of 3") == 1,
               "each refusal has its own line");
    } else {
        if (which != "no-core")
            expect(core_hooks(), "the stand-ins for the core's hooks are in");
        Sleep(1000);
        expect(which == "no-core" ? lines.empty() : told("refuse spare blocks off") == 1, "it says that it is off, or still waits");
        expect(std::string(game_maker, 0x16e) == before.substr(0, 0x16e), "it changes no code");
        for (int i = 0; i < 5; i++)
            order_spare(pool);
        expect(asked == 5 && !told("FORCED"), "every spare reaches Windows");
    }
    std::printf("%s: %s\n", which.c_str(), failed ? "FAILED" : "all ok");
    std::fflush(stdout);
    TerminateProcess(GetCurrentProcess(), failed != 0);
}
