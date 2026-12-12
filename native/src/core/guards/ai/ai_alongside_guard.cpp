#include "core/capacity/plans_ai_neighbours.hpp"
#include "core/guards/ai/ai_alongside_logic.hpp"
#include "core/guards/guard.hpp"
#include "core/guards/memory.hpp"
#include "core/runtime/runtime.hpp"

#include <windows.h>

#include <swofty/mixin.hpp>

#include <atomic>
#include <cstdint>
#include <cstring>

// AI alongside port (re/bindings/ai/Ai_BehaviourTestAlongsideRecursive_Evaluate.json, F1_25.exe+0x622c50 on the KB
// build, +0x622c90 on Steam 1.0.145).
//
// Every AI car's BehaviourTestAlongsideRecursive keeps its alongside chains in three 27x27 bit matrices inside its
// 0x178-byte test (ai_alongside_logic.hpp). With more than 28 cars its Evaluate writes past them, the last one past
// the test into the next heap block.
//
// The guard wraps Evaluate. Up to 27 cars the game's function runs unchanged. Above that the core resets the test
// through its vtable as the game does, evaluates the chains on 64x64 matrices, stores the two depths at +0x50 and
// +0x54 that the other behaviours read, and writes the matrices' bits for cars below 27 into the test, so nothing
// lands outside it. It reads each neighbour mask as a dword, or as a qword with every car below 64 once the alongside
// neighbours plan widened the masks (SWOFTY_CAP_AI_NEIGHBOURS).
//
// SWOFTY_CAP_AI_ALONGSIDE=1 turns it on (off by default). SWOFTY_CAP_AI_ALONGSIDE_CHECK=1 (diagnostics) also runs the
// core's evaluation after the game's up to 27 cars, writes nothing, and compares the two: `[ai] alongside check` lines
// at 1, 4, 16, ... evaluations give the evaluations compared and those that differ, the first 8 in full.

