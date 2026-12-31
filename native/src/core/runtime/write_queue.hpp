#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cwctype>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// A watchdog over the add-ons' disk writes. Each write is a job run on a writer thread while the caller waits for it,
// so it returns the job's own result with the file on disk. A job that does not finish in time no longer holds the
// caller: the caller goes on, and until the job is done the file reads from memory (view). Each owner (an add-on) has
// one ordered stream, so its operations land in the order given: a stuck or failing one holds the later ones back and
// other owners' don't wait for it. A failing write is given up after its last try: later writes go on, later removals
// are not made until the file has been written, so nothing is deleted that was to be replaced by it. No Windows calls, so the unit test runs on the host.
namespace runtime::write_queue {

enum class Kind { replace, append, remove };

// What a job does to one file, so the file can be read before the job has run. from: the file an append copies first
// when path is missing.
struct Change {
    std::wstring path;
    Kind kind;
    std::shared_ptr<const std::string> data;
    std::wstring from;
};

struct Result {
    int code = 0;
    std::string why;
    // Worth running again when nobody waited for it: the disk refused, not the request.
    bool retry = false;
};

struct Outcome {
    // refused: a removal after a write that was given up.
    enum State { finished, pending, full, refused } state;
    Result result;
};

struct Io {
    // The size of a file, or nothing when it is not there.
    std::function<std::optional<uint64_t>(const std::wstring &)> size;
    // A value that changes when the file on disk changes; 0 when it is not there.
    std::function<uint64_t(const std::wstring &)> stamp;
    std::function<void(const std::string &line)> log;
    // Run first on every writer thread.
    std::function<void()> started;
};

struct Limits {
    // Writer threads are started as the others are busy, up to this many.
    unsigned threads = 8;
    // The longest a caller waits for its own job, and the longest all callers together wait for jobs that are slow, in
    // any `window_ms`.
    uint64_t wait_ms = 1000, window_total_ms = 2000, window_ms = 10000;
    // Always waited, whatever the other callers used, so a job that ends at once still returns its own result.
    uint64_t min_wait_ms = 20;
    // A wait shorter than this is a normal write and does not count.
    uint64_t counted_ms = 50;
    std::array<uint64_t, 3> retry_ms = {1000, 5000, 30000};
    // The bytes one owner may have waiting. An owner with nothing waiting takes one job of any size.
    size_t bytes = size_t(16) << 20;
};

// A file with a job not done yet: gone, or the first `limit` bytes (no limit: all) of `source`, or of `fallback` when
// source is missing, followed by the parts of `tail`. An empty source: tail is all of it. version changes with every
// change to the queue.
struct View {
    bool gone = false;
    std::wstring source, fallback;
    std::optional<uint64_t> limit;
    std::vector<std::shared_ptr<const std::string>> tail;
    uint64_t version = 0;

    uint64_t tail_size() const
    {
        uint64_t n = 0;
        for (auto &t : tail)
            n += t->size();
        return n;
    }
};

struct Child {
    std::wstring name;
    bool folder = false, gone = false;
};

// One file, one key: separators, "." parts, repeated separators, the dots and spaces Windows drops from a name and the
// case of letters don't count.
inline std::wstring key_of(const std::wstring &path)
{
    std::wstring out, part;
    auto end = [&](bool last) {
        if (part == L".") {
            part.clear();
            return;
        }
        while (!part.empty() && (part.back() == L'.' || (last && part.back() == L' ')) && part != L"..")
            part.pop_back();
        if (part.empty())
            return;
        if (!out.empty())
            out += L'\\';
        for (wchar_t c : part)
            out += wchar_t(std::towlower(wint_t(c)));
        part.clear();
    };
    for (wchar_t c : path) {
        if (c == L'/' || c == L'\\')
            end(false);
        else
            part += c;
    }
    end(true);
    if (!path.empty() && (path.back() == L'/' || path.back() == L'\\'))
        out += L'\\';
    return out;
}

class Queue {
public:
    explicit Queue(Io io, Limits limits = {}) : s_(std::make_shared<Shared>(std::move(io), limits)) {}
    Queue(const Queue &) = delete;
    Queue &operator=(const Queue &) = delete;
    ~Queue()
    {
        std::lock_guard<std::mutex> g(s_->lock);
        s_->stop = true;
        s_->work.notify_all();
    }

