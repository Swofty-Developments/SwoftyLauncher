#include "core/diagnostics/crash/stall_walk.hpp"
#include "core/diagnostics/reach_sample_logic.hpp"
#include "core/runtime/runtime.hpp"

#include <windows.h>

#include <tlhelp32.h>

#include <swofty/mixin.hpp>

#include "swofty_api.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>

// Reach sampler: which game functions run, by phase, in a real session. A diagnostics switch for the capacity work
// (the GT3 repo's lanes/sixty-scan.md "runtime reach list"): the static call graph misses vtable and callback reach, so
// the inventory of 32-car limits is ranked by what a 28- or 32-car race actually runs. Off unless
// SWOFTY_REACH_SAMPLE=1, and meant for the test box only. It writes no code.
//
// Once a second a thread picks the busiest threads of the process (the processor time each took in that second, at
// least 20 ms, at most SWOFTY_REACH_SAMPLE_THREADS, default 24). Every SWOFTY_REACH_SAMPLE_PERIOD_MS (default 10) it
// suspends each of them in turn, unwinds up to SWOFTY_REACH_SAMPLE_DEPTH frames (default 32) over the modules' own
// function tables (read before any thread is suspended, so the walk takes no lock and allocates nothing), resumes it
// and counts every game function on the stack in the table of the current phase: boot until session.start, session
// until race.start, race until session.end. The walk reads the stack only between the thread's rsp and its stack base
// and the unwind data only inside its module (rs::unwind), so a garbage frame ends it without a fault: a fault while
// the thread is suspended could wait on a lock that thread holds. An SEH guard stays for a module unloaded since the
// last module read, and the crash handler leaves that fault to it.
//
// Every SWOFTY_REACH_SAMPLE_FLUSH_S (default 15) it logs the functions each phase saw since the last flush, and at
// session.end every function of every phase with its final counts, each entry <key>:<incl>:<top>:<self> (the key the
// RVA where the function's .pdata entry begins, or a leaf pc's RVA with bit 31 set; reach_sample_logic.hpp):
//   [reach] <phase> new: 5f11f0:40:3:1 621be0:12:0:0 ...
//   [reach] <phase> final: ...
// and a summary every 60 s.

namespace runtime {
void crash_quiet_thread(unsigned long tid);
}

namespace {

namespace rs = runtime::reach_sample;

constexpr size_t TABLE_SLOTS = 1u << 16;
constexpr size_t MAX_MODULES = 512;
constexpr size_t MAX_SEEN = 1024;
constexpr uint64_t BUSY_FLOOR = 200000;
constexpr size_t LINE = 1024;

struct Module {
    uintptr_t base = 0, end = 0;
    const RUNTIME_FUNCTION *f = nullptr;
    size_t n = 0;
};

struct Chosen {
    HANDLE h = nullptr;
    uint32_t tid = 0;
    uintptr_t stack_base = 0;
};

constinit rs::Settings settings;
constinit rs::Table tables[rs::PHASES];
constinit Module modules[MAX_MODULES];
constinit size_t module_count = 0;
constinit uintptr_t game_base = 0, game_end = 0;
constinit Chosen chosen[rs::MAX_THREADS];
constinit size_t chosen_count = 0;
constinit uint32_t seen_tid[MAX_SEEN];
constinit uint64_t seen_cpu[MAX_SEEN];
constinit size_t seen_count = 0;
constinit rs::Busy busy[MAX_SEEN];
constinit uint32_t now_tid[MAX_SEEN];
constinit uint64_t now_cpu[MAX_SEEN];
constinit char line[LINE];
constinit uintptr_t walk_lo = 0, walk_hi = 0;
constinit DWORD sampler_tid = 0;
constinit std::atomic<uint8_t> phase{rs::BOOT};
constinit std::atomic<bool> final_wanted{false};
constinit uint64_t samples = 0, misses = 0, faults = 0, passes = 0, pass_us = 0;

using QueryThread = LONG(WINAPI *)(HANDLE, int, void *, ULONG, ULONG *);
constinit QueryThread query_thread = nullptr;

const IMAGE_DATA_DIRECTORY *exception_dir(uintptr_t base, uintptr_t &size)
{
    auto dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return nullptr;
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64 *>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
        return nullptr;
    size = nt->OptionalHeader.SizeOfImage;
    if (nt->OptionalHeader.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_EXCEPTION)
        return nullptr;
    const IMAGE_DATA_DIRECTORY *d = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    return d->VirtualAddress && d->Size >= sizeof(RUNTIME_FUNCTION) && d->VirtualAddress + d->Size <= size ? d : nullptr;
}

void read_modules()
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snap == INVALID_HANDLE_VALUE)
        return;
    size_t n = 0;
    MODULEENTRY32W m{};
    m.dwSize = sizeof m;
    for (BOOL more = Module32FirstW(snap, &m); more && n < MAX_MODULES; more = Module32NextW(snap, &m)) {
        uintptr_t base = reinterpret_cast<uintptr_t>(m.modBaseAddr), size = 0;
        const IMAGE_DATA_DIRECTORY *d = exception_dir(base, size);
        modules[n] = {base, base + m.modBaseSize, nullptr, 0};
        if (d)
            modules[n] = {base, base + m.modBaseSize, reinterpret_cast<const RUNTIME_FUNCTION *>(base + d->VirtualAddress),
                          d->Size / sizeof(RUNTIME_FUNCTION)};
        n++;
    }
    CloseHandle(snap);
    for (size_t i = 1; i < n; i++)
        for (size_t j = i; j > 0 && modules[j - 1].base > modules[j].base; j--) {
            Module x = modules[j];
            modules[j] = modules[j - 1];
            modules[j - 1] = x;
        }
    module_count = n;
}

