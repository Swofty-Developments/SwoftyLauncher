#pragma once

#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>

// The pure parts of the GPU fence trace (d3d12/fence_trace.cpp): when it records, which fence each event, queue Signal
// and queue Wait named, and the section of a load-stall report. No heap: the report is written while the game is frozen.

namespace render::fence_trace {

inline constexpr const char *ENV = "SWOFTY_FENCE_TRACE";
inline constexpr const char *TAG = "[fence-trace] ";

// Records with frame generation on, unless another module hooks the same D3D12 entry points. SWOFTY_FENCE_TRACE=0 or 1
// decides over both.
inline bool wanted(const char *env, bool frame_gen, bool rival)
{
    if (env && (env[0] == '0' || env[0] == '1') && !env[1])
        return env[0] == '1';
    return frame_gen && !rival;
}

inline constexpr int kFrames = 4;

// The code that made a call: return addresses, the nearest first, 0 past the last.
struct Callers {
    uintptr_t at[kFrames] = {};
};

// `ret` and the frames that follow it in a captured stack; `ret` alone when the stack does not hold it.
inline Callers callers_from(uintptr_t ret, void *const *stack, int frames)
{
    Callers c{{ret}};
    for (int i = 0; i < frames; i++) {
        if (reinterpret_cast<uintptr_t>(stack[i]) != ret)
            continue;
        for (int k = 1; k < kFrames && i + k < frames; k++)
            c.at[k] = reinterpret_cast<uintptr_t>(stack[i + k]);
        break;
    }
    return c;
}

// Fixed room; the caller locks. A full table of events, fences or queues loses the one used longest ago, and a queue's
// history its oldest call.
class Table {
public:
    static constexpr int kFences = 512, kEvents = 64, kQueues = 32, kHistory = 24, kStacks = 4;
    // The type of a Signal from the CPU.
    static constexpr int kCpu = -1;

    struct Fence {
        int slot = -1;
        bool fresh = false;
    };

    Fence fence(uintptr_t at, uint64_t now)
    {
        int slot = find(at);
        if (slot >= 0) {
            records_[slot].used = now;
            return {slot, false};
        }
        return {take(at, now), true};
    }

    // A new fence at `at`, whatever was recorded for that address before.
    int created(uintptr_t at, uint64_t initial, uint32_t thread, const Callers &by, uint64_t now)
    {
        forget(at);
        int slot = take(at, now);
        Record &r = records_[slot];
        r.made = true;
        r.initial = initial;
        r.made_at = now;
        r.thread = thread;
        r.maker = by;
        return slot;
    }

    void forget(uintptr_t at)
    {
        for (int i = 0; i < kFences; i++)
            if (fences_[i] == at)
                clear(i);
    }

    void event(int slot, uintptr_t event, uint64_t value, uint32_t thread, uint64_t now)
    {
        if (slot < 0)
            return;
        Event &e = entry(events_, [&](const Event &o) { return o.slot == slot && o.event == event; });
        e = {slot, event, value, thread, now};
    }

    // For a call whose callers need a stack walk. True once for each queue and Signal or Wait of a fence, up to kStacks
    // of them: walk the stack and give it to stacked(). Otherwise `by` takes the stack kept for that pair, when it
    // starts at the same address.
    bool needs_stack(int slot, uintptr_t queue, bool wait, Callers &by)
    {
        if (slot < 0)
            return false;
        for (Stack &s : records_[slot].stacks) {
            if (!s.by.at[0]) {
                s = {queue, wait, by};
                return true;
            }
            if (s.queue == queue && s.wait == wait) {
                if (s.by.at[0] == by.at[0])
                    by = s.by;
                return false;
            }
        }
        return false;
    }
    // Which fence a slot holds: pass it to stacked() after the walk.
    uint32_t serial(int slot) const { return slot < 0 ? 0 : records_[slot].serial; }
    // False, with nothing kept, when the slot no longer holds that fence: it was released or dropped during the walk.
    bool stacked(int slot, uint32_t serial, uintptr_t queue, bool wait, const Callers &by)
    {
        if (slot < 0 || !fences_[slot] || records_[slot].serial != serial)
            return false;
        for (Stack &s : records_[slot].stacks)
            if (s.by.at[0] && s.queue == queue && s.wait == wait)
                s.by = by;
        return true;
    }

    // Queue 0 with type kCpu is a Signal from the CPU.
    void signal(int slot, uintptr_t queue, int type, uint64_t value, uint64_t now, const Callers &by = {})
    {
        call(slot, queue, type, value, now, by, false);
    }
    void queue_waits(int slot, uintptr_t queue, int type, uint64_t value, uint64_t now, const Callers &by = {})
    {
        call(slot, queue, type, value, now, by, true);
    }

    uintptr_t first_fence() const
    {
        for (uintptr_t f : fences_)
            if (f)
                return f;
        return 0;
    }