    // Runs `job` after the owner's earlier ones and waits for it (finished, with its result), or gives up (pending:
    // it runs later and the changes are read from memory). full: the owner has too much waiting, nothing was taken.
    // on_caller: no thread may be waited for here, so the job runs on this one when nothing is ahead of it.
    Outcome submit(const std::string &owner, std::vector<Change> changes, std::function<Result()> job, bool on_caller = false)
    {
        return s_->submit(s_, owner, std::move(changes), std::move(job), on_caller);
    }

    // True while one of the owner's jobs was given up on and is not done.
    bool stalled(const std::string &owner) const
    {
        std::lock_guard<std::mutex> g(s_->lock);
        auto it = s_->streams.find(owner);
        return it != s_->streams.end() && it->second.stalled;
    }

    std::optional<View> view(const std::wstring &path) const
    {
        std::lock_guard<std::mutex> g(s_->lock);
        return s_->view(key_of(path));
    }

    // The names directly in `dir` that the jobs not done yet add to it or take from it.
    std::vector<Child> under(const std::wstring &dir) const
    {
        std::wstring prefix = key_of(dir);
        if (!prefix.empty() && prefix.back() != L'\\')
            prefix += L'\\';
        std::map<std::wstring, Child> found;
        std::lock_guard<std::mutex> g(s_->lock);
        for (auto &[owner, stream] : s_->streams)
            for (auto &op : stream.ops)
                for (auto &c : op.changes) {
                    std::wstring key = key_of(c.path);
                    if (key.compare(0, prefix.size(), prefix) != 0)
                        continue;
                    size_t cut = key.find(L'\\', prefix.size());
                    bool folder = cut != std::wstring::npos, gone = c.kind == Kind::remove;
                    if (folder && gone)
                        continue;
                    // The name as the caller spelt it: the part of the path at the same depth as in the key.
                    size_t depth = size_t(std::count(prefix.begin(), prefix.end(), L'\\')), at = 0, end = 0;
                    for (size_t i = 0; i <= depth; i++) {
                        at = c.path.find_first_not_of(L"\\/", end);
                        end = std::min(c.path.find_first_of(L"\\/", at), c.path.size());
                    }
                    std::wstring name = c.path.substr(at, end - at);
                    found[key.substr(prefix.size(), cut - prefix.size())] = {name, folder, gone};
                }
        std::vector<Child> out;
        for (auto &[key, child] : found)
            out.push_back(child);
        return out;
    }

    // For a reader that needs the file itself: waits at most ms, within the callers' shared allowance, and only while a
    // job for this file is not done. True when none is left.
    bool settle(const std::wstring &path, uint64_t ms) { return s_->settle(key_of(path), ms); }

    // The last wait, at exit: runs what can still run and returns how many jobs are left after at most ms. It never
    // blocks on the queue's lock, whose holder may already be gone. Only the first call waits.
    size_t close(uint64_t ms) { return s_->close(ms); }

private:
    using Clock = std::chrono::steady_clock;
    using Ms = std::chrono::milliseconds;

    struct Ticket {
        bool done = false, abandoned = false, refused = false;
        Result result;
    };

    struct Op {
        std::vector<Change> changes;
        std::function<Result()> job;
        std::shared_ptr<Ticket> ticket;
        std::wstring source;
        std::optional<uint64_t> limit;
        size_t bytes = 0;
    };

    struct Stream {
        std::deque<Op> ops;
        // The keys of files whose write was given up; cleared by a full write that lands.
        std::set<std::wstring> lost;
        // reported: the log has said that the front job is stuck.
        bool running = false, parked = false, stalled = false, said = false, reported = false;
        unsigned failures = 0, pause = 0;
        uint64_t order = 0, stamp = 0;
        size_t bytes = 0;
        Clock::time_point due, since;
    };

