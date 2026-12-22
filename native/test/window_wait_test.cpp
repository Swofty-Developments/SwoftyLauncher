#include "core/render/d3d12/window_wait_logic.hpp"

#include <cstdio>

namespace ww = render::window_wait;

static int failures;

static void check(bool ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failures += !ok;
}

constexpr uint32_t WINDOW = 1, PACER = 2;

// Present on PACER needs `messages` handled by the window thread; the GPU signals once that Present is over.
struct Game {
    ww::Presents presents;
    uint64_t now = 5000;
    int messages = 0, handled = 0, slot = -1, polls = 0;
    bool signalled = false, broken = false, forever = false;

    void present(int needs)
    {
        messages = needs;
        slot = presents.enter(PACER, now);
    }
    uint32_t wait(uint32_t ms)
    {
        polls++;
        if (ms == ww::FOREVER) {
            forever = true;
            return ww::SIGNALLED;
        }
        if (signalled)
            return ww::SIGNALLED;
        now += ms;
        if (polls > 100)
            return ww::FAILED;
        return ww::TIMED_OUT;
    }
    uint32_t wait_or_message(uint32_t ms)
    {
        if (broken)
            return ww::FAILED;
        if (signalled)
            return ww::SIGNALLED;
        if (messages)
            return ww::MESSAGE;
        now += ms;
        return ww::TIMED_OUT;
    }
    void handle_sent()
    {
        handled++;
        if (--messages == 0) {
            presents.leave(slot);
            signalled = true;
        }
    }
    bool present_stuck() const { return presents.stuck(WINDOW, now); }
};

int main()
{
    {
        Game g;
        g.present(3);
        check(ww::wait(g) == ww::SIGNALLED && g.handled == 3, "a stuck Present gets its messages handled and the wait ends");
        check(g.now >= 5000 + ww::STUCK_MS, "no message is handled before the Present is stuck");
    }
    {
        Game g;
        g.signalled = true;
        g.present(1);
        check(ww::wait(g) == ww::SIGNALLED && g.handled == 0 && g.polls == 1, "a wait the GPU ends handles no message");
    }
    {
        Game g;
        g.messages = 1;
        check(ww::wait(g) == ww::FAILED && g.handled == 0, "with no Present running the wait stays the game's");
    }
    {
        Game g;
        g.broken = true;
        g.present(1);
        check(ww::wait(g) == ww::SIGNALLED && g.forever, "a failed message wait falls back to the game's wait");
    }
    {
        ww::Presents p;
        int own = p.enter(WINDOW, 1);
        check(!p.stuck(WINDOW, 100000), "the window thread's own Present does not count");
        int a = p.enter(PACER, 1000);
        check(!p.stuck(WINDOW, 1999) && p.stuck(WINDOW, 2000), "a Present is stuck after a second");
        int b = p.enter(3, 1500);
        p.leave(a);
        check(!p.stuck(WINDOW, 2000) && p.stuck(WINDOW, 2500), "each Present is followed on its own");
        p.leave(b);
        p.leave(own);
        check(!p.stuck(9, 100000), "nothing is left after every Present returned");
        for (int i = 0; i < 4; i++)
            p.enter(10 + i, 1);
        int none = p.enter(20, 1);
        p.leave(none);
        check(none == -1, "a fifth thread is not followed");
    }
    return failures != 0;
}
