#include "core/capacity/extension_stub_logic.hpp"
#include "core/capacity/hooked_logic.hpp"
#include "core/capacity/port_logic.hpp"
#include "core/capacity/overtake_stats_logic.hpp"
#include "core/capacity/ruleset_entries_logic.hpp"
#include "core/capacity/session_bounds_logic.hpp"
#include "core/capacity/grid_order_logic.hpp"
#include "core/capacity/team_list_logic.hpp"
#include "core/capacity/result_rows_logic.hpp"
#include "core/capacity/minimap_markers_logic.hpp"
#include "core/capacity/broadcast_rundown_cards_logic.hpp"
#include "core/capacity/renderer_car_slots_logic.hpp"
#include "core/capacity/virtual_entrant_pit_logic.hpp"
#include "core/diagnostics/field_census.hpp"
#include "core/capacity/wide_logic.hpp"
#include "core/capacity/placement_requests.hpp"
#include "core/capacity/plans_ers_use_data.hpp"
#include "core/capacity/plans_ai_yellow.hpp"
#include "core/capacity/plans_marshal_zone.hpp"
#include "core/capacity/plans_misconduct_pairs.hpp"
#include "core/capacity/plans_car_physics_slots.hpp"
#include "core/capacity/plans_engine_modes.hpp"
#include "core/capacity/plans_skidmark_records.hpp"
#include "core/capacity/plans_steering_wheel.hpp"
#include "core/capacity/plans_track_surface.hpp"
#include "core/capacity/plans_yellow_flags.hpp"
#include "core/capacity/replay_chunks_logic.hpp"
#include "core/capacity/relocate.hpp"
#include "core/capacity/rip_scan.hpp"
#include "core/capacity/vehicle_table.hpp"
#include "core/runtime/build.hpp"
#include "core/runtime/env_switch.hpp"
#include "core/diagnostics/field_census.hpp"
#include "core/apply/moments.hpp"
#include "core/guards/session/replay_grid_logic.hpp"
#include "core/runtime/loader/bindings.hpp"
#include "core/runtime/runtime.hpp"

#include <windows.h>

#include <tlhelp32.h>

#include "Zydis.h"
#include <safetyhook.hpp>

#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Applies the relocation plans (relocate_logic.hpp). For each plan, all or nothing: every accessor site resolves
// through its KB binding (or, for a function-scoped accessor, its function's binding plus the running build's offset,
// where the bytes must equal the instruction the plan names: fn_site_logic.hpp), decodes, and holds the old value the
// plan names; then the image owner's block is allocated near the image, and with every other thread of the process
// suspended the moved bytes are copied into it and every field is written, so no game thread runs a half-written
// instruction or writes the old copy after it was taken. Nothing in the frozen stretch allocates or logs (a suspended
// thread may hold the heap lock). One failure and the plan patches nothing and says why. Plans run once, when the game
// code reads decrypted (at the end of attach on a plain build), so no mixin has hooked an accessor yet; a site a hook
// already covers does not decode as the plan expects and the plan is refused.
//
// A hooked accessor (Field::disp8, Field::imm_wide) is re-encoded into a core stub, and an inline hook at its site jumps
// there; the stub runs the re-encoded instruction and jumps into the hook's trampoline just past its copy of that
// instruction, so the trampoline runs the rest of the covered bytes and returns to the game (hooked_logic.hpp). Every
// check (encoding, span, bindings inside the span, overlap) runs before the plan writes a byte. The hooks are created
// disabled before the threads are frozen (creating one allocates), the in-place fields are written frozen, and the
// hooks are enabled after the thaw, each enable trapping the threads itself. That stretch is harmless only while the
// owner is not in use, so hooked accessors belong to plans applied before their owner is live.

namespace {

namespace cap = swofty_core::capacity;

constexpr size_t MAX_PLANS = 32;
constexpr size_t LOGGED_PATCHES = 8;
constexpr uint64_t REACH = 0x7fff0000ull;
constexpr uint64_t GRANULE = 0x10000;
constexpr size_t MAX_THREADS = 1024;

struct State {
    const cap::Plan *plan = nullptr;
    cap::Layout layout;
    uint64_t block = 0;
};

constinit State states[MAX_PLANS];
constinit size_t state_count = 0;

// What a plan's ready hook needs: clear newly allocated bytes and any in-place table growth before construction.
struct Ready {
    const cap::Plan *plan = nullptr;
    cap::Layout layout;
    uint64_t key = 0;
};

constinit Ready readies[MAX_PLANS];

// Per plan: how often an extension stub saw an id at or past VEHICLES (the stubs lock inc it), and whether that was
// logged.
constinit uint64_t strays[MAX_PLANS] = {};
constinit std::atomic<bool> strays_logged[MAX_PLANS] = {};

// Per plan: the last owner its ready hook zeroed and how many it zeroed. The first few are logged: they are the census
// line that shows an owner without a singleton global is first allocated after the plan applied (lanes/COMMON.md item 11,
// amendment 5).
constexpr uint64_t OWNERS_LOGGED = 4;
constinit std::atomic<uint64_t> latest[MAX_PLANS] = {};
constinit std::atomic<uint64_t> made_owners[MAX_PLANS] = {};

void on_ready(size_t slot, uint64_t owner)
{
    const Ready &r = readies[slot];
    if (!r.plan || !owner)
        return;
    uint32_t stock = r.plan->owner.size;
    std::memset(reinterpret_cast<void *>(owner + stock), 0, r.layout.size - stock);
    const cap::ReadyZero &zero = r.plan->ready_zero;
    if (zero.to)
        std::memset(reinterpret_cast<void *>(owner + zero.from), 0, zero.to - zero.from);
    for (size_t x = 0; x < r.plan->extensions.size(); x++)
        if (r.layout.ext[x].tag) {
            uint64_t tag = cap::step_tag(r.plan->extensions[x], owner, r.key);
            std::memcpy(reinterpret_cast<void *>(owner + r.layout.ext[x].tag), &tag, sizeof tag);
        }
    latest[slot].store(owner, std::memory_order_release);
    if (r.plan->owner_ready)
        r.plan->owner_ready(reinterpret_cast<void *>(owner), r.layout.size);
    uint64_t n = made_owners[slot].fetch_add(1, std::memory_order_relaxed) + 1;
    if (n <= OWNERS_LOGGED)
        swofty::log("[cap] %s: owner #%llu at 0x%llx allocated after the plan applied (0x%x bytes, 0x%x stock), its %s zeroed",
                    r.plan->name, (unsigned long long)n, (unsigned long long)owner, r.layout.size, stock,
                    zero.to ? "capacity storage" : "extensions");
}

// A per-plan key for the step tags with its top bit set (extension_logic.hpp): not secret, only unlike game data.
uint64_t step_key(size_t slot)
{
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    uint64_t z =
        uint64_t(now.QuadPart) ^ (uint64_t(GetCurrentProcessId()) << 32) ^ (uint64_t(slot) << 56) ^ 0x9e3779b97f4a7c15ull;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return (z ^ (z >> 31)) | (uint64_t(1) << 63);
}

template <size_t N> void ready_hook(safetyhook::Context &c) { on_ready(N, c.rax); }

template <size_t... N> constexpr std::array<safetyhook::MidHookFn, sizeof...(N)> ready_hooks(std::index_sequence<N...>)
{
    return {&ready_hook<N>...};
}

constexpr auto READY_HOOKS = ready_hooks(std::make_index_sequence<MAX_PLANS>{});

std::vector<safetyhook::MidHook> &held_ready()
{
    static auto *all = new std::vector<safetyhook::MidHook>();
    return *all;
}

// The bytes every applied plan patches or hooks, with whose they are, for the cross-plan overlap check.
struct Claims {
    std::vector<cap::hooked::Extent> extents;
    std::vector<const char *> plans;
    std::vector<const char *> sites;