    struct Shared {
        Shared(Io i, Limits l) : io(std::move(i)), limits(l) {}

        Io io;
        const Limits limits;
        std::mutex lock;
        std::condition_variable work, done;
        std::map<std::string, Stream> streams;
        std::deque<std::pair<Clock::time_point, uint64_t>> waited;
        unsigned threads = 0, idle = 0;
        uint64_t order = 0, version = 0;
        bool stop = false, closing = false, closed = false;

        static std::string seconds(Clock::duration d)
        {
            char b[32];
            snprintf(b, sizeof b, "%.1f s", std::chrono::duration<double>(d).count());
            return b;
        }

        uint64_t allowance(uint64_t want)
        {
            auto now = Clock::now();
            while (!waited.empty() && now - waited.front().first >= Ms(limits.window_ms))
                waited.pop_front();
            uint64_t used = 0;
            for (auto &w : waited)
                used += w.second;
            return std::min<uint64_t>(want, used >= limits.window_total_ms ? 0 : limits.window_total_ms - used);
        }

        void charge(Clock::time_point from)
        {
            auto now = Clock::now();
            uint64_t ms = uint64_t(std::chrono::duration_cast<Ms>(now - from).count());
            if (ms >= limits.counted_ms)
                waited.emplace_back(now, ms);
        }

        void spawn(const std::shared_ptr<Shared> &self)
        {
            if (idle || threads >= limits.threads)
                return;
            std::thread([s = self] { s->loop(s); }).detach();
            threads++;
        }

        // The one line a stuck job gets, whether its caller gave up on it or had no time left to wait for it.
        std::string report(const std::string &owner, Stream &s, size_t bytes, Clock::duration after)
        {
            s.stalled = s.reported = true;
            return "[write] " + owner + ": a write of " + std::to_string(bytes) + " byte(s) is still not done after " +
                   seconds(after) + "; the game goes on and reads it from memory";
        }

        std::vector<std::string> overdue()
        {
            std::vector<std::string> lines;
            for (auto &[owner, s] : streams)
                if (s.running && !s.reported && Clock::now() - s.since >= Ms(limits.wait_ms))
                    lines.push_back(report(owner, s, s.ops.front().bytes, Clock::now() - s.since));
            return lines;
        }

        static bool only_removes(const std::vector<Change> &changes)
        {
            return !changes.empty() &&
                   std::all_of(changes.begin(), changes.end(), [](const Change &c) { return c.kind == Kind::remove; });
        }

        // True when a given-up file has no full write on the way.
        static bool unwritten(const Stream &s)
        {
            for (auto &key : s.lost) {
                bool coming = false;
                for (auto &op : s.ops)
                    for (auto &c : op.changes)
                        coming = coming || (c.kind == Kind::replace && key_of(c.path) == key);
                if (!coming)
                    return true;
            }
            return false;
        }

        static bool full_write_of(const Op &op, const std::wstring &key)
        {
            return op.changes.size() == 1 && op.changes[0].kind == Kind::replace && key_of(op.changes[0].path) == key;
        }

        // A newer full write of the file whose write is failing takes its place at the front, so what was given after
        // the failed one still comes after the file is written.
        static void take_over(Stream &s, Op newer)
        {
            s.bytes -= s.ops.front().bytes;
            s.ops.front() = std::move(newer);
            s.failures = s.pause = 0;
            s.parked = false;
            s.due = Clock::now();
        }

        static std::wstring write_key(const Op &op)
        {
            return op.changes.size() == 1 && op.changes[0].kind != Kind::remove ? key_of(op.changes[0].path) : std::wstring();
        }