const Module *module_at(uintptr_t pc)
{
    size_t lo = 0, hi = module_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (pc < modules[mid].base)
            hi = mid;
        else if (pc >= modules[mid].end)
            lo = mid + 1;
        else
            return &modules[mid];
    }
    return nullptr;
}

const RUNTIME_FUNCTION *entry_in(const Module &m, uintptr_t pc)
{
    uint32_t rva = uint32_t(pc - m.base);
    size_t lo = 0, hi = m.n;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (rva < m.f[mid].BeginAddress)
            hi = mid;
        else if (rva >= m.f[mid].EndAddress)
            lo = mid + 1;
        else
            return &m.f[mid];
    }
    return nullptr;
}

bool stack_read(uint64_t a, uint64_t &v)
{
    if (a < walk_lo || a > walk_hi - 8 || (a & 7))
        return false;
    v = *reinterpret_cast<const uint64_t *>(a);
    return true;
}

int frames(rs::Regs &g, int max, uint64_t *rip)
{
    int n = 0;
    while (n < max && g.rip) {
        rip[n++] = g.rip;
        const uint64_t before = g.r[rs::RSP];
        if (before < walk_lo || before >= walk_hi)
            break;
        const Module *m = module_at(uintptr_t(g.rip));
        const RUNTIME_FUNCTION *f = m && m->f ? entry_in(*m, uintptr_t(g.rip)) : nullptr;
        if (f) {
            auto image = [m](uint64_t a, size_t bytes) -> const uint8_t * {
                return a >= m->base && a + bytes <= m->end ? reinterpret_cast<const uint8_t *>(a) : nullptr;
            };
            if (!rs::unwind(g, m->base, {f->BeginAddress, f->EndAddress, f->UnwindData}, stack_read, image))
                break;
        } else {
            uint64_t ret = 0;
            if (!stack_read(before, ret))
                break;
            g.rip = ret;
            g.r[rs::RSP] = before + 8;
        }
        if (g.r[rs::RSP] <= before)
            break;
    }
    return n;
}

struct Walk {
    rs::Regs g;
    int max = 0, n = 0;
    uint64_t *rip = nullptr;
};

int walk(const CONTEXT &ctx, int max, uint64_t *rip, bool &faulted)
{
    Walk w;
    const DWORD64 regs[16] = {ctx.Rax, ctx.Rcx, ctx.Rdx, ctx.Rbx, ctx.Rsp, ctx.Rbp, ctx.Rsi, ctx.Rdi,
                              ctx.R8,  ctx.R9,  ctx.R10, ctx.R11, ctx.R12, ctx.R13, ctx.R14, ctx.R15};
    for (int i = 0; i < 16; i++)
        w.g.r[i] = regs[i];
    w.g.rip = ctx.Rip;
    w.max = max;
    w.rip = rip;
    for (int i = 0; i < max; i++)
        rip[i] = 0;
    faulted = !stall_walk::guarded(
        [](void *p) {
            Walk &x = *static_cast<Walk *>(p);
            x.n = frames(x.g, x.max, x.rip);
        },
        &w);
    if (!faulted)
        return w.n;
    int n = 0;
    while (n < max && rip[n])
        n++;
    return n;
}

uint32_t key_of(uint64_t pc)
{
    if (pc < game_base || pc >= game_end)
        return 0;
    const Module *m = module_at(uintptr_t(pc));
    const RUNTIME_FUNCTION *f = m && m->f ? entry_in(*m, uintptr_t(pc)) : nullptr;
    return f ? f->BeginAddress : uint32_t(pc - game_base) | rs::LEAF;
}