    void add(const char *plan, const char *site, cap::hooked::Extent e)
    {
        extents.push_back(e);
        plans.push_back(plan);
        sites.push_back(site);
    }
};

Claims &claims()
{
    static auto *all = new Claims();
    return *all;
}

// The plan whose finish runs: its accessors' and ready hook's bytes, and the hooks its finish claimed so far, which
// join the claims once the plan applied.
struct Finishing {
    const cap::Plan *plan = nullptr;
    std::vector<cap::hooked::Extent> extents;
    Claims hooks;
    cap::Layout layout;
    uint64_t *strays = nullptr;
};

Finishing &finishing()
{
    static auto *now = new Finishing();
    return *now;
}

// The other threads of the process while a plan writes.
struct Frozen {
    HANDLE threads[MAX_THREADS] = {};
    DWORD ids[MAX_THREADS] = {};
    size_t count = 0;
    bool complete = true;
};

constinit Frozen frozen;
constexpr int FREEZE_PASSES = 8;

// One instruction the plan writes: a listed accessor at its resolved site, or one a scan found (its site name is the
// scan's).
struct Pending {
    uint64_t at = 0;
    cap::Accessor accessor;
    cap::Patch patch;
    cap::hooked::Encoded encoded = {};
    cap::extstub::Stub stub = {};
    cap::hooked::Span span = {};
    uint64_t begin = 0, end = 0;
    uint64_t old = 0;
    uint8_t length = 0;
};

bool extension_stub(cap::Field f)
{
    return f == cap::Field::ext_index || f == cap::Field::ext_scaled || f == cap::Field::ext_step;
}

// A wide accessor, of an owner's mask or of a moved frame local (wide_logic.hpp).
bool widening(cap::Field f) { return f == cap::Field::wide || f == cap::Field::wide_slot; }

// A hooked accessor whose stub is built whole (extension and wide stubs), with its jump back at stub.back.
bool built_stub(cap::Field f) { return extension_stub(f) || widening(f); }

// True when the heap owner's instance global (an image global, checked readable before the freeze) holds an object. A
// plain read, so it runs with the other threads held.
bool owner_made(uint64_t instance)
{
    uint64_t existing = 0;
    std::memcpy(&existing, reinterpret_cast<const void *>(instance), 8);
    return existing != 0;
}

constexpr size_t STUB = cap::extstub::MAX_STUB;
constexpr uint8_t JUMP_ABS[6] = {0xff, 0x25, 0, 0, 0, 0};

std::vector<safetyhook::InlineHook> &held_hooks()
{
    static auto *all = new std::vector<safetyhook::InlineHook>();
    return *all;
}

const State *state_of(const cap::Plan &p)
{
    for (size_t i = 0; i < state_count; i++)
        if (states[i].plan == &p)
            return &states[i];
    return nullptr;
}

bool off(const char *name, char (&value)[16])
{
    if (!name)
        return false;
    DWORD n = GetEnvironmentVariableA(name, value, sizeof value);
    return n && n < sizeof value && (!std::strcmp(value, "0") || !std::strcmp(value, "off"));
}

bool decode_insn(uint64_t at, cap::Decoded &d)
{
    uint8_t buf[15];
    if (!swofty::mem::readable(uintptr_t(at), sizeof buf))
        return false;
    std::memcpy(buf, reinterpret_cast<const void *>(at), sizeof buf);
    ZydisDecoder z;
    ZydisDecoderInit(&z, ZYDIS_MACHINE_MODE_LONG_64, ZYDIS_STACK_WIDTH_64);
    ZydisDecodedInstruction i;
    if (!ZYAN_SUCCESS(ZydisDecoderDecodeInstruction(&z, nullptr, buf, sizeof buf, &i)))
        return false;
    d.length = i.length;
    d.disp_size = uint8_t(i.raw.disp.size / 8);
    d.disp_offset = i.raw.disp.offset;
    d.disp = i.raw.disp.value;
    d.rip_relative = (i.attributes & ZYDIS_ATTRIB_HAS_MODRM) && i.raw.modrm.mod == 0 && i.raw.modrm.rm == 5;
    d.imm_size = uint8_t(i.raw.imm[0].size / 8);
    d.imm_offset = i.raw.imm[0].offset;
    d.imm_relative = i.raw.imm[0].is_relative;
    d.imm = i.raw.imm[0].value.u;
    d.operand_width = i.operand_width;
    cap::wide::Flip f = cap::wide::flip(buf, sizeof buf);
    d.widens_in_place = f.ok;
    d.rex_offset = f.offset;
    d.rex_wide = f.rex;
    const bool modrm = (i.attributes & ZYDIS_ATTRIB_HAS_MODRM) != 0;
    const bool sib = (i.attributes & ZYDIS_ATTRIB_HAS_SIB) != 0;
    const bool indexed = sib && (i.raw.sib.index != 4 || i.raw.rex.X);
    d.base_lea =
        i.mnemonic == ZYDIS_MNEMONIC_LEA && i.operand_width == 64 && modrm && i.raw.modrm.mod != 3 && !d.rip_relative && !indexed;
    return true;
}

uint64_t image_base() { return reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr)); }

uint64_t image_end()
{
    uint64_t base = image_base();
    auto dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64 *>(base + dos->e_lfanew);
    return base + nt->OptionalHeader.SizeOfImage;
}

uint64_t allocate_near(uint64_t size)
{
    uint64_t base = image_base(), end = image_end();
    for (uint64_t at = (end + GRANULE - 1) & ~(GRANULE - 1); at + size - base < REACH; at += GRANULE) {
        MEMORY_BASIC_INFORMATION m;
        if (!VirtualQuery(reinterpret_cast<void *>(at), &m, sizeof m))
            break;
        if (m.State != MEM_FREE) {
            at = ((reinterpret_cast<uint64_t>(m.BaseAddress) + m.RegionSize + GRANULE - 1) & ~(GRANULE - 1)) - GRANULE;
            continue;
        }
        void *p = VirtualAlloc(reinterpret_cast<void *>(at), size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (p)
            return reinterpret_cast<uint64_t>(p);
    }
    return 0;
}

bool write_code(uint64_t at, uint64_t bytes, size_t n)
{
    DWORD old = 0;
    if (!VirtualProtect(reinterpret_cast<void *>(at), n, PAGE_EXECUTE_READWRITE, &old))
        return false;
    std::memcpy(reinterpret_cast<void *>(at), &bytes, n);
    DWORD ignored = 0;
    VirtualProtect(reinterpret_cast<void *>(at), n, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void *>(at), n);
    return true;
}

void thaw()
{
    for (size_t i = 0; i < frozen.count; i++) {
        ResumeThread(frozen.threads[i]);
        CloseHandle(frozen.threads[i]);
    }
    frozen.count = 0;
}

bool held(DWORD id)
{
    for (size_t i = 0; i < frozen.count; i++)
        if (frozen.ids[i] == id)
            return true;
    return false;
}

// Suspends every other thread of the process, taking a new snapshot until one shows no thread it has not held, so a
// thread started meanwhile is held too. complete is false when a thread could not be opened (other than one that
// exited) or stopped. GetThreadContext waits for each suspension to take effect.
bool freeze()
{
    frozen.count = 0;
    frozen.complete = true;
    DWORD pid = GetCurrentProcessId(), self = GetCurrentThreadId();
    for (int pass = 0; pass < FREEZE_PASSES; pass++) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snap == INVALID_HANDLE_VALUE)
            return frozen.complete = false;
        size_t before = frozen.count;
        THREADENTRY32 t{};
        t.dwSize = sizeof t;
        for (BOOL more = Thread32First(snap, &t); more; more = Thread32Next(snap, &t)) {
            if (t.th32OwnerProcessID != pid || t.th32ThreadID == self || held(t.th32ThreadID))
                continue;
            HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT, FALSE, t.th32ThreadID);
            if (!h) {
                if (GetLastError() != ERROR_INVALID_PARAMETER)
                    frozen.complete = false;
                continue;
            }
            if (frozen.count == MAX_THREADS || SuspendThread(h) == DWORD(-1)) {
                CloseHandle(h);
                frozen.complete = false;
                continue;
            }
            frozen.ids[frozen.count] = t.th32ThreadID;
            frozen.threads[frozen.count++] = h;
            CONTEXT c{};
            c.ContextFlags = CONTEXT_CONTROL;
            GetThreadContext(h, &c);
        }
        CloseHandle(snap);
        if (frozen.count == before)
            return frozen.complete;
    }
    return frozen.complete = false;
}