        Outcome submit(const std::shared_ptr<Shared> &self, const std::string &owner, std::vector<Change> changes,
                       std::function<Result()> job, bool on_caller)
        {
            size_t bytes = 0;
            for (auto &c : changes)
                bytes += c.data ? c.data->size() : 0;

            std::unique_lock<std::mutex> g(lock);
            if (std::vector<std::string> late = overdue(); !late.empty()) {
                g.unlock();
                for (auto &line : late)
                    io.log(line);
                g.lock();
            }
            auto found = streams.find(owner);
            if (found != streams.end() && only_removes(changes) && unwritten(found->second))
                return {Outcome::refused, {}};
            if ((on_caller || closed) && (found == streams.end() || found->second.ops.empty())) {
                g.unlock();
                return {Outcome::finished, job()};
            }
            Stream &s = streams[owner];
            std::wstring rewrites;
            if (changes.size() == 1 && changes[0].kind == Kind::replace)
                rewrites = key_of(changes[0].path);
            bool takes_over = !rewrites.empty() && s.failures && !s.running && write_key(s.ops.front()) == rewrites;
            // A file written again while its last write still waits at the end of the stream needs only the new one.
            bool supersedes = false;
            if (!takes_over && changes.size() == 1 && changes[0].kind != Kind::append && s.ops.size() > (s.running ? 1u : 0u)) {
                const Op &last = s.ops.back();
                supersedes =
                    last.ticket->abandoned && last.changes.size() == 1 && key_of(last.changes[0].path) == key_of(changes[0].path);
            }
            size_t freed = takes_over ? s.ops.front().bytes : supersedes ? s.ops.back().bytes : 0;
            if (s.ops.size() > (takes_over || supersedes ? 1u : 0u) && s.bytes - freed + bytes > limits.bytes) {
                bool first = !s.said;
                s.said = true;
                g.unlock();
                if (first)
                    io.log("[write] " + owner + ": " + std::to_string(limits.bytes >> 20) +
                           " MiB are already waiting to be written; its writes are refused until there is room");
                return {Outcome::full, {}};
            }
            if (supersedes) {
                s.bytes -= freed;
                s.ops.pop_back();
                if (s.ops.empty()) {
                    s.failures = s.pause = 0;
                    s.parked = false;
                }
            }

            auto ticket = std::make_shared<Ticket>();
            Op op{std::move(changes), std::move(job), ticket, {}, std::nullopt, bytes};
            if (s.ops.empty()) {
                s.order = ++order;
                s.due = Clock::now();
            }
            s.bytes += bytes;
            if (takes_over)
                take_over(s, std::move(op));
            else
                s.ops.push_back(std::move(op));
            version++;
            if (s.parked) {
                s.parked = false;
                s.pause = 0;
                s.due = Clock::now();
            }
            spawn(self);
            work.notify_one();

            uint64_t budget = s.stalled || on_caller || closed ? 0 : std::max(allowance(limits.wait_ms), limits.min_wait_ms);
            if (!budget) {
                ticket->abandoned = true;
                return {Outcome::pending, {}};
            }
            auto from = Clock::now();
            auto ran = [&] { return ticket->done; };
            done.wait_until(g, from + Ms(budget), ran);
            // The writer started a little after this wait did: a full wait lasts until the job has had all of it.
            if (!ticket->done && budget == limits.wait_ms && s.running)
                done.wait_until(g, s.since + Ms(limits.wait_ms), ran);
            charge(from);
            if (ticket->done)
                return {ticket->refused ? Outcome::refused : Outcome::finished, std::move(ticket->result)};
            ticket->abandoned = true;
            if (!s.running || s.reported || Clock::now() - s.since < Ms(limits.wait_ms))
                return {Outcome::pending, {}};
            std::string line = report(owner, s, s.ops.front().bytes, Clock::now() - s.since);
            g.unlock();
            io.log(line);
            return {Outcome::pending, {}};
        }

        std::optional<View> view(const std::wstring &key) const
        {
            std::optional<View> v;
            for (auto &[owner, stream] : streams)
                for (auto &op : stream.ops)
                    for (auto &c : op.changes) {
                        if (key_of(c.path) != key)
                            continue;
                        bool first = !v;
                        if (first)
                            v.emplace();
                        if (c.kind == Kind::replace) {
                            *v = View{false, {}, {}, std::nullopt, {c.data}};
                        } else if (c.kind == Kind::remove) {
                            *v = View{true, {}, {}, std::nullopt, {}};
                        } else if (first) {
                            bool known = !op.source.empty();
                            *v = View{false, known ? op.source : c.path, known ? std::wstring() : c.from, op.limit, {c.data}};
                        } else {
                            v->gone = false;
                            v->tail.push_back(c.data);
                        }
                    }
            if (v)
                v->version = version;
            return v;
        }

