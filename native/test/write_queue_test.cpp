// Host unit test for core/runtime/write_queue.hpp: files written on threads of their own. The disk here is a map that
// can be made to wait or to fail, so a slow write, a failing one, a read after a write, two writes of one file and an
// exit in the middle run without a game. native/test/run_tests.sh write_queue builds and runs it.
#include "core/runtime/write_queue.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace wq = runtime::write_queue;
using namespace std::chrono_literals;

static int failed;
static void expect(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    failed += !ok;
}

struct Disk {
    std::mutex lock;
    std::map<std::wstring, std::string> files;
    std::vector<std::string> log, written;
    std::wstring stuck;
    std::atomic<bool> release{false};
    std::atomic<int> failures{0}, tries{0};

    uint32_t run(const std::wstring &path, wq::Kind kind, const std::string &data)
    {
        tries++;
        {
            std::unique_lock<std::mutex> g(lock);
            while (path == stuck && !release) {
                g.unlock();
                std::this_thread::sleep_for(2ms);
                g.lock();
            }
        }
        std::lock_guard<std::mutex> g(lock);
        if (path.starts_with(L"gone\\"))
            return wq::FOLDER_GONE;
        if (failures > 0) {
            failures--;
            return 5;
        }
        if (kind == wq::Kind::remove)
            files.erase(path);
        else if (kind == wq::Kind::append)
            files[path] += data;
        else
            files[path] = data;
        written.push_back(data);
        return 0;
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

static std::unique_ptr<wq::Queue> queue_on(const std::shared_ptr<Disk> &d, wq::Limits limits = {})
{
    wq::Io io{[d](const std::wstring &p, wq::Kind k, const std::string &s, size_t) { return d->run(p, k, s); },
              [d](const std::string &line) {
                  std::lock_guard<std::mutex> g(d->lock);
                  d->log.push_back(line);
              }};
    return std::make_unique<wq::Queue>(std::move(io), limits);
}

template <class F> static bool until(F f)
{
    for (int i = 0; i < 1000; i++) {
        if (f())
            return true;
        std::this_thread::sleep_for(2ms);
    }
    return false;
}

static std::string seen(wq::Queue &q, const std::wstring &path)
{
    auto v = q.look(path);
    return !v ? "(disk)" : v->gone ? "(gone)" : v->tail;
}

static uint64_t ms_since(std::chrono::steady_clock::time_point t)
{
    return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t).count());
}

static void slow_write_and_read_after_it()
{
    auto d = std::make_shared<Disk>();
    d->stuck = L"a";
    wq::Limits l;
    l.slow_ms = 200;
    auto q = queue_on(d, l);
    auto t = std::chrono::steady_clock::now();
    q->replace(L"a", "addon", "one");
    expect(ms_since(t) < 500, "a write on a disk that does not answer returns at once");
    expect(seen(*q, L"A") == "one", "the next read gets the new content, whatever the case of the name");
    expect(until([&] { return d->tries == 1; }), "the write is running");
    q->replace(L"b", "addon", "other");
    expect(until([&] { return d->at(L"b") == "other"; }), "a stuck write does not hold up another file");
    std::this_thread::sleep_for(300ms);
    q->replace(L"b", "addon", "again");
    q->replace(L"b", "addon", "and again");
    expect(d->said("is still not done after") == 1, "a write that does not end is logged once");
    d->release = true;
    expect(q->flush(2000) == 0, "everything is written once the disk answers");
    expect(d->at(L"a") == "one" && seen(*q, L"a") == "(disk)", "and then the file on disk is what is read");
    expect(d->said("took") == 0, "a write already logged as slow is not logged again");
}

static void two_writes()
{
    auto d = std::make_shared<Disk>();
    d->stuck = L"a";
    auto q = queue_on(d);
    q->replace(L"a", "addon", "first");
    expect(until([&] { return d->tries == 1; }), "the first write is running");
    q->replace(L"a", "addon", "second");
    q->replace(L"a", "addon", "third");
    expect(seen(*q, L"a") == "third", "the latest write is read");
    std::this_thread::sleep_for(20ms);
    expect(d->tries == 1, "one file is never written by two threads");
    d->release = true;
    q->flush(2000);
    expect(d->written == std::vector<std::string>{"first", "third"}, "a waiting write is replaced by the later one, in order");
}