// Fills x.encoded (or x.stub for an extension site) and x.span for a hooked accessor, or says in x.patch.error why it
// cannot be hooked. key is the plan's step tag key.
bool check_hooked(const cap::Plan &p, const cap::Layout &l, uint64_t key, uint64_t *stray, Pending &x,
                  std::span<const uint64_t> wides, std::span<const cap::wide::Slot> slots)
{
    uint8_t buf[cap::hooked::MAX_INSN];
    if (!swofty::mem::readable(uintptr_t(x.at), sizeof buf)) {
        std::snprintf(x.patch.error, sizeof x.patch.error, "is not readable");
        return false;
    }
    std::memcpy(buf, reinterpret_cast<const void *>(x.at), sizeof buf);
    if (extension_stub(x.accessor.field)) {
        int e = cap::extension_of(p, x.accessor.field, x.accessor.old_value);
        const cap::Extension &ext = p.extensions[size_t(e)];
        switch (x.accessor.field) {
        case cap::Field::ext_index:
            x.stub = cap::extstub::index(buf, sizeof buf, ext, x.patch.to, stray);
            break;
        case cap::Field::ext_scaled:
            x.stub = cap::extstub::scaled(buf, sizeof buf, ext, x.patch.to, stray);
            break;
        default:
            x.stub = cap::extstub::step(buf, sizeof buf, ext, l.ext[size_t(e)], key);
            break;
        }
        if (!x.stub.ok) {
            std::snprintf(x.patch.error, sizeof x.patch.error, "%s", x.stub.error);
            return false;
        }
        x.encoded.original = x.stub.original;
    } else if (!widening(x.accessor.field)) {
        bool disp = x.accessor.field == cap::Field::disp8 || x.accessor.field == cap::Field::ext_count;
        x.encoded =
            disp ? cap::hooked::with_disp(buf, sizeof buf, x.patch.to) : cap::hooked::with_imm(buf, sizeof buf, x.patch.to);
        if (!x.encoded.ok) {
            std::snprintf(x.patch.error, sizeof x.patch.error, "%s", x.encoded.error);
            return false;
        }
    }
    DWORD64 base = 0;
    PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(DWORD64(x.at), &base, nullptr);
    uint64_t begin = f ? base + f->BeginAddress : 0, end = f ? base + f->EndAddress : 0;
    if (!f) {
        for (const cap::LeafSpan &leaf : p.leaves) {
            const uint64_t entry = swofty::api->resolve(leaf.entry), limit = entry + leaf.bytes.size();
            if (!entry || x.at < entry || x.at + x.length > limit)
                continue;
            if (!swofty::mem::readable(uintptr_t(entry), leaf.bytes.size()) ||
                std::memcmp(reinterpret_cast<const void *>(entry), leaf.bytes.data(), leaf.bytes.size()) != 0) {
                std::snprintf(x.patch.error, sizeof x.patch.error, "does not match the declared leaf body");
                return false;
            }
            begin = entry;
            end = limit;
            break;
        }
        if (!begin) {
            std::snprintf(x.patch.error, sizeof x.patch.error, "is in no .pdata function or declared leaf body");
            return false;
        }
    }
    if (!swofty::mem::readable(uintptr_t(begin), size_t(end - begin))) {
        std::snprintf(x.patch.error, sizeof x.patch.error, "its function is not readable");
        return false;
    }
    x.begin = begin;
    x.end = end;
    x.span = cap::hooked::span(reinterpret_cast<const uint8_t *>(begin), begin, end, x.at, cap::hooked::JUMP,
                               widening(x.accessor.field));
    if (!x.span.ok) {
        std::snprintf(x.patch.error, sizeof x.patch.error, "%s", x.span.error);
        return false;
    }
    std::string inside = runtime::loader::bindings().resolved_inside(uintptr_t(x.at + 1), uintptr_t(x.at + x.span.length));
    if (!inside.empty()) {
        std::snprintf(x.patch.error, sizeof x.patch.error, "its span holds the binding %s", inside.c_str());
        return false;
    }
    if (widening(x.accessor.field)) {
        size_t avail = std::min<size_t>(cap::wide::run_bytes(x.span.length), size_t(end - x.at));
        if (!swofty::mem::readable(uintptr_t(x.at), avail)) {
            std::snprintf(x.patch.error, sizeof x.patch.error, "its span is not readable");
            return false;
        }
        x.stub = cap::wide::run(reinterpret_cast<const uint8_t *>(x.at), avail, x.at, x.span.length, wides, slots);
        if (!x.stub.ok) {
            std::snprintf(x.patch.error, sizeof x.patch.error, "%s", x.stub.error);
            return false;
        }
        x.encoded.original = x.stub.original;
        if (x.stub.original > x.span.length) {
            const uint64_t past = x.at + x.span.length, run_end = x.at + x.stub.original;
            if (cap::hooked::lands(reinterpret_cast<const uint8_t *>(begin), begin, end, past, run_end)) {
                std::snprintf(x.patch.error, sizeof x.patch.error, "a branch of its function lands in its run past the span");
                return false;
            }
            std::string held = runtime::loader::bindings().resolved_inside(uintptr_t(past), uintptr_t(run_end));
            if (!held.empty()) {
                std::snprintf(x.patch.error, sizeof x.patch.error, "its run past the span holds the binding %s", held.c_str());
                return false;
            }
        }
    }
    return true;
}

// The bytes a hooked accessor takes from the game: its span, or its wide run when that goes on past the span.
uint32_t hooked_extent(const Pending &x)
{
    return std::max<uint32_t>(x.span.length, widening(x.accessor.field) ? x.encoded.original : 0u);
}

// True when the instruction ending at `at` is a call.
bool call_before(uint64_t at)
{
    for (uint64_t k = 2; k <= 7; k++) {
        uint8_t buf[cap::hooked::MAX_INSN] = {};
        if (!swofty::mem::readable(uintptr_t(at - k), size_t(k)))
            continue;
        std::memcpy(buf, reinterpret_cast<const void *>(at - k), size_t(k));
        ZydisDecodedInstruction i;
        ZydisDecodedOperand ops[ZYDIS_MAX_OPERAND_COUNT];
        if (cap::hooked::decode(buf, size_t(k), i, ops) && i.length == k && i.mnemonic == ZYDIS_MNEMONIC_CALL)
            return true;
    }
    return false;
}

uint64_t function_of(uint64_t at)
{
    DWORD64 base = 0;
    PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(DWORD64(at), &base, nullptr);
    return f ? base + f->BeginAddress : 0;
}

uint64_t handoff_return(const cap::ReadyHandoff &witness, uint64_t anchor)
{
    // The checked owner is allocated through the native allocator virtual slot +0x18.
    constexpr uint8_t allocation[] = {0xff, 0x50, 0x18};
    constexpr uint8_t near_call = 0xe8;
    const bool inline_owner = !witness.constructor;
    if (!anchor || !witness.allocator_call || anchor > UINT64_MAX - witness.allocator_call - sizeof(allocation) ||
        (!inline_owner && (witness.constructor_call <= witness.allocator_call + sizeof(allocation) ||
                           anchor > UINT64_MAX - witness.constructor_call - 5)))
        return 0;
    const uint64_t alloc_at = anchor + witness.allocator_call;
    const uint64_t function = function_of(anchor);
    if (!function || function_of(alloc_at) != function || !swofty::mem::readable(uintptr_t(alloc_at), sizeof(allocation)) ||
        std::memcmp(reinterpret_cast<const void *>(alloc_at), allocation, sizeof(allocation)))
        return 0;
    if (inline_owner)
        return alloc_at + sizeof(allocation);
    const uint64_t ctor_at = anchor + witness.constructor_call;
    if (function_of(ctor_at) != function || !swofty::mem::readable(uintptr_t(ctor_at), 5) ||
        *reinterpret_cast<const uint8_t *>(ctor_at) != near_call)
        return 0;
    int32_t relative;
    std::memcpy(&relative, reinterpret_cast<const void *>(ctor_at + 1), sizeof(relative));
    const uint64_t constructor = swofty::api->resolve(witness.constructor);
    if (!constructor || ctor_at + 5 + int64_t(relative) != constructor)
        return 0;
    return alloc_at + sizeof(allocation);
}