        bool pending(const std::wstring &key) const
        {
            for (auto &[owner, stream] : streams)
                for (auto &op : stream.ops)
                    for (auto &c : op.changes)
                        if (key_of(c.path) == key)
                            return true;
            return false;
        }

        bool settle(const std::wstring &key, uint64_t ms)
        {
            std::unique_lock<std::mutex> g(lock);
            if (!pending(key))
                return true;
            uint64_t budget = allowance(ms);
            auto from = Clock::now();
            bool ran = done.wait_until(g, from + Ms(budget), [&] { return !pending(key); });
            charge(from);
            return ran;
        }

        size_t close(uint64_t ms)
        {
            auto deadline = Clock::now() + Ms(ms);
            bool first = true;
            std::vector<std::string> late;
            auto say = [&] {
                for (auto &line : late)
                    io.log(line);
            };
            for (;;) {
                std::unique_lock<std::mutex> g(lock, std::try_to_lock);
                if (g) {
                    if (closed)
                        return 0;
                    if (first) {
                        closing = true;
                        first = false;
                        for (auto &[owner, s] : streams) {
                            s.parked = false;
                            s.due = Clock::now();
                        }
                        work.notify_all();
                    }
                    size_t left = 0;
                    bool busy = false;
                    for (auto &[owner, s] : streams) {
                        left += s.ops.size();
                        busy = busy || s.running || (!s.ops.empty() && !s.parked);
                    }
                    if (!busy || Clock::now() >= deadline) {
                        closed = true;
                        late = overdue();
                        g.unlock();
                        say();
                        return left;
                    }
                } else if (Clock::now() >= deadline) {
                    return 1;
                }
                if (g)
                    g.unlock();
                std::this_thread::sleep_for(Ms(2));
            }
        }

        Stream *next(Clock::time_point now, std::optional<Clock::time_point> &wake, size_t &due, std::string &owner)
        {
            Stream *best = nullptr;
            due = 0;
            wake.reset();
            for (auto &[name, s] : streams) {
                if (s.ops.empty() || s.running || s.parked)
                    continue;
                if (s.due > now) {
                    if (!wake || s.due < *wake)
                        wake = s.due;
                    continue;
                }
                due++;
                if (!best || s.order < best->order) {
                    best = &s;
                    owner = name;
                }
            }
            return best;
        }

        void pop(Stream &s)
        {
            s.bytes -= s.ops.front().bytes;
            s.ops.pop_front();
            s.failures = s.pause = 0;
            if (s.ops.empty()) {
                s.stalled = false;
                s.said = false;
            }
        }

        // The front write is not going to land: later writes go on, later removals are dropped, not made.
        std::string give_up(const std::string &owner, Stream &s, const Result &result)
        {
            const Op &op = s.ops.front();
            std::string line = "[write] " + owner + ": gave up writing " + std::to_string(op.bytes) + " byte(s) (" + result.why +
                               "); its later writes go on";
            bool writes = false;
            for (auto &c : op.changes)
                if (c.kind != Kind::remove) {
                    s.lost.insert(key_of(c.path));
                    writes = true;
                }
            pop(s);
            if (!writes)
                return line;
            size_t dropped = 0;
            for (auto it = s.ops.begin(); it != s.ops.end();) {
                if (!only_removes(it->changes)) {
                    ++it;
                    continue;
                }
                it->ticket->done = it->ticket->refused = true;
                it = s.ops.erase(it);
                dropped++;
            }
            if (s.ops.empty())
                s.stalled = s.said = false;
            return line + (dropped ? " and " + std::to_string(dropped) + " later removal(s) are not made" : std::string());
        }

