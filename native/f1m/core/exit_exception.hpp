#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "crash.hpp"

// What the exit record says led to the exit: the last exceptions each thread raised and the last line it printed with
// OutputDebugString, kept in fixed slots and written only when that thread ends the process. The portable half; the
// handler that fills it is in exit_record_win.cpp. Noting takes no lock and allocates nothing.
namespace f1m::exit_record {

inline constexpr size_t THREADS = 64;
inline constexpr size_t KEPT = 2;
inline constexpr size_t RAISED_TEXT = 200;
inline constexpr uint64_t RECENT_MS = 5000;

struct Raised {
    uint32_t code = 0;
    // 0 read, 1 write, 8 execute; -1 when the exception carries no access.
    int access = -1;
    uint64_t address = 0;
    uint64_t target = 0;
    uint64_t at_ms = 0;
    // A C++ exception's type as the thrower names it, and what() of one from std::exception.
    char type[64] = {};
    char text[RAISED_TEXT] = {};
};

struct Slot {
    std::atomic<uint32_t> thread{0};
    Raised raised[KEPT];
    uint64_t said_ms = 0;
    char said[RAISED_TEXT] = {};
    uint64_t used_ms = 0;
};

// Exceptions that are only a way to talk to a debugger.
inline bool noise(uint32_t code) { return code == 0x406D1388 || code == 0x40080201 || code == 0x40080202 || code == 0x04242420; }

class Ring {
public:
    // The thread's slot, taking a free one or else the one unused the longest.
    Slot &slot(uint32_t thread, uint64_t now_ms)
    {
        Slot *oldest = &slots_[0];
        for (size_t i = 0; i < THREADS; i++) {
            Slot &s = slots_[(thread + i) % THREADS];
            uint32_t held = 0;
            if (s.thread.compare_exchange_strong(held, thread) || held == thread) {
                s.used_ms = now_ms;
                return s;
            }
            if (s.used_ms < oldest->used_ms)
                oldest = &s;
        }
        for (auto &r : oldest->raised)
            r = Raised{};
        oldest->said_ms = 0;
        oldest->said[0] = 0;
        oldest->used_ms = now_ms;
        oldest->thread.store(thread);
        return *oldest;
    }

    const Slot *find(uint32_t thread) const
    {
        for (const auto &s : slots_)
            if (s.thread.load() == thread)
                return &s;
        return nullptr;
    }

