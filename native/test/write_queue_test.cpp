// Host unit test for core/runtime/write_queue.hpp, the watchdog over the add-ons' writes. The disk here is a map that
// can be made to wait or to fail, so a stuck write, a failing one, a read after a write, the order of two files and an
// exit in the middle run without a game. native/test/run_tests.sh write_queue builds and runs it.
#include "core/runtime/write_queue.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace wq = runtime::write_queue;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

static int failed;
static void expect(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    failed += !ok;
}

struct Disk {
    std::mutex lock;
    std::map<std::wstring, std::string> files;
    std::vector<std::string> log, done;
    std::set<std::wstring> stuck, broken;
    std::atomic<int> failures{0}, tries{0};

    void wait(const std::wstring &path)
    {
        for (;;) {
            {
                std::lock_guard<std::mutex> g(lock);
                if (!stuck.count(path))
                    return;
            }
            std::this_thread::sleep_for(2ms);
        }
    }

    void release()
    {
        std::lock_guard<std::mutex> g(lock);
        stuck.clear();
    }

    std::string at(const std::wstring &path)
    {
        std::lock_guard<std::mutex> g(lock);
        auto it = files.find(path);
        return it == files.end() ? "(none)" : it->second;
    }

    size_t said(const char *part)
    {
        std::lock_guard<std::mutex> g(lock);
        return size_t(std::count_if(log.begin(), log.end(), [&](const std::string &l) { return l.find(part) != l.npos; }));
    }
};

using D = std::shared_ptr<Disk>;

static std::unique_ptr<wq::Queue> queue_on(const D &d, wq::Limits limits)
{
    wq::Io io{[d](const std::wstring &p) -> std::optional<uint64_t> {
                  std::lock_guard<std::mutex> g(d->lock);
                  auto it = d->files.find(p);
                  if (it == d->files.end())
                      return std::nullopt;
                  return it->second.size();
              },
              [d](const std::wstring &p) -> uint64_t {
                  std::lock_guard<std::mutex> g(d->lock);
                  auto it = d->files.find(p);
                  return it == d->files.end() ? 0 : std::hash<std::string>{}(it->second) | 1;
              },
              [d](const std::string &line) {
                  std::lock_guard<std::mutex> g(d->lock);
                  d->log.push_back(line);
              }};
    return std::make_unique<wq::Queue>(std::move(io), limits);
}

static wq::Limits short_waits()
{
    wq::Limits l;
    l.wait_ms = 100;
    l.window_total_ms = 100000;
    l.retry_ms = {10, 10, 10};
    return l;
}

static wq::Outcome put(wq::Queue &q, const D &d, const std::wstring &path, const std::string &text,
                       wq::Kind kind = wq::Kind::replace, const std::string &owner = "addon")
{
    auto data = std::make_shared<const std::string>(text);
    auto job = [d, path, data, kind] {
        d->tries++;
        d->wait(path);
        std::lock_guard<std::mutex> g(d->lock);
        if (d->broken.count(path))
            return wq::Result{3, "file is locked", true};
        if (d->failures > 0) {
            d->failures--;
            return wq::Result{3, "disk says no", true};
        }
        if (kind == wq::Kind::remove) {
            if (!d->files.erase(path))
                return wq::Result{3, "missing", false};
        } else if (kind == wq::Kind::append) {
            d->files[path] += *data;
        } else {
            d->files[path] = *data;
        }
        d->done.push_back(*data);
        return wq::Result{};
    };
    return q.submit(owner, {{path, kind, data, {}}}, job);
}

static std::string read(wq::Queue &q, const D &d, const std::wstring &path)
{
    auto v = q.view(path);
    if (!v)
        return d->at(path);
    if (v->gone)
        return "(none)";
    std::string out;
    if (!v->source.empty()) {
        out = d->at(v->source);
        if (out == "(none)")
            out.clear();
        if (v->limit)
            out.resize(std::min<size_t>(out.size(), size_t(*v->limit)));
    }
    for (auto &t : v->tail)
        out += *t;
    return out;
}

template <class F> static bool until(F f)
{
    for (int i = 0; i < 1500; i++) {
        if (f())
            return true;
        std::this_thread::sleep_for(2ms);
    }
    return false;
}