    // `waiting` is the handle the game window's thread waits on, 0 when none is known. `completed` reads a fence's value,
    // `name` writes the place of a code address.
    template <class Completed, class Name>
    size_t report(char *out, size_t cap, uintptr_t waiting, uint64_t now, Completed completed, Name name) const
    {
        Out o{out, cap};
        o.put("\n== GPU fences\n");
        if (!waiting)
            o.put("  the main thread's wait handle is not known\n");
        bool matched = false;
        for (const Event &e : events_) {
            if (!waiting || e.slot < 0 || e.event != waiting)
                continue;
            matched = true;
            uint64_t done = completed(fences_[e.slot]);
            o.put("  the main thread waits on handle 0x%llx: fence 0x%llx value %llu, completed %llu (%s), set %.1f s ago "
                  "by thread %u\n",
                  ull(waiting), ull(fences_[e.slot]), ull(e.value), ull(done), done < e.value ? "not reached" : "reached",
                  ago(now, e.at), unsigned(e.thread));
            origin(o, e.slot, now, name);
        }
        if (waiting && !matched)
            o.put("  the main thread waits on handle 0x%llx, which no recorded SetEventOnCompletion names\n", ull(waiting));
        bool unmet = false;
        auto not_met = [&](const Queue &q, int slot, uint64_t value, uint64_t at, const Callers &by) {
            uint64_t done = completed(fences_[slot]);
            if (done >= value)
                return;
            unmet = true;
            o.put("  queue wait not met: %s queue 0x%llx waits for fence 0x%llx value %llu, completed %llu, %.1f s ago",
                  kind(q.type), ull(q.at), ull(fences_[slot]), ull(value), ull(done), ago(now, at));
            from(o, by, name);
            o.put("\n");
            origin(o, slot, now, name);
        };
        for (const Queue &q : queues_)
            for (uint32_t i = first(q); i < q.count; i++) {
                const Op &op = q.ops[i % kHistory];
                if (op.wait && live(op) && !waits_later(q, i))
                    not_met(q, op.slot, op.value, op.at, op.by);
            }
        // A wait that newer calls pushed out of its queue's history is still on its fence's record.
        for (int slot = 0; slot < kFences; slot++) {
            const Last &w = records_[slot].wait;
            if (!fences_[slot] || !w.set)
                continue;
            const Queue *q = queue_at(w.queue);
            if (q && !holds_wait(*q, slot))
                not_met(*q, slot, w.value, w.at, w.by);
        }
        if (!unmet)
            o.put("  no recorded queue wait is unmet\n");
        bool named[kFences] = {};
        for (const Queue &q : queues_) {
            if (!q.count)
                continue;
            o.put("  %s queue 0x%llx, last %u of %u call(s), oldest first:\n", kind(q.type), ull(q.at),
                  unsigned(q.count - first(q)), unsigned(q.count));
            for (uint32_t i = first(q); i < q.count; i++) {
                const Op &op = q.ops[i % kHistory];
                o.put("    %s fence 0x%llx value %llu, ", op.wait ? "Wait" : "Signal", ull(op.fence), ull(op.value));
                if (live(op)) {
                    named[op.slot] = true;
                    o.put("completed %llu", ull(completed(op.fence)));
                } else
                    o.put("fence destroyed");
                o.put(", %.1f s ago", ago(now, op.at));
                from(o, op.by, name);
                o.put("\n");
            }
        }
        for (int slot = 0; slot < kFences; slot++) {
            if (!named[slot])
                continue;
            o.put("  fence 0x%llx, completed %llu:\n", ull(fences_[slot]), ull(completed(fences_[slot])));
            origin(o, slot, now, name);
        }
        return o.n;
    }

private:
    struct Event {
        int slot = -1;
        uintptr_t event = 0;
        uint64_t value = 0;
        uint32_t thread = 0;
        uint64_t at = 0;
    };
    struct Last {
        bool set = false;
        uintptr_t queue = 0;
        int type = 0;
        uint64_t value = 0, at = 0;
        Callers by;
    };
    struct Stack {
        uintptr_t queue = 0;
        bool wait = false;
        Callers by;
    };
    struct Record {
        uint32_t serial = 0;
        bool made = false;
        uint32_t thread = 0;
        uint64_t initial = 0, made_at = 0, used = 0;
        Callers maker;
        Last signal, wait;
        Stack stacks[kStacks];
    };
    struct Op {
        uintptr_t fence = 0;
        int slot = 0;
        uint32_t serial = 0;
        uint64_t value = 0, at = 0;
        Callers by;
        bool wait = false;
    };
    struct Queue {
        uintptr_t at = 0;
        int type = 0;
        uint32_t count = 0;
        uint64_t used = 0;
        Op ops[kHistory];
    };
    struct Out {
        char *b;
        size_t cap, n = 0;
        __attribute__((format(printf, 2, 3))) void put(const char *fmt, ...)
        {
            if (n + 1 >= cap)
                return;
            va_list args;
            va_start(args, fmt);
            int wrote = std::vsnprintf(b + n, cap - n, fmt, args);
            va_end(args);
            if (wrote > 0)
                n = size_t(wrote) < cap - n ? n + size_t(wrote) : cap - 1;
        }
    };

