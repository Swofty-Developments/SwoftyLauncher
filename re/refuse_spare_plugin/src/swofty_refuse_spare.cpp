// Test plugin, never released: it answers the game's first few requests for a spare block of graphics memory with
// "out of memory" (0x8007000e) without asking Windows, so one real start can show the core's spare heap guard
// (native/src/core/guards/engine/spare_heap_guard.cpp) at work.
//
// Off unless SWOFTY_TEST_REFUSE_SPARE_BLOCKS is 1 to 20, the number of blocks to refuse, and off with
// SWOFTY_GRAPHICS_HEAP_SPARE=0: without the guard a refusal freezes or ends the game. It waits until the core's three
// hooks on this code are in place and refuses nothing without them.
//
// It hooks the instruction that puts the heap's description in rdx, just before the CreateHeap call, and goes on right
// after that call. The core's hooks there see a refusal as they see one from Windows, so the core's own lines about it
// read like real ones; the "[test] FORCED" line of this plugin tells them apart.
#include <windows.h>

#include <cstdint>
#include <cstring>
#include <utility>

#include "core/guards/engine/spare_heap_logic.hpp"
#include "refuse_logic.hpp"
#include "safetyhook.hpp"
#include "swofty_api.h"

namespace {

namespace sh = runtime::spare_heap;

// The bytes the core's hooks replace are left open.
constexpr char MAKER_CALL[] = "48 8D 54 24 38 4C 89 F1 49 89 F9 FF 90 E0 00 00 00 ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? 83 FA 02 72";
constexpr char ORDER[] = "45 85 ED 75 10 C5 F8 2E F7 76 0A ?? ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 8E 10 01 00 00";
constexpr size_t ORDER_AT = 11;
// From the start of the block maker: this plugin's hook, and the core's two hooks after the CreateHeap call.
constexpr size_t MAKER_DESC = 0x15d, MAKER_ANSWERED = 0x16e;
constexpr size_t DESC = 0x38;
constexpr uint8_t JUMP = 0xe9;
constexpr ULONGLONG WAIT_FOR_CORE_MS = 120000;

const SwoftyApi *api;
safetyhook::MidHook hook;
constinit refuse_spare::Refusals refusals;
uintptr_t maker, order;

void before_create(safetyhook::Context &c)
{
    const refuse_spare::Request request{.spare = sh::pointer_at(c.rsp + sh::RETURN_SLOT) == order + sh::ORDER_DONE,
                                        .bytes = sh::pointer_at(c.rsp + DESC)};
    if (!refusals.refuse(request))
        return;
    c.rax = uint32_t(sh::OUT_OF_MEMORY);
    c.rip = maker + MAKER_ANSWERED;
}

bool hooked(uintptr_t at) { return *reinterpret_cast<const volatile uint8_t *>(at) == JUMP; }

bool core_ready() { return hooked(order) && hooked(maker + MAKER_ANSWERED) && hooked(maker + sh::MAKER_REFUSED); }

DWORD WINAPI run(void *)
{
    const ULONGLONG start = GetTickCount64();
    while (!core_ready()) {
        if (GetTickCount64() - start > WAIT_FOR_CORE_MS) {
            api->log("[test] refuse spare blocks off: the core's hooks on this code are not in place");
            return 0;
        }
        Sleep(50);
    }
    auto made = safetyhook::MidHook::create(reinterpret_cast<void *>(maker + MAKER_DESC), before_create);
    if (!made) {
        api->log("[test] refuse spare blocks off: the hook failed");
        return 0;
    }
    hook = std::move(*made);
    const uint32_t limit = refusals.limit();
    api->log("[test] TEST BUILD: the next %u spare block(s) of graphics memory are refused by this test, not by Windows", limit);
    for (uint32_t told = 0; told < limit; Sleep(20))
        for (const uint32_t n = refusals.count(); told < n;)
            api->log("[test] FORCED refusal %u of %u: this test refused a spare block of 128 MiB with 0x8007000e; Windows was not asked",
                     ++told, limit);
    api->log("[test] all %u refusals are done; from now on Windows answers every request", limit);
    return 0;
}

int start()
{
    char v[16] = {};
    DWORD n = GetEnvironmentVariableA("SWOFTY_TEST_REFUSE_SPARE_BLOCKS", v, sizeof v);
    const uint32_t limit = n < sizeof v ? refuse_spare::wanted(v) : 0;
    if (!limit) {
        api->log("[test] refuse spare blocks off: SWOFTY_TEST_REFUSE_SPARE_BLOCKS is not 1 to %u", refuse_spare::MOST);
        return 1;
    }
    char guard[16] = {};
    n = GetEnvironmentVariableA("SWOFTY_GRAPHICS_HEAP_SPARE", guard, sizeof guard);
    if (n) {
        api->log("[test] refuse spare blocks off: SWOFTY_GRAPHICS_HEAP_SPARE is set, so the core's guard may be off");
        return 1;
    }
    uintptr_t call = 0, spare = 0;
    if (api->scan(".xtls", MAKER_CALL, &call) != 1 || api->scan(".xtls", ORDER, &spare) != 1) {
        api->log("[test] refuse spare blocks off: this build does not have the code it was made for");
        return 1;
    }
    maker = call - MAKER_DESC;
    order = spare + ORDER_AT;
    if (sh::call_target(order + sh::ORDER_CALL) != maker) {
        api->log("[test] refuse spare blocks off: the pool thread does not order its spare blocks here");
        return 1;
    }
    refusals.limit(limit);
    HANDLE thread = CreateThread(nullptr, 0, run, nullptr, 0, nullptr);
    if (!thread) {
        api->log("[test] refuse spare blocks off: no thread");
        return 1;
    }
    CloseHandle(thread);
    return 1;
}

}

extern "C" __declspec(dllexport) int SwoftyAddonInit(const SwoftyApi *a)
{
    api = a;
    return a && a->version >= 1 ? start() : 0;
}