static uint64_t ms_since(Clock::time_point t)
{
    return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t).count());
}

static void normal_write()
{
    auto d = std::make_shared<Disk>();
    auto q = queue_on(d, short_waits());
    auto o = put(*q, d, L"a", "one");
    expect(o.state == wq::Outcome::finished && !o.result.code && d->at(L"a") == "one" && !q->view(L"a"),
           "a normal write is on disk when it returns");
    d->failures = 1;
    o = put(*q, d, L"a", "two");
    expect(o.state == wq::Outcome::finished && o.result.code == 3 && o.result.why == "disk says no",
           "a write that fails returns its error to the caller");
    std::this_thread::sleep_for(40ms);
    expect(d->tries == 2 && d->at(L"a") == "one" && !q->view(L"a"), "and nothing of it is kept or tried again");

    constexpr int ROUNDS = 2000;
    auto t = Clock::now();
    for (int i = 0; i < ROUNDS; i++)
        q->submit("addon", {}, [] { return wq::Result{}; }, true);
    double direct = std::chrono::duration<double, std::micro>(Clock::now() - t).count() / ROUNDS;
    t = Clock::now();
    for (int i = 0; i < ROUNDS; i++)
        q->submit("addon", {{L"n", wq::Kind::replace, std::make_shared<const std::string>("x"), {}}},
                  [] { return wq::Result{}; });
    double handed = std::chrono::duration<double, std::micro>(Clock::now() - t).count() / ROUNDS;
    std::printf("hand-over: %.1f us a write through a writer thread, %.1f us on the caller\n", handed, direct);
}

static void stuck_write()
{
    auto d = std::make_shared<Disk>();
    d->stuck = {L"a"};
    auto q = queue_on(d, short_waits());
    auto t = Clock::now();
    auto o = put(*q, d, L"a", "one");
    expect(o.state == wq::Outcome::pending && ms_since(t) >= 90 && ms_since(t) < 1000,
           "a stuck write holds its caller only so long");
    expect(read(*q, d, L"A") == "one" && read(*q, d, L"./a.") == "one", "and is read from memory, however the name is spelt");
    t = Clock::now();
    expect(put(*q, d, L"b", "later").state == wq::Outcome::pending && ms_since(t) < 50, "the add-on's next write does not wait");
    expect(d->said("is still not done after") == 1, "the stall is logged once");
    t = Clock::now();
    o = put(*q, d, L"o", "other", wq::Kind::replace, "another");
    expect(o.state == wq::Outcome::finished && d->at(L"o") == "other", "another add-on does not wait for it");
    t = Clock::now();
    expect(!q->settle(L"a", 50) && ms_since(t) >= 40, "a reader of the file itself waits a short while");
    t = Clock::now();
    expect(q->settle(L"o", 50) && ms_since(t) < 30, "and not at all for a file with nothing waiting");
    d->release();
    expect(q->settle(L"b", 1000) && d->at(L"a") == "one" && d->at(L"b") == "later", "all of it lands once the disk answers");
    expect(d->done == std::vector<std::string>{"other", "one", "later"}, "in the order given");
    expect(put(*q, d, L"c", "x").state == wq::Outcome::finished, "and writes are waited for again");
}

static void order_between_files()
{
    auto d = std::make_shared<Disk>();
    d->files[L"v1"] = "old";
    d->stuck = {L"v2"};
    wq::Limits l = short_waits();
    l.retry_ms = {60, 60, 60};
    auto q = queue_on(d, l);
    put(*q, d, L"v2", "new");
    put(*q, d, L"v1", "", wq::Kind::remove);
    expect(read(*q, d, L"v1") == "(none)" && d->at(L"v1") == "old", "a removal behind a stuck write waits for it");
    d->failures = 2;
    d->release();
    std::this_thread::sleep_for(30ms);
    expect(d->at(L"v1") == "old", "and while the write is failing it never overtakes it");
    expect(until([&] { return d->at(L"v1") == "(none)"; }) && d->at(L"v2") == "new", "once the write lands the removal follows");
    expect(d->said("failed (disk says no)") == 1, "the failure is logged once");
}