// Why a plan's ready site at `at` is refused (item 11 amendment 5): it must follow a call, in the function of the
// owner's size site (the imm row that takes the grown size). Null when it is fine.
const char *ready_site(const cap::Plan &p, const std::vector<Pending> &pending, uint64_t at)
{
    uint64_t size_at = 0;
    for (const Pending &x : pending)
        if ((x.accessor.field == cap::Field::imm || x.accessor.field == cap::Field::imm_wide) &&
            x.accessor.old_value == int64_t(p.owner.size) && x.accessor.value == cap::DERIVE)
            size_at = x.at;
    if (!size_at)
        return "a ready hook needs its owner's size site among the accessors";
    if (!function_of(at) || function_of(at) != function_of(size_at))
        return "is not in the function of the owner's size site";
    if (!call_before(at))
        return "does not follow a call";
    return nullptr;
}

// Creates x's inline hook disabled and fills its stub: the re-encoded instruction (or the extension stub), then a jump
// into the trampoline past its copy of the site's instruction, or, for a wide run that takes every byte the hook
// writes, to the game's bytes past the run (the trampoline then never runs, so a jump it relocated does not matter).
// Null on success, else why.
const char *create_hooked(const Pending &x, uint8_t *stub, std::vector<safetyhook::InlineHook> &out)
{
    auto made = safetyhook::InlineHook::create(reinterpret_cast<void *>(x.at), stub, safetyhook::InlineHook::StartDisabled);
    if (!made)
        return "the inline hook could not be created";
    const uint8_t *tramp = made->trampoline().data();
    const auto &orig = made->original_bytes();
    const bool past = widening(x.accessor.field) && x.encoded.original >= orig.size();
    if (!tramp || (!past && (orig.size() < x.encoded.original || std::memcmp(tramp, orig.data(), x.encoded.original) != 0)))
        return "the trampoline does not start with the site's instruction";
    uint64_t back = past ? x.at + x.encoded.original : reinterpret_cast<uint64_t>(tramp) + x.encoded.original;
    if (built_stub(x.accessor.field)) {
        std::memcpy(stub, x.stub.bytes, x.stub.length);
        std::memcpy(stub + x.stub.back, &back, sizeof back);
    } else {
        std::memcpy(stub, x.encoded.bytes, x.encoded.length);
        std::memcpy(stub + x.encoded.length, JUMP_ABS, sizeof JUMP_ABS);
        std::memcpy(stub + x.encoded.length + sizeof JUMP_ABS, &back, sizeof back);
    }
    out.push_back(std::move(*made));
    return nullptr;
}

// A function-scoped accessor's instruction on the running build (lanes/COMMON.md "Shared mechanisms" item 7).
cap::FnResolved fn_site(const cap::FnSite &f, runtime::build_proof::Build running)
{
    uint64_t function = cap::is_image(f) ? image_base() : swofty::api->resolve(f.function);
    const cap::FnAt *row = cap::fn_at(f, running);
    const uint8_t *code = nullptr;
    size_t available = 0;
    if (function && row && swofty::mem::readable(uintptr_t(function + row->offset), cap::MAX_INSTRUCTION)) {
        code = reinterpret_cast<const uint8_t *>(function + row->offset);
        available = cap::MAX_INSTRUCTION;
    }
    return cap::fn_resolve(f, running, function, code, available);
}

// Takes each hooked accessor's extent from the bytes its hook overwrites, which pass the span when no trampoline was in
// reach and the hook writes an absolute jump. A span that grew is checked again at its new length, and then the plan
// against itself, its ready hook and the claims. Null when the plan still holds, else why (in `buffer`) and the site.
const char *measure(std::vector<Pending> &pending, const std::vector<safetyhook::InlineHook> &made,
                    std::vector<cap::hooked::Extent> &extents, cap::hooked::Extent ready_bytes, char *buffer, const char *&site)
{
    bool grew = false;
    for (size_t i = 0, k = 0; i < pending.size(); i++) {
        Pending &x = pending[i];
        if (!x.patch.hooked)
            continue;
        size_t wrote = made[k++].original_bytes().size();
        if (wrote <= x.span.length)
            continue;
        site = x.accessor.site;
        cap::hooked::Span longer = cap::hooked::span(reinterpret_cast<const uint8_t *>(x.begin), x.begin, x.end, x.at, wrote);
        if (!longer.ok) {
            std::snprintf(buffer, cap::ERROR_SIZE, "its hook writes %zu bytes (no trampoline in reach), and %s", wrote,
                          longer.error);
            return buffer;
        }
        std::string inside = runtime::loader::bindings().resolved_inside(uintptr_t(x.at + 1), uintptr_t(x.at + longer.length));
        if (!inside.empty()) {
            std::snprintf(buffer, cap::ERROR_SIZE,
                          "its hook writes %zu bytes (no trampoline in reach), and they hold the binding %s", wrote,
                          inside.c_str());
            return buffer;
        }
        x.span = longer;
        extents[i].span = hooked_extent(x);
        grew = true;
    }
    if (!grew)
        return nullptr;
    size_t a = 0, b = 0;
    if (cap::hooked::clash(extents, a, b)) {
        site = pending[a].accessor.site;
        std::snprintf(buffer, cap::ERROR_SIZE, "its hooked span holds the accessor %s", pending[b].accessor.site);
        return buffer;
    }
    if (ready_bytes.length && cap::hooked::overlap(std::span(&ready_bytes, 1), extents, a, b)) {
        site = pending[b].accessor.site;
        return "its bytes hold the plan's ready hook";
    }
    if (cap::hooked::overlap(extents, claims().extents, a, b)) {
        site = pending[a].accessor.site;
        std::snprintf(buffer, cap::ERROR_SIZE, "its bytes are patched by %s's accessor %s already", claims().plans[b],
                      claims().sites[b]);
        return buffer;
    }
    return nullptr;
}

bool refuse(const cap::Plan &p, const char *site, const char *why)
{
    swofty::log("[cap] %s: not applied: %s%s%s", p.name, site ? site : "", site ? ": " : "", why);
    return false;
}