namespace {

constexpr const char *MIXIN = "swofty_core.dll (ai alongside port)";
constexpr const char *EVALUATE = "Ai_BehaviourTestAlongsideRecursive_Evaluate";
constexpr const char *ENV = "SWOFTY_CAP_AI_ALONGSIDE";
constexpr const char *CHECK_ENV = "SWOFTY_CAP_AI_ALONGSIDE_CHECK";
constexpr uint32_t SHOWN = 8;
constexpr size_t RESET_SLOT = 5;

namespace aa = runtime::ai_alongside;
namespace guards = swofty_core::guards;

using Evaluate = uint64_t(void *, void *, void *);
using Reset = void(void *, void *, void *);

Evaluate *orig_evaluate = nullptr;
bool checking = false;

guards::LogFirst<aa::LOG_FIRST> ported{"evaluations"};
guards::LogFirst<aa::LOG_FIRST> cut{"evaluations"};
guards::LogFirst<aa::LOG_FIRST> unreadable{"evaluations"};

std::atomic<uint64_t> compared{0};
std::atomic<uint64_t> differing{0};

bool read(uint64_t at, void *out, size_t n) { return guards::read_if_readable(at, out, n, nullptr); }

bool wide_masks() { return swofty_core::capacity::ai_neighbours::live(); }

bool reached(uint64_t n) { return n == 1 || ((n & (n - 1)) == 0 && (__builtin_ctzll(n) % 2) == 0); }

const char *mark(bool differs) { return differs ? "differs" : "same"; }

void check(void *test, void *sys)
{
    auto rd = read;
    const uint64_t t = reinterpret_cast<uint64_t>(test);
    aa::Result r = aa::evaluate(rd, t, reinterpret_cast<uint64_t>(sys), wide_masks());
    aa::Written game;
    if (!r.valid || !aa::read_written(rd, t, game))
        return;
    aa::Differs d = aa::compare(game, aa::written(r));
    uint64_t n = compared.fetch_add(1, std::memory_order_relaxed) + 1;
    uint64_t bad = differing.load(std::memory_order_relaxed);
    if (d.any()) {
        bad = differing.fetch_add(1, std::memory_order_relaxed) + 1;
        if (bad <= SHOWN)
            swofty::log("[ai] alongside check: car %u of %u differs: game depths %u/%u, core %u/%u; matrices either %s, "
                        "first %s, second %s",
                        unsigned(r.car), r.cars, game.depth_first, game.depth_second, r.depth_first, r.depth_second,
                        mark(d.either), mark(d.first), mark(d.second));
    }
    if (reached(n))
        swofty::log("[ai] alongside check: %llu evaluations compared, %llu differ", (unsigned long long)n,
                    (unsigned long long)bad);
}

void port(void *test, void *unused, void *sys, uint32_t cars)
{
    void **vtable = *reinterpret_cast<void ***>(test);
    reinterpret_cast<Reset *>(vtable[RESET_SLOT])(test, unused, sys);
    auto rd = read;
    const uint64_t t = reinterpret_cast<uint64_t>(test);
    aa::Result r = aa::evaluate(rd, t, reinterpret_cast<uint64_t>(sys), wide_masks());
    if (!r.valid) {
        if (auto line = unreadable.note())
            swofty::log("[ai] alongside: a test of a %u-car session reads no car record; its chains stay 0%s", cars, line.tail);
        return;
    }
    if (r.skipped)
        return;
    aa::Written w = aa::written(r);
    std::memcpy(reinterpret_cast<uint8_t *>(test) + aa::TEST_DEPTH_FIRST_AT, &w.depth_first, sizeof w.depth_first);
    std::memcpy(reinterpret_cast<uint8_t *>(test) + aa::TEST_DEPTH_SECOND_AT, &w.depth_second, sizeof w.depth_second);
    std::memcpy(reinterpret_cast<uint8_t *>(test) + aa::TEST_EITHER_AT, w.either, aa::MATRIX_BYTES);
    std::memcpy(reinterpret_cast<uint8_t *>(test) + aa::TEST_FIRST_AT, w.first, aa::MATRIX_BYTES);
    std::memcpy(reinterpret_cast<uint8_t *>(test) + aa::TEST_SECOND_AT, w.second, aa::MATRIX_BYTES);
    if (auto line = ported.note())
        swofty::log("[ai] alongside: %u cars, more than the game's %u; car %u's chains run %u and %u deep on the core's "
                    "64x64 matrices%s",
                    cars, aa::STOCK_CARS, unsigned(r.car), r.depth_first, r.depth_second, line.tail);
    if (r.cut)
        if (auto line = cut.note())
            swofty::log("[ai] alongside: car %u's chain search reached its budget of %u steps; it keeps the deepest chain "
                        "found%s",
                        unsigned(r.car), aa::STEP_BUDGET, line.tail);
}

uint64_t evaluate(void *test, void *unused, void *sys)
{
    uint32_t cars = 0;
    if (!test || !sys || !read(reinterpret_cast<uint64_t>(sys) + aa::SYS_COUNT_AT, &cars, sizeof cars) ||
        cars <= aa::STOCK_CARS || cars > aa::CARS) {
        uint64_t result = orig_evaluate(test, unused, sys);
        if (checking && test && sys && cars <= aa::STOCK_CARS)
            check(test, sys);
        return result;
    }
    port(test, unused, sys, cars);
    return 0;
}

bool requested(const char *name)
{
    char v[16] = {};
    DWORD n = GetEnvironmentVariableA(name, v, sizeof v);
    return n == 1 && v[0] == '1';
}

class AlongsidePort final : public guards::SiteGuard {
public:
    AlongsidePort()
        : SiteGuard(guards::CoreSetId::ai_alongside,
                    {
                        .set = MIXIN,
                        .name = "[ai] alongside port",
                        .env = "SWOFTY_CAP_AI_ALONGSIDE",
                        .needs = {EVALUATE},
                        .mixins = {{EVALUATE, SWOFTY_MIXIN_WRAP, 100, (void *)&evaluate, (void **)&orig_evaluate}},
                        .armed = "an AI car's alongside chains in a session of more than 27 cars are evaluated by the "
                                 "core on 64x64 matrices instead of past the game's 27x27 ones",
                    })
    {
    }

private:
    bool admit() override
    {
        if (!requested(ENV)) {
            swofty::log("[ai] alongside port off: %s=1 turns it on", ENV);
            return false;
        }
        checking = requested(CHECK_ENV);
        if (checking)
            swofty::log("[ai] alongside check on (%s): the core's evaluation runs after the game's up to %u cars and the two "
                        "are compared",
                        CHECK_ENV, aa::STOCK_CARS);
        return true;
    }
};

AlongsidePort guard;

}