        void run(std::unique_lock<std::mutex> &g, const std::string &owner, Stream &s)
        {
            // Only this thread removes the front of a running stream, and a deque keeps it in place as others are added
            // behind it.
            Op &op = s.ops.front();
            s.running = true;
            s.reported = false;
            s.since = Clock::now();
            std::vector<std::string> lines;
            bool changed = false;
            if (s.failures) {
                std::wstring path = op.changes.front().path;
                g.unlock();
                uint64_t stamp = io.stamp(path);
                g.lock();
                changed = stamp != s.stamp;
            }
            if (changed) {
                lines.push_back("[write] " + owner + ": the file has changed on disk since a write of " +
                                std::to_string(op.bytes) + " byte(s) failed, so that old write is dropped");
                op.ticket->done = true;
                pop(s);
            } else {
                std::wstring source, path = op.changes.front().path, from = op.changes.front().from;
                bool appends = op.changes.front().kind == Kind::append;
                g.unlock();
                std::optional<uint64_t> size;
                if (appends) {
                    size = io.size(path);
                    source = size || from.empty() ? path : from;
                    if (source != path)
                        size = io.size(source);
                    g.lock();
                    op.source = source;
                    op.limit = size.value_or(0);
                    version++;
                    g.unlock();
                }
                Result result = op.job();
                uint64_t stamp = result.code ? io.stamp(path) : 0;
                g.lock();
                auto took = Clock::now() - s.since;
                if (!s.reported && took >= Ms(limits.wait_ms))
                    lines.push_back(report(owner, s, op.bytes, took));
                if (s.reported)
                    lines.push_back(
                        "[write] " + owner + ": a write of " + std::to_string(op.bytes) + " byte(s) that was waited for ended " +
                        (result.code ? "in an error (" + result.why + ")" : std::string("well")) + " after " + seconds(took));
                op.ticket->result = result;
                op.ticket->done = true;
                std::wstring key = write_key(op);
                auto newer = s.ops.end();
                if (result.code && op.ticket->abandoned && !key.empty())
                    for (auto it = s.ops.begin() + 1; it != s.ops.end(); ++it)
                        if (full_write_of(*it, key))
                            newer = it;
                if (!result.code) {
                    for (auto &c : op.changes)
                        if (c.kind == Kind::replace)
                            s.lost.erase(key_of(c.path));
                    pop(s);
                    s.due = Clock::now();
                } else if (!op.ticket->abandoned) {
                    pop(s);
                    s.due = Clock::now();
                } else if (newer != s.ops.end()) {
                    Op next = std::move(*newer);
                    s.ops.erase(newer);
                    take_over(s, std::move(next));
                } else if (result.retry && (closing || s.pause < limits.retry_ms.size())) {
                    s.stalled = true;
                    s.stamp = stamp;
                    if (!s.failures++)
                        lines.push_back("[write] " + owner + ": writing " + std::to_string(op.bytes) + " byte(s) failed (" +
                                        result.why + "); kept in memory and tried again");
                    if (closing)
                        s.parked = true;
                    else
                        s.due = Clock::now() + Ms(limits.retry_ms[s.pause++]);
                } else {
                    lines.push_back(give_up(owner, s, result));
                    s.due = Clock::now();
                }
            }
            s.running = false;
            s.order = ++order;
            version++;
            done.notify_all();
            if (!lines.empty()) {
                g.unlock();
                for (auto &line : lines)
                    io.log(line);
                g.lock();
            }
        }

        void loop(const std::shared_ptr<Shared> &self)
        {
            if (io.started)
                io.started();
            std::unique_lock<std::mutex> g(lock);
            while (!stop) {
                std::optional<Clock::time_point> wake;
                std::string owner;
                size_t due = 0;
                Stream *s = next(Clock::now(), wake, due, owner);
                if (!s) {
                    idle++;
                    if (wake)
                        work.wait_until(g, *wake);
                    else
                        work.wait(g);
                    idle--;
                    continue;
                }
                if (due > 1)
                    spawn(self);
                run(g, owner, *s);
            }
        }
    };

    std::shared_ptr<Shared> s_;
};

}