bool apply(const cap::Plan &p)
{
    char value[16] = {};
    if (off(p.env, value)) {
        swofty::log("[cap] %s: off (%s=%s)", p.name, p.env, value);
        return false;
    }
    if (state_count == MAX_PLANS)
        return refuse(p, nullptr, "more plans than the core keeps");
    if (p.prepare && !p.prepare())
        return refuse(p, nullptr, "its prepare step refused it");
    cap::Layout l = cap::layout(p);
    if (!l.ok)
        return refuse(p, nullptr, l.error);
    bool image = p.owner.kind == cap::OwnerKind::image;
    uint64_t owner = 0, instance = 0;
    if (image) {
        owner = swofty::api->resolve(p.owner.binding);
        if (!owner)
            return refuse(p, p.owner.binding, "does not resolve");
    } else if (p.owner.instance) {
        instance = swofty::api->resolve(p.owner.instance);
        if (!instance)
            return refuse(p, p.owner.instance, "does not resolve");
        if (!swofty::mem::readable(uintptr_t(instance), 8))
            return refuse(p, p.owner.instance, "is not readable");
        if (owner_made(instance))
            return refuse(p, p.owner.instance, "the owner exists already, so a larger allocation comes too late");
    }
    std::vector<Pending> pending;
    pending.reserve(p.accessors.size());
    cap::Where w{0, image_base(), owner, 0};
    runtime::build_proof::Build running = runtime::running_build();
    for (const cap::Accessor &a : p.accessors) {
        uint8_t expected = 0;
        if (a.fn.function) {
            cap::FnResolved r = fn_site(a.fn, running);
            if (r.error)
                return refuse(p, a.site, r.error);
            w.site = r.at;
            expected = r.length;
        } else {
            w.site = swofty::api->resolve(a.site);
            if (!w.site)
                return refuse(p, a.site, "does not resolve");
        }
        cap::Decoded d;
        if (!decode_insn(w.site, d))
            return refuse(p, a.site, "does not decode");
        if (expected && d.length != expected)
            return refuse(p, a.site, "its bytes are not one whole instruction");
        pending.push_back({w.site, a, {}});
        pending.back().length = d.length;
    }
    if (!p.scans.empty()) {
        const char *why = nullptr;
        const std::vector<cap::ScanHit> *hits = cap::scan_hits(p, &why);
        if (!hits)
            return refuse(p, nullptr, why);
        for (const cap::ScanHit &h : *hits) {
            cap::Decoded d;
            if (!decode_insn(h.at, d))
                return refuse(p, cap::scan_site(p, h.scan), "a hit does not decode");
            pending.push_back({h.at, {cap::scan_site(p, h.scan), cap::Field::rip, p.scans[h.scan].offset}, {}});
            pending.back().length = d.length;
        }
    }
    // An image owner's block keeps the owner's alignment mod 16, so each move keeps the alignment it has in the image.
    uint64_t base = 0, block = 0;
    if (image && !p.moves.empty()) {
        base = allocate_near(l.size + 16);
        if (!base)
            return refuse(p, nullptr, "no free block within rip-relative reach of the image");
        block = base + (owner & 15);
    }
    w.block = block;
    uint64_t key = p.extensions.empty() ? 0 : step_key(state_count);
    strays[state_count] = 0;
    strays_logged[state_count].store(false);
    std::vector<uint64_t> wides;
    std::vector<cap::wide::Slot> slots;
    for (const Pending &x : pending) {
        if (widening(x.accessor.field))
            wides.push_back(x.at);
        if (x.accessor.field == cap::Field::wide_slot)
            slots.push_back({x.at, int32_t(x.accessor.old_value), int32_t(x.accessor.value)});
    }
    for (Pending &x : pending) {
        cap::Decoded d;
        decode_insn(x.at, d);
        w.site = x.at;
        x.patch = cap::patch(p, l, x.accessor, d, w);
        if (x.patch.ok && x.patch.hooked && !widening(x.accessor.field) &&
            !check_hooked(p, l, key, &strays[state_count], x, wides, slots))
            x.patch.ok = false;
        if (!x.patch.ok) {
            if (base)
                VirtualFree(reinterpret_cast<void *>(base), 0, MEM_RELEASE);
            return refuse(p, x.accessor.site, x.patch.error);
        }
    }
    // A hooked wide accessor's stub widens every wide accessor its jump covers, so those leave the list: lowest site
    // first, each hook taking the ones after it in its span.
    std::vector<size_t> order;
    for (size_t i = 0; i < pending.size(); i++)
        if (widening(pending[i].accessor.field))
            order.push_back(i);
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return pending[a].at < pending[b].at; });
    std::vector<bool> absorbed(pending.size(), false);
    size_t runs = 0, in_runs = 0;
    for (size_t k = 0; k < order.size(); k++) {
        Pending &x = pending[order[k]];
        if (absorbed[order[k]] || !x.patch.hooked)
            continue;
        if (!check_hooked(p, l, key, &strays[state_count], x, wides, slots)) {
            if (base)
                VirtualFree(reinterpret_cast<void *>(base), 0, MEM_RELEASE);
            return refuse(p, x.accessor.site, x.patch.error);
        }
        runs++;
        for (size_t j = k + 1; j < order.size() && pending[order[j]].at < x.at + x.encoded.original; j++) {
            absorbed[order[j]] = true;
            in_runs++;
        }
    }
    if (in_runs) {
        std::vector<Pending> kept;
        kept.reserve(pending.size() - in_runs);
        for (size_t i = 0; i < pending.size(); i++)
            if (!absorbed[i])
                kept.push_back(std::move(pending[i]));
        pending = std::move(kept);
    }
    size_t hooked = 0;
    std::vector<cap::hooked::Extent> extents(pending.size());
    for (size_t i = 0; i < pending.size(); i++) {
        hooked += pending[i].patch.hooked ? 1 : 0;
        extents[i] = {pending[i].at, pending[i].length, pending[i].patch.hooked ? hooked_extent(pending[i]) : 0u};
    }
    size_t clash_hooked = 0, clash_other = 0;
    if (cap::hooked::clash(extents, clash_hooked, clash_other)) {
        if (base)
            VirtualFree(reinterpret_cast<void *>(base), 0, MEM_RELEASE);
        char why[cap::ERROR_SIZE];
        std::snprintf(why, sizeof why, "its hooked span holds the accessor %s", pending[clash_other].accessor.site);
        return refuse(p, pending[clash_hooked].accessor.site, why);
    }
    size_t mine = 0, theirs = 0;
    if (cap::hooked::overlap(extents, claims().extents, mine, theirs)) {
        if (base)
            VirtualFree(reinterpret_cast<void *>(base), 0, MEM_RELEASE);
        char why[cap::ERROR_SIZE];
        std::snprintf(why, sizeof why, "its bytes are patched by %s's accessor %s already", claims().plans[theirs],
                      claims().sites[theirs]);
        return refuse(p, pending[mine].accessor.site, why);
    }
    cap::hooked::Extent ready_bytes = {};
    size_t slot = state_count;
    std::optional<safetyhook::MidHook> ready;
    if (cap::needs_ready(p)) {
        uint64_t at = p.ready ? swofty::api->resolve(p.ready) : 0;
        const char *why = !p.ready ? "the plan needs a ready site" : !at ? "does not resolve" : nullptr;
        if (!why && p.ready_handoff.allocator_call) {
            at = handoff_return(p.ready_handoff, at);
            if (!at)
                why = p.ready_handoff.constructor ? "allocator and constructor handoff does not match the running build"
                                                  : "allocator handoff does not match the running build";
        }
        if (!why)
            why = ready_site(p, pending, at);
        if (!why) {
            Ready &r = readies[slot];
            r.plan = nullptr;
            r.layout = l;
            r.key = key;
            auto hook =
                safetyhook::MidHook::create(reinterpret_cast<void *>(at), READY_HOOKS[slot], safetyhook::MidHook::StartDisabled);
            if (hook)
                ready.emplace(std::move(*hook));
            else
                why = "its mid hook could not be created";
            uint64_t covered = ready ? ready->original_bytes().size() : 0;
            for (size_t i = 0; ready && i < pending.size() && !why; i++) {
                uint64_t from = pending[i].at, to = from + std::max<uint64_t>(pending[i].length, pending[i].span.length);
                if (from < at + covered && at < to)
                    why = "its mid hook's bytes hold an accessor of the plan";
            }
            ready_bytes = {at, uint32_t(covered), 0};
            if (ready && !why && cap::hooked::overlap(std::span(&ready_bytes, 1), claims().extents, mine, theirs))
                why = "its mid hook's bytes are patched by another plan already";
            if (why && ready) {
                held_ready().push_back(std::move(*ready));
                ready.reset();
            }
        }
        if (why) {
            if (base)
                VirtualFree(reinterpret_cast<void *>(base), 0, MEM_RELEASE);
            return refuse(p, p.ready, why);
        }
        readies[slot].plan = &p;
    }
    auto drop_ready = [&] {
        readies[slot].plan = nullptr;
        if (ready) {
            (void)ready->disable();
            held_ready().push_back(std::move(*ready));
            ready.reset();
        }
    };
    uint8_t *stubs = nullptr;
    std::vector<safetyhook::InlineHook> made;
    if (hooked) {
        stubs = static_cast<uint8_t *>(VirtualAlloc(nullptr, hooked * STUB, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        const char *why = stubs ? nullptr : "no memory for the hooked accessors' stubs";
        const char *site = nullptr;
        if (stubs) {
            std::memset(stubs, 0xcc, hooked * STUB);
            made.reserve(hooked);
            for (const Pending &x : pending) {
                if (!x.patch.hooked)
                    continue;
                if ((why = create_hooked(x, stubs + made.size() * STUB, made))) {
                    site = x.accessor.site;
                    break;
                }
            }
        }
        char measured[cap::ERROR_SIZE] = {};
        if (!why)
            why = measure(pending, made, extents, ready_bytes, measured, site);
        DWORD old = 0;
        if (!why && !VirtualProtect(stubs, hooked * STUB, PAGE_EXECUTE_READ, &old))
            why = "the stubs could not be made executable";
        if (why) {
            made.clear();
            drop_ready();
            if (stubs)
                VirtualFree(stubs, 0, MEM_RELEASE);
            if (base)
                VirtualFree(reinterpret_cast<void *>(base), 0, MEM_RELEASE);
            return refuse(p, site, why);
        }
        FlushInstructionCache(GetCurrentProcess(), stubs, hooked * STUB);
    }
    std::unique_ptr<bool[]> kinds(new bool[pending.size()]);
    std::vector<size_t> hook_of(pending.size(), 0);
    for (size_t i = 0, k = 0; i < pending.size(); i++) {
        kinds[i] = pending[i].patch.hooked;
        hook_of[i] = kinds[i] ? k++ : 0;
    }
    size_t threads = 0;
    struct Ops {
        std::vector<Pending> &pending;
        std::vector<safetyhook::InlineHook> &made;
        const std::vector<size_t> &hook_of;
        const cap::Plan &p;
        const cap::Layout &l;
        uint64_t owner, block, instance;
        bool image;
        size_t &threads;
        std::optional<safetyhook::MidHook> &ready;
        bool first = true;
        const char *why = nullptr;
        bool freeze()
        {
            if (!::freeze())
                return false;
            threads = frozen.count;
            if (!first)
                return true;
            first = false;
            if (instance && owner_made(instance)) {
                why = "the owner was made while the plan was checked, so a larger allocation comes too late";
                return false;
            }
            if (image)
                for (size_t i = 0; i < p.moves.size(); i++)
                    std::memcpy(reinterpret_cast<void *>(block + l.offset[i]),
                                reinterpret_cast<const void *>(owner + p.moves[i].from), p.moves[i].to - p.moves[i].from);
            return true;
        }
        void thaw() { ::thaw(); }
        bool write(size_t i)
        {
            Pending &x = pending[i];
            std::memcpy(&x.old, reinterpret_cast<const void *>(x.at + x.patch.offset), x.patch.size);
            return write_code(x.at + x.patch.offset, x.patch.bytes, x.patch.size);
        }
        bool restore(size_t i)
        {
            const Pending &x = pending[i];
            return write_code(x.at + x.patch.offset, x.old, x.patch.size);
        }
        bool enable(size_t i) { return bool(made[hook_of[i]].enable()); }
        void disable(size_t i) { (void)made[hook_of[i]].disable(); }
        bool finish()
        {
            if (ready && !ready->enable()) {
                why = "its ready hook could not be enabled";
                return false;
            }
            if (!p.finish || p.finish(owner, block))
                return true;
            if (ready)
                (void)ready->disable();
            return false;
        }
    } ops{pending, made, hook_of, p, l, owner, block, instance, image, threads, ready};
    finishing().plan = &p;
    finishing().extents = extents;
    finishing().layout = l;
    finishing().strays = &strays[slot];
    if (ready_bytes.length)
        finishing().extents.push_back(ready_bytes);
    cap::Committed done = cap::commit(ops, std::span<const bool>(kinds.get(), pending.size()));
    Finishing finished = std::move(finishing());
    finishing() = {};
    // Every byte the plan patched or hooked, kept from later plans. A plan left half patched claims them too, since
    // some of them still hold its writes.
    auto claim = [&] {
        for (size_t i = 0; i < pending.size(); i++)
            claims().add(p.name, pending[i].accessor.site, extents[i]);
        if (ready_bytes.length)
            claims().add(p.name, p.ready, ready_bytes);
        for (size_t i = 0; i < finished.hooks.extents.size(); i++)
            claims().add(p.name, finished.hooks.sites[i], finished.hooks.extents[i]);
    };
    if (!done)
        drop_ready();
    if (!done) {
        using Stage = cap::Committed::Stage;
        bool at_site = done.stage == Stage::write || done.stage == Stage::enable;
        const char *site = at_site ? pending[done.at].accessor.site : nullptr;
        if (done.stage == Stage::finish) {
            // The plan ran live before its finish step failed, so the hooks, the stubs and the block are kept.
            for (auto &h : made)
                held_hooks().push_back(std::move(h));
            made.clear();
            if (!done.restored) {
                swofty::log("[cap] %s: what keeps the old owner current did not install, and an undo failed; the game is "
                            "half patched",
                            p.name);
                claim();
                return false;
            }
            return refuse(p, nullptr, ops.why ? ops.why : "what keeps the old owner current did not install; every write undone");
        }
        if (done.stage == Stage::enable) {
            // Hooks ran live before the failure: a thread can still be in a trampoline, a stub or the block, so the
            // disabled hooks are held and the stubs and the block are kept.
            for (auto &h : made)
                held_hooks().push_back(std::move(h));
            made.clear();
            unsigned long long at = pending[done.at].at;
            if (!done.restored) {
                swofty::log("[cap] %s: %s at 0x%llx: its inline hook could not be enabled, and an undo failed; the game is "
                            "half patched",
                            p.name, site, at);
                claim();
                return false;
            }
            return refuse(p, site, "its inline hook could not be enabled; every write undone");
        }
        if (!done.restored) {
            unsigned long long at = pending[done.at].at;
            swofty::log("[cap] %s: %s at 0x%llx: could not be written, and an undo failed; the game is half patched", p.name,
                        site, at);
            claim();
            return false;
        }
        made.clear();
        if (stubs)
            VirtualFree(stubs, 0, MEM_RELEASE);
        if (base)
            VirtualFree(reinterpret_cast<void *>(base), 0, MEM_RELEASE);
        if (done.stage == Stage::freeze)
            return refuse(p, nullptr, ops.why ? ops.why : "a game thread could not be suspended");
        return refuse(p, site, "could not be written; every write before it undone");
    }
    size_t written = pending.size();
    for (auto &h : made)
        held_hooks().push_back(std::move(h));
    if (ready) {
        held_ready().push_back(std::move(*ready));
        ready.reset();
    }
    size_t counts[size_t(cap::Field::ext_end) + 1] = {}, extension = 0;
    for (size_t i = 0, logged = 0; i < pending.size(); i++) {
        const cap::Patch &x = pending[i].patch;
        counts[size_t(pending[i].accessor.field)]++;
        extension += pending[i].accessor.field >= cap::Field::ext_count ? 1 : 0;
        if (logged < LOGGED_PATCHES || x.hooked) {
            logged++;
            unsigned long long at = pending[i].at, from = x.from, to = x.to;
            if (x.hooked)
                swofty::log("[cap] %s: %s at 0x%llx: 0x%llx -> 0x%llx (hooked, %u bytes)", p.name, pending[i].accessor.site, at,
                            from, to, unsigned(pending[i].span.length));
            else
                swofty::log("[cap] %s: %s at 0x%llx: 0x%llx -> 0x%llx", p.name, pending[i].accessor.site, at, from, to);
        }
    }
    states[state_count++] = {&p, l, block};
    claim();
    if (cap::code_only(p)) {
        size_t wide = counts[size_t(cap::Field::wide)] + counts[size_t(cap::Field::wide_slot)];
        swofty::log("[cap] %s: applied: code only, %zu accessors (%zu wide: %zu in place, %zu hooked runs widening %zu more, "
                    "%zu moved frame locals; %zu imm, %zu disp), %zu threads held",
                    p.name, written, wide, wide - runs, runs, in_runs, slots.size(), counts[size_t(cap::Field::imm)],
                    counts[size_t(cap::Field::disp)], threads);
        return true;
    }
    unsigned long long where = block;
    const char *what = image ? "block" : "owner";
    uint32_t was = image ? 0 : p.owner.size;
    swofty::log("[cap] %s: applied: %s 0x%x -> 0x%x bytes at 0x%llx, %zu accessors (%zu disp, %zu rip, %zu imm, %zu extension, "
                "%zu hooked), %zu threads held",
                p.name, what, was, l.size, where, written, counts[0], counts[2], counts[3], extension, hooked, threads);
    for (size_t i = 0; i < p.extensions.size(); i++) {
        const cap::Extension &x = p.extensions[i];
        swofty::log("[cap] %s: extension %s: ids %u to %u at +0x%x (gap 0x%llx)%s%s%s%s%s", p.name, x.name, x.cap,
                    cap::VEHICLES - 1, l.ext[i].start, (unsigned long long)l.ext[i].gap,
                    cap::has_count(x) ? ", total in its header" : "", l.ext[i].tag ? ", step tag" : "", x.note ? " (" : "",
                    x.note ? x.note : "", x.note ? ")" : "");
    }
    return true;
}

#include "core/capacity/exact_attach.inc"
#include "core/capacity/placement_attach.inc"
#include "core/capacity/overtake_stats_attach.inc"
#include "core/capacity/ers_use_clamp_attach.inc"
#include "core/capacity/ruleset_entries_attach.inc"
#include "core/capacity/session_bounds_attach.inc"
#include "core/capacity/steering_wheel_clamp_attach.inc"
#include "core/capacity/ghost_lists_attach.inc"
#include "core/capacity/ghost_list_clamp_attach.inc"
#include "core/capacity/failure_weights_attach.inc"
#include "core/capacity/grid_order_attach.inc"
#include "core/capacity/team_list_attach.inc"
#include "core/capacity/yellow_list_attach.inc"
#include "core/capacity/yellow_reasons_attach.inc"
#include "core/capacity/marshal_zone_clamp_attach.inc"
#include "core/capacity/broadcast_rundown_clamp_attach.inc"
#include "core/capacity/misconduct_pairs_clamp_attach.inc"
#include "core/capacity/pit_entering_clamp_attach.inc"
#include "core/capacity/pit_follow_clamp_attach.inc"
#include "core/capacity/car_physics_slot_clamp_attach.inc"
#include "core/capacity/session_flag_slots_clamp_attach.inc"
#include "core/capacity/param_studio_slots_attach.inc"
#include "core/capacity/param_studio_slot_clamp_attach.inc"
#include "core/capacity/track_info_cars_clamp_attach.inc"
#include "core/capacity/track_surface_cars_clamp_attach.inc"
#include "core/capacity/skidmark_records_clamp_attach.inc"
#include "core/capacity/tyre_damage_nodes_guard_attach.inc"
#include "core/capacity/particle_cars_clamp_attach.inc"
#include "core/capacity/smallblock_fallback_attach.inc"
#include "core/capacity/car_distance_buffer_attach.inc"
#include "core/capacity/audio_car_distances_attach.inc"
#include "core/capacity/difficulty_car_table_attach.inc"
#include "core/capacity/strategy_replay_bound_attach.inc"
#include "core/capacity/replay_chunks_attach.inc"
#include "core/capacity/result_rows_attach.inc"
#include "core/capacity/minimap_markers_attach.inc"
#include "core/capacity/broadcast_rundown_cards_attach.inc"
#include "core/capacity/auto_reset_clamp_attach.inc"
#include "core/capacity/renderer_car_slots_attach.inc"
#include "core/capacity/virtual_entrant_pit_attach.inc"
#include "core/capacity/netresult_bound_attach.inc"
#include "core/capacity/garage_crew_slots_clamp_attach.inc"
#include "core/capacity/standing_grid_setup_attach.inc"
#include "core/capacity/rule_black_flag_masks_attach.inc"
#include "core/capacity/helper_property_masks_attach.inc"
#include "core/capacity/telemetry_classification_clamp_attach.inc"

void apply_all()
{
    char value[16] = {};
    if (off("SWOFTY_CAPACITY", value)) {
        swofty::log("[cap] relocations off (SWOFTY_CAPACITY=%s)", value);
        return;
    }
    std::span<const cap::Plan *const> list = cap::plans();
    std::unique_ptr<bool[]> ok(new bool[list.size()]());
    // The plans that can still apply: listed, not off, and their `after` (if any) one of these.
    std::unique_ptr<bool[]> viable(new bool[list.size()]());
    for (size_t i = 0; i < list.size(); i++) {
        char unused[16] = {};
        viable[i] = list[i] && !off(list[i]->env, unused) &&
                    cap::after_state(list, i, std::span<const bool>(viable.get(), i)) == cap::After::ok;
    }
    cap::run_scans(list, std::span<const bool>(viable.get(), list.size()));
    size_t done = 0;
    for (size_t i = 0; i < list.size(); i++) {
        if (!list[i])
            continue;
        cap::After after = cap::after_state(list, i, std::span<const bool>(ok.get(), i));
        if (after != cap::After::ok) {
            char why[cap::ERROR_SIZE];
            const char *state = after == cap::After::not_listed ? "is not listed before it" : "was not applied";
            std::snprintf(why, sizeof why, "after %s, which %s", list[i]->after, state);
            refuse(*list[i], nullptr, why);
            continue;
        }
        ok[i] = apply(*list[i]);
        done += ok[i];
    }
    placement_attach::install();
    overtake_stats_attach::install();
    ers_use_clamp_attach::install();
    ruleset_entries_attach::install();
    session_bounds_attach::install();
    steering_wheel_clamp_attach::install();
    ghost_lists_attach::install();
    ghost_list_clamp_attach::install();
    failure_weights_attach::install();
    grid_order_attach::install();
    team_list_attach::install();
    yellow_list_attach::install();
    yellow_reasons_attach::install();
    marshal_zone_clamp_attach::install();
    broadcast_rundown_clamp_attach::install();
    misconduct_pairs_clamp_attach::install();
    pit_entering_clamp_attach::install();
    pit_follow_clamp_attach::install();
    car_physics_slot_clamp_attach::install();
    session_flag_slots_clamp_attach::install();
    param_studio_slots_attach::install();
    param_studio_slot_clamp_attach::install();
    track_info_cars_clamp_attach::install();
    track_surface_cars_clamp_attach::install();
    skidmark_records_clamp_attach::install();
    tyre_damage_nodes_guard_attach::install();
    particle_cars_clamp_attach::install();
    smallblock_fallback_attach::install();
    car_distance_buffer_attach::install();
    audio_car_distances_attach::install();
    difficulty_car_table_attach::install();
    strategy_replay_bound_attach::install();
    replay_chunks_attach::install();
    result_rows_attach::install();
    minimap_markers_attach::install();
    broadcast_rundown_cards_attach::install();
    auto_reset_clamp_attach::install();
    renderer_car_slots_attach::install();
    virtual_entrant_pit_attach::install();
    netresult_bound_attach::install();
    garage_crew_slots_clamp_attach::install();
    standing_grid_setup_attach::install();
    rule_black_flag_masks_attach::install();
    helper_property_masks_attach::install();
    telemetry_classification_clamp_attach::install();
    swofty::log("[cap] vehicle capacity %u: %zu of %zu relocation plans applied", cap::VEHICLES, done, list.size());
}

}