static void given_up_write()
{
    auto d = std::make_shared<Disk>();
    d->files[L"v1"] = "old";
    d->stuck = {L"v2"};
    d->broken = {L"v2"};
    auto q = queue_on(d, short_waits());
    put(*q, d, L"v2", "new");
    put(*q, d, L"v1", "", wq::Kind::remove);
    put(*q, d, L"other", "x");
    d->release();
    expect(until([&] { return d->at(L"other") == "x"; }), "a write that never works is given up and the later writes go on");
    expect(d->tries == 5 && d->said("gave up writing") == 1 && d->said("1 later removal(s) are not made") == 1,
           "after its last try, and said");
    expect(d->at(L"v1") == "old" && read(*q, d, L"v1") == "old", "the removal given after it is not made");
    auto o = put(*q, d, L"v1", "", wq::Kind::remove);
    expect(o.state == wq::Outcome::refused && d->at(L"v1") == "old", "nor is a later one");
    expect(put(*q, d, L"o", "y", wq::Kind::replace, "another").state == wq::Outcome::finished,
           "another add-on is untouched by it");
    {
        std::lock_guard<std::mutex> g(d->lock);
        d->broken.clear();
    }
    put(*q, d, L"v2", "again");
    o = put(*q, d, L"v1", "", wq::Kind::remove);
    expect(o.state == wq::Outcome::finished && d->at(L"v1") == "(none)", "until the file has been written");
}

static void newer_write_takes_over()
{
    auto d = std::make_shared<Disk>();
    d->files[L"v1"] = "old";
    d->stuck = {L"v2"};
    wq::Limits l = short_waits();
    l.retry_ms = {60000, 60000, 60000};
    auto q = queue_on(d, l);
    put(*q, d, L"v2", "first");
    put(*q, d, L"v1", "", wq::Kind::remove);
    d->failures = 1;
    d->release();
    expect(until([&] { return d->said("failed (disk says no)") == 1; }), "a write fails and waits to be tried again");
    put(*q, d, L"v2", "second");
    expect(until([&] { return d->at(L"v1") == "(none)"; }) && d->at(L"v2") == "second",
           "a newer write of the file takes its place, before what followed it");
    expect(d->done == std::vector<std::string>{"second", ""}, "and the failed one is never made");
}

static void allowance_used_up()
{
    auto d = std::make_shared<Disk>();
    d->stuck = {L"a"};
    wq::Limits l = short_waits();
    l.window_total_ms = 100;
    auto q = queue_on(d, l);
    put(*q, d, L"a", "1", wq::Kind::replace, "one");
    d->failures = 1;
    auto o = put(*q, d, L"b", "1", wq::Kind::replace, "two");
    expect(o.state == wq::Outcome::finished && o.result.code == 3,
           "with no wait left, a write that ends at once still returns its own result");
    q->submit("three", {{L"c", wq::Kind::replace, std::make_shared<const std::string>("x"), {}}}, [] {
        std::this_thread::sleep_for(60ms);
        return wq::Result{};
    });
    std::this_thread::sleep_for(100ms);
    expect(!q->stalled("three") && d->said("three: a write") == 0, "a short wait running out is not a stall");
    d->release();
    until([&] { return d->at(L"a") == "1"; });
}

static void three_stuck_add_ons()
{
    auto d = std::make_shared<Disk>();
    d->stuck = {L"a", L"b", L"c"};
    auto q = queue_on(d, short_waits());
    put(*q, d, L"a", "1", wq::Kind::replace, "one");
    put(*q, d, L"b", "1", wq::Kind::replace, "two");
    put(*q, d, L"c", "1", wq::Kind::replace, "three");
    expect(put(*q, d, L"o", "y", wq::Kind::replace, "another").state == wq::Outcome::finished,
           "three stuck add-ons do not stop a fourth");
    d->release();
    until([&] { return d->at(L"c") == "1"; });
}

static void appends()
{
    auto d = std::make_shared<Disk>();
    d->files[L"log"] = "old.";
    d->stuck = {L"log"};
    auto q = queue_on(d, short_waits());
    put(*q, d, L"log", "1", wq::Kind::append);
    put(*q, d, L"log", "2", wq::Kind::append);
    auto v = q->view(L"log");
    expect(v && v->limit == 4u && read(*q, d, L"log") == "old.12", "appends are read after what the file held when they began");
    d->release();
    q->settle(L"log", 1000);
    expect(d->at(L"log") == "old.12", "and land once each, in order");

    std::vector<std::thread> threads;
    for (int i = 0; i < 4; i++)
        threads.emplace_back([&] {
            for (int k = 0; k < 200; k++)
                put(*q, d, L"many", "x", wq::Kind::append);
        });
    for (auto &t : threads)
        t.join();
    expect(d->at(L"many").size() == 800, "appends from several threads are each written once");
}