uintptr_t stack_base_of(HANDLE h)
{
    struct {
        LONG status;
        void *teb;
        uintptr_t pid, tid;
        uintptr_t affinity;
        LONG priority, base;
    } tbi{};
    if (!query_thread || query_thread(h, 0, &tbi, sizeof tbi, nullptr) < 0 || !tbi.teb)
        return 0;
    return reinterpret_cast<uintptr_t>(static_cast<NT_TIB *>(tbi.teb)->StackBase);
}

uint64_t cpu_of(HANDLE h)
{
    FILETIME created, exited, kernel, user;
    if (!GetThreadTimes(h, &created, &exited, &kernel, &user))
        return 0;
    return ((uint64_t(kernel.dwHighDateTime) << 32) | kernel.dwLowDateTime) +
           ((uint64_t(user.dwHighDateTime) << 32) | user.dwLowDateTime);
}

void choose_threads()
{
    for (size_t i = 0; i < chosen_count; i++)
        CloseHandle(chosen[i].h);
    chosen_count = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return;
    size_t n = 0;
    THREADENTRY32 t{};
    t.dwSize = sizeof t;
    DWORD pid = GetCurrentProcessId();
    for (BOOL more = Thread32First(snap, &t); more && n < MAX_SEEN; more = Thread32Next(snap, &t)) {
        if (t.th32OwnerProcessID != pid || t.th32ThreadID == sampler_tid)
            continue;
        HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, t.th32ThreadID);
        if (!h)
            continue;
        uint64_t cpu = cpu_of(h);
        CloseHandle(h);
        uint64_t before = cpu;
        for (size_t i = 0; i < seen_count; i++)
            if (seen_tid[i] == t.th32ThreadID) {
                before = seen_cpu[i];
                break;
            }
        now_tid[n] = t.th32ThreadID;
        now_cpu[n] = cpu;
        busy[n] = {t.th32ThreadID, cpu > before ? cpu - before : 0};
        n++;
    }
    CloseHandle(snap);
    std::memcpy(seen_tid, now_tid, n * sizeof *seen_tid);
    std::memcpy(seen_cpu, now_cpu, n * sizeof *seen_cpu);
    seen_count = n;
    size_t k = rs::choose(busy, n, settings.threads, BUSY_FLOOR);
    for (size_t i = 0; i < k; i++) {
        HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, busy[i].tid);
        if (!h)
            continue;
        uintptr_t top = stack_base_of(h);
        if (!top) {
            CloseHandle(h);
            continue;
        }
        chosen[chosen_count++] = {h, busy[i].tid, top};
    }
}

void sample(const Chosen &c, rs::Table &table)
{
    uint64_t rip[rs::MAX_DEPTH];
    uint32_t keys[rs::MAX_DEPTH];
    int n = 0;
    bool faulted = false, read = false;
    if (SuspendThread(c.h) == DWORD(-1)) {
        misses++;
        return;
    }
    alignas(16) CONTEXT ctx{};
    ctx.ContextFlags = CONTEXT_FULL;
    if (GetThreadContext(c.h, &ctx)) {
        walk_lo = ctx.Rsp;
        walk_hi = c.stack_base;
        n = walk(ctx, int(settings.depth), rip, faulted);
        read = true;
    }
    ResumeThread(c.h);
    if (!read) {
        misses++;
        return;
    }
    faults += faulted;
    for (int i = 0; i < n; i++)
        keys[i] = key_of(i ? rip[i] - 1 : rip[i]);
    rs::record(table, keys, size_t(n), n > 0 && keys[0] != 0);
    samples++;
}

void flush(bool final)
{
    for (size_t p = 0; p < rs::PHASES; p++) {
        char prefix[32];
        std::snprintf(prefix, sizeof prefix, "[reach] %s %s:", rs::phase_name(p), final ? "final" : "new");
        rs::lines(tables[p], prefix, !final, line, sizeof line, [](const char *l) { swofty::log("%s", l); });
    }
}

void summary()
{
    unsigned long long s = samples, m = misses, f = faults, d = tables[0].dropped + tables[1].dropped + tables[2].dropped,
                       us = passes ? pass_us / passes : 0;
    swofty::log("[reach] %llu samples (%llu threads not read, %llu walks cut by a fault), %zu threads now, phase %s; "
                "functions: %zu boot, %zu session, %zu race, %llu not kept; %llu us a pass",
                s, m, f, chosen_count, rs::phase_name(phase.load()), tables[0].used, tables[1].used, tables[2].used, d, us);
}