namespace swofty_core::capacity {

void placement_close_registration() { placement_attach::registration_open.store(0, std::memory_order_release); }

bool placement_requested() { return placement_attach::permitted(); }

bool placement_grown(uintptr_t placement)
{
    return placement != 0 && placement_attach::attached.load(std::memory_order_acquire) &&
           placement == placement_attach::owner() && swofty::mem::readable(placement, placement::EXPANDED_SIZE);
}

const char *placement_admit(std::string_view mode, std::string_view list, std::string_view track, size_t entrants,
                            bool formation_disabled)
{
    using namespace placement_attach;
    if (!attached.load(std::memory_order_acquire))
        return "the exact Steam placement transaction is unavailable";
    gp::FixtureScope scope{mode, entrants, true, formation_disabled, true};
    if (!gp::fixture_scope(scope))
        return "a grid past 32 cars requires a single-player Grand Prix of 33 to 64 entrants with Formation Lap off";
    constexpr const char *required[] = {"vehicle table", "vehicle system", "vehicle helper prototype",
                                        "pit crew",      "pit system",     "pit manager"};
    for (const char *need : required) {
        auto live = std::span(states, state_count);
        if (std::none_of(live.begin(), live.end(), [&](const State &s) { return !std::strcmp(s.plan->name, need); })) {
            swofty::log("[cap] GT3 placement admission refused: plan %s is unavailable", need);
            return "the native vehicle and pit capacity prerequisites have not all applied";
        }
    }
    if (!overtake_stats_attach::live.load(std::memory_order_acquire))
        return "the offline overtake bounds guard has not applied";
    const uintptr_t placement = owner();
    if (!swofty::mem::readable(placement, gp::EXPANDED_SIZE))
        return "the enlarged placement owner is unavailable";
    std::lock_guard<std::mutex> lock(scope_lock);
    const auto entries = requests(placement);
    if (std::any_of(entries.begin(), entries.end(), [](uintptr_t p) { return p != 0; }))
        return "an earlier placement world still holds high-slot requests";
    admitted = gp::FixtureSession::admit(scope, placement, ++generation);
    registration_open.store(1, std::memory_order_release);
    swofty::log("[cap] GT3 placement admitted: %zu racers of %.*s at %.*s in world generation %llu", entrants, int(list.size()),
                list.data(), int(track.size()), track.data(), (unsigned long long)generation);
    return nullptr;
}

bool applied(const Plan &p) { return state_of(p) != nullptr; }

FnResolved running_fn_site(const FnSite &f) { return fn_site(f, runtime::running_build()); }

bool claim_hook(const Plan &p, const char *site, uint64_t at, uint64_t length)
{
    Finishing &f = finishing();
    hooked::Extent e{at, uint32_t(length), 0};
    std::span<const hooked::Extent> mine(&e, 1);
    size_t a = 0, b = 0;
    char why[ERROR_SIZE] = {};
    if (f.plan != &p)
        std::snprintf(why, sizeof why, "is claimed outside the plan's finish");
    else if (hooked::overlap(mine, claims().extents, a, b))
        std::snprintf(why, sizeof why, "its bytes are patched by %s's accessor %s already", claims().plans[b], claims().sites[b]);
    else if (hooked::overlap(mine, f.extents, a, b))
        std::snprintf(why, sizeof why, "its bytes hold an accessor of the plan");
    else if (hooked::overlap(mine, f.hooks.extents, a, b))
        std::snprintf(why, sizeof why, "its bytes hold the plan's hook %s", f.hooks.sites[b]);
    if (why[0]) {
        swofty::log("[cap] %s: the hook at %s (0x%llx): %s", p.name, site, (unsigned long long)at, why);
        return false;
    }
    f.hooks.add(p.name, site, e);
    return true;
}

bool in_finish(const Plan &p) { return finishing().plan == &p; }

bool finishing_extension(const Plan &p, size_t x, int64_t &gap, uint64_t *&stray)
{
    const Finishing &f = finishing();
    if (f.plan != &p || x >= p.extensions.size())
        return false;
    gap = f.layout.ext[x].gap;
    stray = f.strays;
    return true;
}

bool applied_extension(const Plan &p, size_t x, int64_t &gap, uint64_t *&stray)
{
    if (finishing_extension(p, x, gap, stray))
        return true;
    const State *s = state_of(p);
    if (!s || x >= p.extensions.size())
        return false;
    gap = s->layout.ext[x].gap;
    stray = &strays[size_t(s - states)];
    return true;
}

bool finishing_layout(const Plan &p, Layout &layout)
{
    const Finishing &f = finishing();
    if (f.plan != &p)
        return false;
    layout = f.layout;
    return true;
}

uint64_t near_image(uint64_t size) { return allocate_near(size); }

uint64_t game_image() { return image_base(); }

bool retarget_jumps(const Plan &p, std::span<const Retarget> jumps)
{
    for (const Retarget &j : jumps) {
        int64_t d = int64_t(j.to) - int64_t(j.at + 5);
        if (!swofty::mem::readable(uintptr_t(j.at), 5) || *reinterpret_cast<const uint8_t *>(j.at) != 0xe9 || d < INT32_MIN ||
            d > INT32_MAX) {
            swofty::log("[cap] %s: %s at 0x%llx: not a jmp rel32 that reaches 0x%llx", p.name, j.site, (unsigned long long)j.at,
                        (unsigned long long)j.to);
            return false;
        }
        if (!claim_hook(p, j.site, j.at, 5))
            return false;
    }
    std::vector<uint32_t> old(jumps.size());
    if (!freeze()) {
        thaw();
        swofty::log("[cap] %s: a game thread could not be held to retarget its jumps", p.name);
        return false;
    }
    size_t done = 0;
    for (; done < jumps.size(); done++) {
        const Retarget &j = jumps[done];
        std::memcpy(&old[done], reinterpret_cast<const void *>(j.at + 1), sizeof old[done]);
        uint32_t rel = uint32_t(int32_t(int64_t(j.to) - int64_t(j.at + 5)));
        if (!write_code(j.at + 1, rel, sizeof rel))
            break;
    }
    bool ok = done == jumps.size();
    for (size_t i = done; !ok && i-- > 0;)
        (void)write_code(jumps[i].at + 1, old[i], sizeof old[i]);
    thaw();
    if (!ok)
        swofty::log("[cap] %s: %s at 0x%llx: its jump could not be written; every jump undone", p.name, jumps[done].site,
                    (unsigned long long)jumps[done].at);
    return ok;
}

bool decode(uint64_t at, Decoded &d) { return decode_insn(at, d); }

uint32_t offset_of(const Plan &p, uint32_t old_offset)
{
    const State *s = state_of(p);
    return s ? uint32_t(moved(p, s->layout, old_offset)) : old_offset;
}

uint64_t block_of(const Plan &p)
{
    const State *s = state_of(p);
    return s ? s->block : 0;
}

namespace ext {

namespace {

void check(const Plan &p, const State *s)
{
    if (!s)
        return;
    size_t slot = size_t(s - states);
    uint64_t n = std::atomic_ref<uint64_t>(strays[slot]).load(std::memory_order_relaxed);
    if (n && !strays_logged[slot].exchange(true))
        swofty::log("[cap] %s: %llu extension stub hits with an id at or past %u: a bound the census missed", p.name,
                    (unsigned long long)n, VEHICLES);
}

}

void *slot(const Plan &p, size_t x, uint64_t owner, uint32_t id)
{
    if (x >= p.extensions.size() || !owner)
        return nullptr;
    const State *s = state_of(p);
    check(p, s);
    const Extension &e = p.extensions[x];
    int64_t at = s ? slot_offset(e, s->layout.ext[x], id) : id < e.cap ? int64_t(e.base) + int64_t(id) * e.stride : -1;
    return at < 0 ? nullptr : reinterpret_cast<void *>(owner + uint64_t(at));
}

uint64_t latest(const Plan &p)
{
    const State *s = state_of(p);
    return s ? ::latest[size_t(s - states)].load(std::memory_order_acquire) : 0;
}

uint64_t total(const Plan &p, size_t x, uint64_t owner)
{
    if (x >= p.extensions.size() || !owner || !has_count(p.extensions[x]))
        return 0;
    const State *s = state_of(p);
    uint64_t at = owner + (s ? s->layout.ext[x].header : p.extensions[x].count);
    return *reinterpret_cast<const volatile uint64_t *>(at);
}

bool set_total(const Plan &p, size_t x, uint64_t owner, uint64_t n)
{
    const State *s = state_of(p);
    if (!s || x >= p.extensions.size() || !owner || !has_count(p.extensions[x]))
        return false;
    check(p, s);
    *reinterpret_cast<volatile uint64_t *>(owner + s->layout.ext[x].header) = n;
    return true;
}

bool clear(const Plan &p, size_t x, uint64_t owner)
{
    const State *s = state_of(p);
    if (!s || x >= p.extensions.size() || !owner)
        return false;
    const ExtLayout &l = s->layout.ext[x];
    std::memset(reinterpret_cast<void *>(owner + l.start), 0, l.end - l.start);
    return true;
}

}

}

namespace runtime {

void capacity_setup() { apply_all(); }

}
