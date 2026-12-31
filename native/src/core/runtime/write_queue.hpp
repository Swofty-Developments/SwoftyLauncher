#pragma once

#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cwctype>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

// Files written on threads of their own, so a disk or a filter driver that never comes back from a write or a rename
// holds up one of those threads and never the caller. replace, append and remove only take the operation; look and
// under tell what the file will hold, so the caller reads its own write at once. A file has at most one operation
// running and one waiting: a later one replaces or extends the waiting one, so an older one never lands after it. A
// running write can't be taken back, so other files get another thread. An operation that fails keeps its content and
// is tried again after each pause, then on the file's next operation and at the last flush. No Windows calls, so the
// unit test runs on the host.
namespace runtime::write_queue {

enum class Kind { replace, append, remove };

// Io::run's answer for a folder that was removed or renamed: the operation is dropped, not tried again.
constexpr uint32_t FOLDER_GONE = 0xffffffffu;

struct Io {
    // Does one operation on disk; 0 when it worked, else an error code. floor: the length of the folder part of path
    // that must already exist (0: every folder may be made). A failed append leaves the file as it was.
    std::function<uint32_t(const std::wstring &path, Kind kind, const std::string &data, size_t floor)> run;
    std::function<void(const std::string &line)> log;
};

struct Limits {
    unsigned threads = 3;
    uint64_t slow_ms = 1000;
    std::array<uint64_t, 3> retry_ms = {1000, 5000, 30000};
    // The bytes waiting or being written past which another write is refused. A queue with nothing in it takes one
    // write of any size.
    size_t bytes = size_t(32) << 20;
};

// What a file with an operation not on disk yet holds: gone, or `tail` after the first *base bytes of the file on
// disk (no base: `tail` is all of it).
struct View {
    bool gone = false;
    std::optional<uint64_t> base;
    std::string tail;
};

struct Child {
    std::wstring name;
    bool folder = false, gone = false;
};

inline std::wstring key_of(std::wstring path)
{
    for (wchar_t &c : path)
        c = c == L'/' ? L'\\' : wchar_t(std::towlower(wint_t(c)));
    return path;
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

    // False: the queue is full (Limits::bytes) and the write was not taken. capped false: taken whatever is waiting.
    bool replace(const std::wstring &path, const std::string &owner, std::string data, size_t floor = 0, bool capped = true)
    {
        return s_->take(s_, path, owner, {Kind::replace, std::move(data), floor}, 0, capped);
    }
    // disk_size: the size of the file on disk now, 0 when it is missing. Only used while nothing is waiting for it.
    bool append(const std::wstring &path, const std::string &owner, std::string data, uint64_t disk_size, size_t floor = 0)
    {
        return s_->take(s_, path, owner, {Kind::append, std::move(data), floor}, disk_size, true);
    }
    void remove(const std::wstring &path, const std::string &owner, size_t floor = 0)
    {
        s_->take(s_, path, owner, {Kind::remove, {}, floor}, 0, false);
    }

    std::optional<View> look(const std::wstring &path) const
    {
        std::lock_guard<std::mutex> g(s_->lock);
        auto it = s_->files.find(key_of(path));
        if (it == s_->files.end())
            return std::nullopt;
        return it->second.view;
    }

    // The names directly in `dir` (ending in a backslash) that the files not on disk yet add to it or take from it.
    std::vector<Child> under(const std::wstring &dir) const
    {
        std::wstring prefix = key_of(dir);
        std::vector<Child> out;
        std::lock_guard<std::mutex> g(s_->lock);
        for (auto it = s_->files.lower_bound(prefix); it != s_->files.end(); ++it) {
            if (it->first.compare(0, prefix.size(), prefix) != 0)
                break;
            std::wstring rest = it->second.path.substr(prefix.size());
            size_t cut = rest.find_first_of(L"\\/");
            Child c{rest.substr(0, cut), cut != std::wstring::npos, it->second.view.gone};
            if (!(c.folder && c.gone))
                out.push_back(std::move(c));
        }
        return out;
    }

    // Tries every operation now and waits at most ms; returns the files still not written.
    size_t flush(uint64_t ms)
    {
        std::unique_lock<std::mutex> g(s_->lock);
        s_->report_slow();
        s_->flushing++;
        for (auto &[key, f] : s_->files) {
            f.parked = false;
            f.due = Clock::now();
        }
        s_->work.notify_all();
        s_->done.wait_for(g, std::chrono::milliseconds(ms), [&] { return !s_->busy(); });
        s_->flushing--;
        s_->report_slow();
        size_t left = 0;
        for (auto &[key, f] : s_->files)
            left += f.waiting || f.running;
        return left;
    }

    // The last flush, at exit, where the threads end soon after: later operations run on the caller. Only the first
    // call waits.
    size_t close(uint64_t ms)
    {
        {
            std::lock_guard<std::mutex> g(s_->lock);
            if (s_->closed)
                return 0;
        }
        size_t left = flush(ms);
        std::lock_guard<std::mutex> g(s_->lock);
        s_->closed = true;
        return left;
    }

private:
    using Clock = std::chrono::steady_clock;

    struct Op {
        Kind kind;
        std::string data;
        size_t floor = 0;
    };

    static Op after(Op older, Op newer)
    {
        if (newer.kind != Kind::append)
            return newer;
        if (older.kind == Kind::remove)
            return {Kind::replace, std::move(newer.data), newer.floor};
        older.data += newer.data;
        return older;
    }

    struct File {
        std::wstring path;
        std::string owner;
        View view;
        std::optional<Op> waiting;
        bool running = false, parked = false, reported = false;
        unsigned failures = 0, pause = 0;
        uint64_t order = 0;
        Clock::time_point due, since;
        size_t size = 0;
    };

    struct Shared {
        Shared(Io i, Limits l) : io(std::move(i)), limits(l) {}

        Io io;
        const Limits limits;
        std::mutex lock;
        std::condition_variable work, done;
        std::map<std::wstring, File> files;
        unsigned threads = 0, idle = 0, flushing = 0;
        uint64_t order = 0;
        bool stop = false, closed = false, full = false;

        bool busy() const
        {
            for (auto &[key, f] : files)
                if (f.running || (f.waiting && !f.parked))
                    return true;
            return false;
        }

        void say(const File &f, const std::string &what) const { io.log("[write] " + f.owner + ": " + what); }

        static std::string seconds(Clock::duration d)
        {
            char b[32];
            snprintf(b, sizeof b, "%.1f s", std::chrono::duration<double>(d).count());
            return b;
        }

        void report_slow()
        {
            auto now = Clock::now();
            for (auto &[key, f] : files)
                if (f.running && !f.reported && now - f.since >= std::chrono::milliseconds(limits.slow_ms)) {
                    f.reported = true;
                    say(f, "writing " + std::to_string(f.size) + " byte(s) is still not done after " + seconds(now - f.since));
                }
        }

        bool fits(const std::wstring &key, const Op &op)
        {
            size_t held = 0;
            for (auto &[k, f] : files) {
                if (f.running)
                    held += f.size;
                if (f.waiting && !(k == key && op.kind == Kind::replace))
                    held += f.waiting->data.size();
            }
            return !held || held + op.data.size() <= limits.bytes;
        }

        void spawn(const std::shared_ptr<Shared> &self)
        {
            if (idle || threads >= limits.threads)
                return;
            std::thread([s = self] { s->loop(s); }).detach();
            threads++;
        }

        bool take(const std::shared_ptr<Shared> &self, const std::wstring &path, const std::string &owner, Op op,
                  uint64_t disk_size, bool capped)
        {
            std::unique_lock<std::mutex> g(lock);
            report_slow();
            std::wstring key = key_of(path);
            if (capped && !fits(key, op)) {
                if (!full)
                    io.log("[write] " + owner + ": " + std::to_string(limits.bytes >> 20) +
                           " MiB are already waiting to be written; writes are refused until there is room");
                full = true;
                return false;
            }
            if (capped)
                full = false;
            auto [it, fresh] = files.try_emplace(key);
            File &f = it->second;
            f.path = path;
            f.owner = owner;

            if (op.kind == Kind::replace) {
                f.view = {false, std::nullopt, op.data};
            } else if (op.kind == Kind::remove) {
                f.view = {true, std::nullopt, {}};
            } else if (fresh) {
                f.view = {false, disk_size, op.data};
            } else {
                f.view.gone = false;
                f.view.tail += op.data;
            }

            if (f.waiting)
                f.waiting = after(std::move(*f.waiting), std::move(op));
            else
                f.waiting = std::move(op);
            if (fresh)
                f.order = ++order;
            if (fresh || f.parked || !f.failures) {
                f.parked = false;
                f.pause = 0;
                f.due = Clock::now();
            }

            if (closed) {
                if (!f.running)
                    run(g, key);
                return true;
            }
            spawn(self);
            work.notify_one();
            return true;
        }

        std::map<std::wstring, File>::iterator next(Clock::time_point now, std::optional<Clock::time_point> &wake, size_t &due)
        {
            auto best = files.end();
            due = 0;
            wake.reset();
            for (auto it = files.begin(); it != files.end(); ++it) {
                File &f = it->second;
                if (!f.waiting || f.running || f.parked)
                    continue;
                if (f.due > now) {
                    if (!wake || f.due < *wake)
                        wake = f.due;
                    continue;
                }
                due++;
                if (best == files.end() || f.order < best->second.order)
                    best = it;
            }
            return best;
        }

        void run(std::unique_lock<std::mutex> &g, const std::wstring &key)
        {
            File &f = files.at(key);
            Op op = std::move(*f.waiting);
            f.waiting.reset();
            f.running = true;
            f.reported = false;
            f.since = Clock::now();
            f.size = op.data.size();
            std::wstring path = f.path;
            g.unlock();
            uint32_t error = io.run(path, op.kind, op.data, op.floor);
            g.lock();
            f.running = false;
            f.order = ++order;
            auto took = Clock::now() - f.since;
            if (!f.reported && took >= std::chrono::milliseconds(limits.slow_ms))
                say(f, "writing " + std::to_string(op.data.size()) + " byte(s) took " + seconds(took));
            if (error == FOLDER_GONE) {
                say(f,
                    "its folder was removed or renamed, so a waiting write of " + std::to_string(f.size) + " byte(s) is dropped");
                files.erase(key);
            } else if (error) {
                if (!f.failures++) {
                    std::string what =
                        op.kind == Kind::remove ? "removing a file" : "writing " + std::to_string(op.data.size()) + " byte(s)";
                    say(f, what + " failed (error " + std::to_string(error) + "); kept in memory and tried again");
                }
                if (f.waiting)
                    f.waiting = after(std::move(op), std::move(*f.waiting));
                else
                    f.waiting = std::move(op);
                if (flushing || closed || f.pause >= limits.retry_ms.size())
                    f.parked = true;
                else
                    f.due = Clock::now() + std::chrono::milliseconds(limits.retry_ms[f.pause++]);
            } else {
                if (f.failures)
                    say(f, "written after " + std::to_string(f.failures) + " failed tries");
                f.failures = f.pause = 0;
                if (op.kind == Kind::append && f.view.base) {
                    *f.view.base += op.data.size();
                    f.view.tail.erase(0, op.data.size());
                }
                if (f.waiting)
                    f.due = Clock::now();
                else
                    files.erase(key);
            }
            done.notify_all();
        }

        void loop(const std::shared_ptr<Shared> &self)
        {
            std::unique_lock<std::mutex> g(lock);
            while (!stop) {
                std::optional<Clock::time_point> wake;
                size_t due = 0;
                auto it = next(Clock::now(), wake, due);
                if (it == files.end()) {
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
                std::wstring key = it->first;
                run(g, key);
            }
        }
    };

    std::shared_ptr<Shared> s_;
};

}