    void raised(uint32_t thread, const Raised &what)
    {
        Slot &s = slot(thread, what.at_ms);
        for (size_t i = KEPT - 1; i > 0; i--)
            s.raised[i] = s.raised[i - 1];
        s.raised[0] = what;
    }

private:
    Slot slots_[THREADS];
};

namespace detail {

inline char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
inline bool digit(char c) { return c >= '0' && c <= '9'; }
inline bool letter(char c) { return lower(c) >= 'a' && lower(c) <= 'z'; }
inline bool word(char c) { return letter(c) || digit(c) || c == '+' || c == '=' || c == '_' || c == '-'; }

inline bool starts(const char *at, const char *with)
{
    while (*with)
        if (lower(*at++) != lower(*with++))
            return false;
    return true;
}

struct Out {
    char *to;
    size_t cap;
    size_t len = 0;
    void ch(char c)
    {
        if (len + 1 < cap)
            to[len++] = c;
    }
    void str(const char *s)
    {
        while (*s)
            ch(*s++);
    }
};

} // namespace detail

// `in` fit to send with a log: one printable line without the given names (the Windows user and computer), the user
// folder of a path, long numbers (Steam ids), long token-like words, mail addresses, or anything after a word that
// introduces a secret. Returns the length written.
inline size_t mask(const char *in, char *out, size_t cap, const char *const *names, size_t count)
{
    using namespace detail;
    char text[RAISED_TEXT] = {};
    for (size_t i = 0; i + 1 < sizeof text && in[i]; i++)
        text[i] = in[i] >= 0x20 && in[i] < 0x7f && in[i] != '"' ? in[i] : ' ';
    Out o{out, cap};
    bool user_folder = false;
    for (size_t i = 0; text[i];) {
        const char *at = text + i;
        if (user_folder) {
            user_folder = false;
            size_t n = 0;
            while (at[n] && at[n] != '\\' && at[n] != '/')
                n++;
            if (n) {
                o.str("<user>");
                i += n;
                continue;
            }
        }
        bool done = false;
        for (size_t k = 0; k < count && !done; k++)
            if (names[k] && std::strlen(names[k]) >= 3 && starts(at, names[k])) {
                o.str("<user>");
                i += std::strlen(names[k]);
                done = true;
            }
        if (done)
            continue;
        if (starts(at, "users\\") || starts(at, "users/") || starts(at, "home\\") || starts(at, "home/")) {
            const size_t n = lower(*at) == 'u' ? 6 : 5;
            for (size_t k = 0; k < n; k++)
                o.ch(at[k]);
            i += n;
            user_folder = true;
            continue;
        }
        for (const char *secret :
             {"token", "ticket", "password", "passwd", "secret", "apikey", "api_key", "authorization", "bearer", "sessionid"}) {
            const size_t n = std::strlen(secret);
            if (!done && starts(at, secret) && (at[n] == '=' || at[n] == ':' || at[n] == ' ')) {
                o.str(secret);
                o.str(" <cut>");
                done = true;
            }
        }
        if (done)
            break;
        if (!word(*at)) {
            o.ch(*at);
            i++;
            continue;
        }
        size_t n = 0, digits = 0, letters = 0;
        while (word(at[n])) {
            digits += digit(at[n]);
            letters += letter(at[n]);
            n++;
        }
        size_t mail = n;
        while (word(at[mail]) || at[mail] == '.' || at[mail] == '@')
            mail++;
        if (std::memchr(at, '@', mail) && std::memchr(at, '.', mail)) {
            o.str("<mail>");
            i += mail;
            continue;
        }
        if (n >= 20 && digits >= 3 && letters) {
            o.str("<token>");
            i += n;
            continue;
        }
        for (size_t k = 0; k < n;) {
            size_t run = 0;
            while (k + run < n && digit(at[k + run]))
                run++;
            if (run >= 5) {
                o.str("<n>");
                k += run;
            } else {
                for (size_t j = 0; j < (run ? run : 1); j++)
                    o.ch(at[k + j]);
                k += run ? run : 1;
            }
        }
        i += n;
    }
    if (cap)
        out[o.len] = 0;
    return o.len;
}

// What `slot`'s thread raised and printed within RECENT_MS of `now_ms`, as the end of the exit line; `place` names the
// module of an address. Returns the length written, 0 when there is nothing recent.
inline size_t describe(const Slot &slot, uint64_t now_ms, void (*place)(uint64_t, crash::Place *), const char *const *names,
                       size_t count, char *out, size_t cap)
{
    size_t len = 0;
    auto add = [&](const char *fmt, auto... args) {
        const int n = std::snprintf(out + len, cap - len, fmt, args...);
        if (n > 0)
            len = len + static_cast<size_t>(n) < cap ? len + static_cast<size_t>(n) : cap - 1;
    };
    auto recent = [now_ms](uint64_t at) { return at && at <= now_ms && now_ms - at <= RECENT_MS; };
    if (cap)
        out[0] = 0;
    char safe[RAISED_TEXT];
    for (size_t i = 0; i < KEPT && cap; i++) {
        const Raised &r = slot.raised[i];
        if (!recent(r.at_ms))
            continue;
        crash::Place p;
        place(r.address, &p);
        add("%s 0x%08x at ", i ? "; before it" : "; this thread raised", r.code);
        if (p.base)
            add("%s+0x%llx", p.module, static_cast<unsigned long long>(p.address - p.base));
        else
            add("unmapped 0x%llx", static_cast<unsigned long long>(r.address));
        if (r.access >= 0)
            add(" %s 0x%llx",
                r.access == 0   ? "reading"
                : r.access == 1 ? "writing"
                                : "executing",
                static_cast<unsigned long long>(r.target));
        // A type name is from the program itself and is full of '@', so it is made printable and not masked.
        if (r.type[0]) {
            size_t k = 0;
            for (; k + 1 < sizeof r.type && r.type[k]; k++)
                safe[k] = r.type[k] > 0x20 && r.type[k] < 0x7f && r.type[k] != '"' ? r.type[k] : '?';
            safe[k] = 0;
            add(" (C++ %s)", safe);
        }
        if (r.text[0]) {
            mask(r.text, safe, sizeof safe, names, count);
            add(" \"%s\"", safe);
        }
        add(" %llu ms before", static_cast<unsigned long long>(now_ms - r.at_ms));
    }
    if (cap && recent(slot.said_ms)) {
        mask(slot.said, safe, sizeof safe, names, count);
        add("; it printed \"%s\" %llu ms before", safe, static_cast<unsigned long long>(now_ms - slot.said_ms));
    }
    return len;
}

} // namespace f1m::exit_record
