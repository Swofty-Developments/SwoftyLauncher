#include "refuse_logic.hpp"

#include <cstdio>
#include <thread>
#include <vector>

using namespace refuse_spare;

static int failed;

static void expect(bool ok, const char *what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failed += !ok;
}

int main()
{
    expect(wanted("1") == 1 && wanted("3") == 3 && wanted("20") == 20, "1 to 20 are taken");
    expect(!wanted(nullptr) && !wanted("") && !wanted("0") && !wanted("21") && !wanted("-1") && !wanted("3x") && !wanted(" 3") &&
               !wanted("on") && !wanted("99999999999999999999"),
           "anything else is off");

    const Request spare{true, SPARE_BYTES};
    Refusals off;
    expect(!off.refuse(spare) && off.count() == 0, "nothing is refused without a number");

    Refusals two(2);
    expect(!two.refuse({false, SPARE_BYTES}), "a needed block of 128 MiB is never refused");
    expect(!two.refuse({true, SPARE_BYTES * 2}) && !two.refuse({true, SPARE_BYTES - 1}), "a spare of another size is never refused");
    expect(two.count() == 0, "neither uses up a refusal");
    expect(two.refuse(spare) && two.refuse(spare) && !two.refuse(spare) && !two.refuse(spare), "two are refused, the later ones not");
    expect(two.count() == 2, "two are counted");

    Refusals shared(20);
    std::atomic<uint32_t> refused{0};
    std::vector<std::thread> threads;
    for (int i = 0; i < 8; i++)
        threads.emplace_back([&] {
            for (int k = 0; k < 1000; k++)
                refused += shared.refuse(spare);
        });
    for (auto &t : threads)
        t.join();
    expect(refused == 20 && shared.count() == 20, "eight threads together get 20 refusals and no more");
    std::printf("%s\n", failed ? "FAILED" : "all ok");
    return failed != 0;
}
