// Host-native unit test for the core's force feedback reset guard (native/src/core/guards/engine/ffb_reset_logic.hpp).
// Built and run by native/test/run_tests.sh ffb_reset.

#include "core/guards/engine/ffb_reset_logic.hpp"

#include <cstdint>
#include <cstdio>

namespace fr = runtime::ffb_reset;

static int failed = 0;

static void expect(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failed++;
}

// The game's side of one tick: the reset is asked for and at least 501 ms passed since the last one the game entered.
struct Game {
    fr::Retries retries;
    int effects = 0, wheel = 0;
    uint64_t last_try = 0;
    int tries = 0, created = 0;

    void tick(uint64_t now, uint32_t answer, uint64_t blocked = 0)
    {
        if (retries.waiting(&effects, &wheel, now) || now - last_try < 501)
            return;
        last_try = now;
        tries++;
        if (!fr::wheel_gone(answer)) {
            retries.done(&effects, &wheel);
            created++;
            return;
        }
        retries.failed(&effects, &wheel, now + blocked);
    }
};

static void codes()
{
    expect(fr::wheel_gone(0x80070016u), "the device does not know the command: skipped");
    expect(fr::wheel_gone(0x800703E3u), "the transfer was aborted: skipped");
    expect(fr::wheel_gone(0x800701B1u), "no such device: skipped");
    expect(!fr::wheel_gone(0), "success goes on");
    expect(!fr::wheel_gone(1), "a success code other than 0 goes on");
    expect(!fr::wheel_gone(0x80004001u), "not implemented goes on");
    expect(!fr::wheel_gone(0x8007001Eu), "input lost goes on");
    expect(!fr::wheel_gone(0x8007000Cu), "not acquired goes on");
    expect(!fr::wheel_gone(0x80070005u), "access denied goes on");
    expect(!fr::wheel_gone(0x80040205u), "not exclusively acquired goes on");
    expect(!fr::wheel_gone(0x16u) && !fr::wheel_gone(0x3E3u) && !fr::wheel_gone(0x1B1u), "the bare Windows codes go on");
}

static void pauses()
{
    expect(fr::pause_after(1) == 501 && fr::pause_after(2) == 2000 && fr::pause_after(3) == 5000, "the pause grows");
    expect(fr::pause_after(4) == 10000 && fr::pause_after(5) == 10000 && fr::pause_after(~0u) == 10000, "and stays at 10 s");

    Game g;
    uint64_t at[6] = {};
    for (uint64_t now = 1000; g.tries < 6 && now < 60000; now++) {
        int before = g.tries;
        g.tick(now, 0x800701B1u);
        if (g.tries != before)
            at[before] = now;
    }
    expect(at[0] == 1000 && at[1] == 1501 && at[2] == 3501 && at[3] == 8501 && at[4] == 18501 && at[5] == 28501,
           "a dead wheel is tried after 501 ms, 2 s, 5 s and then every 10 s");
    expect(g.created == 0, "and never gets effects");

    Game slow;
    slow.tick(1000, 0x80070016u, 10700);
    slow.tick(12200, 0x80070016u);
    expect(slow.tries == 1, "the pause runs from the end of a try that blocked");
    slow.tick(12201, 0x80070016u);
    expect(slow.tries == 2, "and ends 501 ms after it");
}

static void recovery()
{
    Game g;
    g.tick(1000, 0x800703E3u);
    g.tick(1501, 0x800703E3u);
    g.tick(3501, 0);
    expect(g.created == 1, "a wheel that answers again gets its effects");
    g.tick(4002, 0);
    expect(g.created == 2, "and no pause is left behind");
    g.tick(4503, 0x800703E3u);
    g.tick(5004, 0x800703E3u);
    expect(g.tries == 6, "a later failure starts from the first pause");

    Game harmless;
    harmless.tick(1000, 0x80070005u);
    harmless.tick(1501, 0x80070005u);
    expect(harmless.created == 2, "another failure makes the effects as the game does, at the game's own pace");

    fr::Retries r;
    int effects = 0, wheel = 0;
    expect(r.done(&effects, &wheel) == 0, "a reset that never failed has nothing to report");
    expect(r.failed(&effects, &wheel, 1000) == 1 && r.failed(&effects, &wheel, 2000) == 2, "failures in a row are counted");
    expect(r.done(&effects, &wheel) == 2 && r.done(&effects, &wheel) == 0, "and reported once");
}

static void several()
{
    fr::Retries r;
    int a = 0, b = 0, wheel = 0, other = 0;
    r.failed(&a, &wheel, 1000);
    expect(r.waiting(&a, &wheel, 1500) && !r.waiting(&a, &wheel, 1501), "an effect set waits for its own pause");
    expect(!r.waiting(&b, &wheel, 1001), "another effect set does not wait");
    expect(!r.waiting(&a, &other, 1001), "another wheel in the same effect set does not wait");
    expect(r.failed(&a, &other, 1100) == 1, "and counts from the beginning");
    expect(!r.waiting(&a, &wheel, 1101), "the first wheel is forgotten then");

    fr::Retries full;
    int sets[6] = {};
    for (int i = 0; i < 6; i++)
        full.failed(&sets[i], &wheel, 1000 + uint64_t(i));
    expect(!full.waiting(&sets[0], &wheel, 1200) && full.waiting(&sets[5], &wheel, 1200),
           "with more effect sets than places the oldest makes room");
}

int main()
{
    codes();
    pauses();
    recovery();
    several();
    std::printf(failed ? "%d failed\n" : "all ok\n", failed);
    return failed ? 1 : 0;
}