DWORD WINAPI sampler(LPVOID)
{
    sampler_tid = GetCurrentThreadId();
    runtime::crash_quiet_thread(sampler_tid);
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    uint64_t next_choice = 0, next_modules = 0, next_flush = GetTickCount64() + settings.flush_s * 1000ull,
             next_summary = GetTickCount64() + 60000;
    for (;;) {
        uint64_t now = GetTickCount64();
        if (now >= next_modules) {
            read_modules();
            next_modules = now + 10000;
        }
        if (now >= next_choice) {
            choose_threads();
            next_choice = now + 1000;
        }
        LARGE_INTEGER a, b;
        QueryPerformanceCounter(&a);
        rs::Table &table = tables[phase.load(std::memory_order_relaxed)];
        for (size_t i = 0; i < chosen_count; i++)
            sample(chosen[i], table);
        QueryPerformanceCounter(&b);
        passes++;
        pass_us += uint64_t(b.QuadPart - a.QuadPart) * 1000000ull / uint64_t(freq.QuadPart);
        if (final_wanted.exchange(false)) {
            flush(true);
            summary();
        } else if (now >= next_flush) {
            flush(false);
            next_flush = now + settings.flush_s * 1000ull;
        }
        if (now >= next_summary) {
            summary();
            next_summary = now + 60000;
        }
        Sleep(settings.period_ms);
    }
}

void on_event(const SwoftyEvent *, void *user)
{
    uintptr_t what = reinterpret_cast<uintptr_t>(user);
    if (what == rs::PHASES) {
        phase.store(rs::BOOT);
        final_wanted.store(true);
        return;
    }
    phase.store(uint8_t(what));
}

const char *env(const char *name, char *buf, DWORD cap)
{
    DWORD n = GetEnvironmentVariableA(name, buf, cap);
    return n && n < cap ? buf : nullptr;
}

}

namespace runtime {

void reach_sample_setup()
{
    static bool done;
    if (done)
        return;
    done = true;
    char v[16] = {};
    const char *on = env("SWOFTY_REACH_SAMPLE", v, sizeof v);
    if (!on || std::strcmp(on, "1") != 0)
        return;
    settings.period_ms = rs::setting(env("SWOFTY_REACH_SAMPLE_PERIOD_MS", v, sizeof v), settings.period_ms, 1, 1000);
    settings.threads = rs::setting(env("SWOFTY_REACH_SAMPLE_THREADS", v, sizeof v), settings.threads, 1, rs::MAX_THREADS);
    settings.depth = rs::setting(env("SWOFTY_REACH_SAMPLE_DEPTH", v, sizeof v), settings.depth, 1, rs::MAX_DEPTH);
    settings.flush_s = rs::setting(env("SWOFTY_REACH_SAMPLE_FLUSH_S", v, sizeof v), settings.flush_s, 1, 3600);
    uintptr_t size = 0;
    game_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (!exception_dir(game_base, size)) {
        swofty::log("[reach] off: the game image has no function table");
        return;
    }
    game_end = game_base + size;
    auto *slots = static_cast<rs::Entry *>(
        VirtualAlloc(nullptr, rs::PHASES * TABLE_SLOTS * sizeof(rs::Entry), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!slots) {
        swofty::log("[reach] off: no memory for the tables");
        return;
    }
    for (size_t p = 0; p < rs::PHASES; p++)
        tables[p] = {slots + p * TABLE_SLOTS, TABLE_SLOTS - 1, 0, 0};
    query_thread = reinterpret_cast<QueryThread>(
        reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread")));
    const SwoftyEvents *ev = events_table();
    const char *names[] = {SWOFTY_EVENT_SESSION_START, SWOFTY_EVENT_RACE_START, SWOFTY_EVENT_SESSION_END};
    const uintptr_t phases[] = {rs::SESSION, rs::RACE, rs::PHASES};
    for (size_t i = 0; i < 3; i++) {
        uint32_t token = 0;
        if (!ev || ev->subscribe(names[i], on_event, reinterpret_cast<void *>(phases[i]), &token) != SWOFTY_ASSET_OK)
            swofty::log("[reach] %s is not read: the core's events are off, so its samples stay in the phase before",
                        names[i]);
    }
    HANDLE t = CreateThread(nullptr, 256 << 10, sampler, nullptr, 0, nullptr);
    if (!t) {
        swofty::log("[reach] off: CreateThread failed (%lu)", GetLastError());
        return;
    }
    CloseHandle(t);
    swofty::log("[reach] sampling the %u busiest threads every %u ms, %u frames deep; new functions every %u s",
                settings.threads, settings.period_ms, settings.depth, settings.flush_s);
}

}