    static unsigned long long ull(uint64_t v) { return v; }
    static double ago(uint64_t now, uint64_t at) { return now > at ? double(now - at) / 1000 : 0; }
    // D3D12_COMMAND_LIST_TYPE.
    static const char *kind(int type) { return type == 0 ? "direct" : type == 2 ? "compute" : type == 3 ? "copy" : "other"; }

    // The entry that matches, else a free one, else the oldest.
    template <class Entry, size_t N, class Match> static Entry &entry(Entry (&all)[N], Match match)
    {
        Entry *take = &all[0];
        for (Entry &e : all) {
            if (match(e))
                return e;
            if (take->slot >= 0 && (e.slot < 0 || e.at < take->at))
                take = &e;
        }
        return *take;
    }

    int find(uintptr_t at) const
    {
        for (int i = 0; i < kFences; i++)
            if (fences_[i] == at)
                return i;
        return -1;
    }

    void clear(int slot)
    {
        fences_[slot] = 0;
        records_[slot] = {};
        for (Event &e : events_)
            if (e.slot == slot)
                e = {};
    }

    int take(uintptr_t at, uint64_t now)
    {
        int slot = find(0);
        if (slot < 0) {
            slot = 0;
            for (int i = 1; i < kFences; i++)
                if (records_[i].used < records_[slot].used)
                    slot = i;
            clear(slot);
        }
        fences_[slot] = at;
        records_[slot].serial = ++serials_;
        records_[slot].used = now;
        return slot;
    }

    void call(int slot, uintptr_t queue, int type, uint64_t value, uint64_t now, const Callers &by, bool wait)
    {
        if (slot < 0)
            return;
        Record &r = records_[slot];
        (wait ? r.wait : r.signal) = {true, queue, type, value, now, by};
        r.used = now;
        if (type == kCpu)
            return;
        Queue *q = &queues_[0];
        for (Queue &o : queues_) {
            if (o.count && o.at == queue) {
                q = &o;
                break;
            }
            if (q->count && (!o.count || o.used < q->used))
                q = &o;
        }
        if (q->at != queue)
            q->count = 0;
        q->at = queue;
        q->type = type;
        q->used = now;
        q->ops[q->count++ % kHistory] = {fences_[slot], slot, r.serial, value, now, by, wait};
    }

    static uint32_t first(const Queue &q) { return q.count > kHistory ? q.count - kHistory : 0; }
    bool live(const Op &op) const { return fences_[op.slot] == op.fence && records_[op.slot].serial == op.serial; }

    const Queue *queue_at(uintptr_t at) const
    {
        for (const Queue &q : queues_)
            if (q.count && q.at == at)
                return &q;
        return nullptr;
    }

    bool waits_later(const Queue &q, uint32_t from_index) const
    {
        const Op &op = q.ops[from_index % kHistory];
        for (uint32_t i = from_index + 1; i < q.count; i++) {
            const Op &o = q.ops[i % kHistory];
            if (o.wait && o.slot == op.slot && o.serial == op.serial)
                return true;
        }
        return false;
    }

    bool holds_wait(const Queue &q, int slot) const
    {
        for (uint32_t i = first(q); i < q.count; i++) {
            const Op &op = q.ops[i % kHistory];
            if (op.wait && op.slot == slot && live(op))
                return true;
        }
        return false;
    }

    template <class Name> static void from(Out &o, const Callers &by, Name name)
    {
        for (int i = 0; i < kFrames && by.at[i]; i++) {
            char place[96] = {};
            name(by.at[i], place, sizeof place);
            o.put("%s%s", i ? " <- " : ", from ", place);
        }
    }

    // Who made the fence and its last Signal.
    template <class Name> void origin(Out &o, int slot, uint64_t now, Name name) const
    {
        const Record &r = records_[slot];
        if (r.made) {
            o.put("    created with %llu by thread %u, %.1f s ago", ull(r.initial), unsigned(r.thread), ago(now, r.made_at));
            from(o, r.maker, name);
            o.put("\n");
        } else
            o.put("    its creation was not recorded\n");
        const Last &s = r.signal;
        if (!s.set) {
            o.put("    no Signal of that fence recorded\n");
            return;
        }
        if (s.type == kCpu)
            o.put("    last signalled from the CPU with %llu, %.1f s ago", ull(s.value), ago(now, s.at));
        else
            o.put("    last signalled by %s queue 0x%llx with %llu, %.1f s ago", kind(s.type), ull(s.queue), ull(s.value),
                  ago(now, s.at));
        from(o, s.by, name);
        o.put("\n");
    }

    uintptr_t fences_[kFences] = {};
    Record records_[kFences] = {};
    Event events_[kEvents] = {};
    Queue queues_[kQueues] = {};
    uint32_t serials_ = 0;
};

}