static void superseded_and_full()
{
    auto d = std::make_shared<Disk>();
    d->stuck = {L"a"};
    wq::Limits l = short_waits();
    l.bytes = 8;
    auto q = queue_on(d, l);
    put(*q, d, L"a", "first");
    put(*q, d, L"b", "b1");
    put(*q, d, L"b", "b2");
    expect(put(*q, d, L"c", "0123456789").state == wq::Outcome::full, "an add-on with too much waiting is refused");
    expect(read(*q, d, L"c") == "(none)" && d->said("writes are refused") == 1, "what was refused is not read, and it is said");
    expect(put(*q, d, L"o", "0123456789", wq::Kind::replace, "another").state == wq::Outcome::finished,
           "another add-on has its own room");
    d->release();
    q->settle(L"b", 1000);
    expect(d->done == std::vector<std::string>{"0123456789", "first", "b2"}, "a write replaced while it waited is not made");
}

static void shared_allowance()
{
    auto d = std::make_shared<Disk>();
    d->stuck = {L"a", L"b", L"c"};
    wq::Limits l = short_waits();
    l.window_total_ms = 150;
    auto q = queue_on(d, l);
    auto t = Clock::now();
    put(*q, d, L"a", "1", wq::Kind::replace, "one");
    put(*q, d, L"b", "1", wq::Kind::replace, "two");
    put(*q, d, L"c", "1", wq::Kind::replace, "three");
    expect(ms_since(t) >= 130 && ms_since(t) < 400, "all add-ons together wait only so long");
    d->release();
    until([&] { return d->at(L"c") == "1"; });
}

static void exit_in_the_middle()
{
    auto d = std::make_shared<Disk>();
    d->stuck = {L"a"};
    auto q = queue_on(d, short_waits());
    put(*q, d, L"a", "never");
    put(*q, d, L"b", "behind it");
    auto t = Clock::now();
    size_t left = q->close(100);
    expect(left == 2 && ms_since(t) >= 90 && ms_since(t) < 1000, "the exit waits its limit for a stuck write, no more");
    t = Clock::now();
    expect(q->close(100) == 0 && ms_since(t) < 50, "a second exit hook does not wait again");
    expect(put(*q, d, L"c", "late", wq::Kind::replace, "another").state == wq::Outcome::finished && d->at(L"c") == "late",
           "a write after it is made by the caller");
    d->release();
    until([&] { return d->at(L"b") == "behind it"; });
}

static void old_failure_at_exit()
{
    auto d = std::make_shared<Disk>();
    d->files[L"a"] = "before";
    d->stuck = {L"a"};
    wq::Limits l = short_waits();
    l.retry_ms = {60000, 60000, 60000};
    auto q = queue_on(d, l);
    put(*q, d, L"a", "old news");
    d->failures = 1;
    d->release();
    expect(until([&] { return d->said("failed") == 1; }), "a write fails and waits");
    {
        std::lock_guard<std::mutex> g(d->lock);
        d->files[L"a"] = "written by someone else";
    }
    expect(q->close(500) == 0 && d->at(L"a") == "written by someone else",
           "the exit does not write an old failure over a file that changed since");
}

static void names()
{
    expect(wq::key_of(L"C:\\x\\addons/A//./b. ") == wq::key_of(L"c:\\x\\addons\\a\\b"), "one file has one key");
}

int main()
{
    names();
    normal_write();
    stuck_write();
    order_between_files();
    given_up_write();
    newer_write_takes_over();
    allowance_used_up();
    three_stuck_add_ons();
    appends();
    superseded_and_full();
    shared_allowance();
    exit_in_the_middle();
    old_failure_at_exit();
    std::printf(failed ? "%d check(s) failed\n" : "all write_queue checks passed\n", failed);
    return failed ? 1 : 0;
}