static void appends_and_removes()
{
    auto d = std::make_shared<Disk>();
    d->files[L"log"] = "old.";
    d->stuck = L"log";
    auto q = queue_on(d);
    q->append(L"log", "addon", "1", 4);
    expect(until([&] { return d->tries == 1; }), "the first append is running");
    q->append(L"log", "addon", "2", 99);
    q->append(L"log", "addon", "3", 99);
    auto v = q->look(L"log");
    expect(v && v->base == 4u && v->tail == "123", "appends are read after what the file held when the first one came");
    d->release = true;
    q->flush(2000);
    expect(d->at(L"log") == "old.123", "and land once each, in order");

    d->release = false;
    d->stuck = L"c";
    q->replace(L"c", "addon", "running");
    expect(until([&] { return d->tries == 3; }), "a write is running");
    q->replace(L"c", "addon", "waiting");
    q->remove(L"c", "addon");
    expect(seen(*q, L"c") == "(gone)", "a removed file reads as gone at once");
    d->release = true;
    q->flush(2000);
    expect(d->at(L"c") == "(none)" && d->written.back() != "waiting", "an older waiting write does not bring it back");
    q->append(L"c", "addon", "x", 0);
    q->flush(2000);
    expect(d->at(L"c") == "x", "a later append makes it anew");
}

static void failing_write()
{
    auto d = std::make_shared<Disk>();
    wq::Limits l;
    l.retry_ms = {10, 10, 10};
    auto q = queue_on(d, l);
    d->failures = 2;
    q->replace(L"a", "addon", "kept");
    expect(until([&] { return d->at(L"a") == "kept"; }), "a failed write is tried again");
    expect(until([&] { return d->said("written after 2 failed tries") == 1; }), "its success is logged once");
    expect(d->said("failed (error 5)") == 1, "and its failure once");

    d->failures = 1000;
    d->tries = 0;
    q->replace(L"b", "addon", "stays");
    expect(until([&] { return d->tries == 4; }), "after the first try come three more");
    std::this_thread::sleep_for(40ms);
    expect(d->tries == 4 && seen(*q, L"b") == "stays", "then it rests, and its content is still read");
    expect(q->flush(500) == 1 && d->tries == 5, "the last flush tries it once more and does not wait for another pause");
    d->failures = 0;
    q->replace(L"b", "addon", "new");
    expect(until([&] { return d->at(L"b") == "new"; }), "the file's next write is tried at once");
}

static void gone_folder_and_full_queue()
{
    auto d = std::make_shared<Disk>();
    d->stuck = L"big";
    wq::Limits l;
    l.bytes = 8;
    auto q = queue_on(d, l);
    q->replace(L"gone\\a", "addon", "x");
    expect(until([&] { return !q->look(L"gone\\a"); }), "a write into a folder that was removed is dropped");
    expect(d->said("removed or renamed") == 1, "and said");

    expect(q->replace(L"big", "addon", "0123456789"), "an empty queue takes one write of any size");
    expect(!q->replace(L"b", "addon", "y") && !q->append(L"b", "addon", "y", 0), "a full queue refuses more");
    expect(seen(*q, L"b") == "(disk)", "and a refused write is not read");
    expect(d->said("writes are refused") == 1, "which is logged once");
    expect(q->replace(L"own", "the core", "z", 0, false), "the core's own writes are still taken");
    d->release = true;
    q->flush(2000);
    expect(q->replace(L"b", "addon", "y"), "room again once they are written");
    q->flush(2000);
}

static void exit_in_the_middle()
{
    auto d = std::make_shared<Disk>();
    d->stuck = L"a";
    auto q = queue_on(d);
    q->replace(L"a", "addon", "never");
    q->replace(L"b", "addon", "saved");
    auto t = std::chrono::steady_clock::now();
    size_t left = q->close(100);
    expect(left == 1 && ms_since(t) >= 90 && ms_since(t) < 1500, "the exit flush waits its limit for a stuck write, no more");
    expect(d->at(L"b") == "saved", "and the other files are written");
    t = std::chrono::steady_clock::now();
    expect(q->close(100) == 0 && ms_since(t) < 50, "a second exit hook does not wait again");
    q->replace(L"c", "addon", "late");
    expect(d->at(L"c") == "late", "a write after the flush is done at once, by the caller");
    d->release = true;
    until([&] { return d->at(L"a") == "never"; });
}

int main()
{
    slow_write_and_read_after_it();
    two_writes();
    appends_and_removes();
    failing_write();
    gone_folder_and_full_queue();
    exit_in_the_middle();
    std::printf(failed ? "%d check(s) failed\n" : "all write_queue checks passed\n", failed);
    return failed ? 1 : 0;
}
