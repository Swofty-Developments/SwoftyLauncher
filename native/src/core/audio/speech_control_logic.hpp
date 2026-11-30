#pragma once
#include <swofty/systems/speech.hpp>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

// Speech control (std lib speech, swofty/systems/speech.hpp): the mutes an addon holds on the game's voice lines, the
// lines the core says through the game's own speech system, and the reads that find a speech event in the game's
// event table. Pure: speech.cpp feeds it from the Game_SpeechSystem_PostLine wrap, the SwoftyCoreSpeech table and the
// flow tick.
//
// The game's speech system keeps its events in a hash map at speech+0x6e8 (the Game_SpeechSystem event poster,
// 0x140a34790 on the KB build): +0x6e8 the hash multiplier, +0x6f0 the slot array (8-byte pointers to records whose
// first qword is the key, fnv1a-64 of the lowercased event name), +0x6f8 the end of the slots and the start of their
// probe-distance bytes, +0x708 the slot mask, +0x718 the distance step and +0x71c its shift. A record's variants are
// 16-byte {u64 item, u8 flags} entries from +0x10 to +0x18; +0x30 is the index of the variant the event said last and
// +0x38 a byte that walks the list backwards. The poster picks the next variant from that index (wrapping) whose
// flags have bit 2, so writing the index just before a request makes the game say the variant after it. A variant's
// item indexes the speech system's 0x88-byte item table at speech+0x728 (count +0x7cc), the table the line's +0x80
// index reads its speaker from: item +0x18 is the line's subtitle stem (char *).

namespace swofty_core::speech_control {

namespace sp = swofty::speech;

inline constexpr uintptr_t EVENT_MULT = 0x6e8, EVENT_SLOTS = 0x6f0, EVENT_META = 0x6f8, EVENT_MASK = 0x708,
                           EVENT_STEP = 0x718, EVENT_SHIFT = 0x71c;
inline constexpr uintptr_t RECORD_VARIANTS = 0x10, RECORD_VARIANTS_END = 0x18, RECORD_INDEX = 0x30, RECORD_BACKWARDS = 0x38;
inline constexpr uintptr_t VARIANT_STRIDE = 0x10, VARIANT_FLAGS = 8;
inline constexpr uintptr_t ITEMS = 0x728, ITEM_COUNT = 0x7cc, ITEM_STRIDE = 0x88, ITEM_STEM = 0x18;
inline constexpr uint8_t VARIANT_SAYABLE = 2;
inline constexpr uint32_t MAX_PROBE = 256;
inline constexpr size_t MAX_VARIANTS = 512;
inline constexpr uint32_t STATE_PLAYING = 6, STATE_WWISE_ENDED = 8;
inline constexpr double RETIRE_SECONDS = 3.0, SAID_SECONDS = 8.0;
inline constexpr size_t OURS_IDS = 64, MAX_RETIRE = 32;

inline uint64_t event_key(std::string_view name)
{
    uint64_t h = 0xcbf29ce484222325ull;
    for (char c : name) {
        uint8_t b = uint8_t(c);
        if (b >= 'A' && b <= 'Z')
            b = uint8_t(b + 0x20);
        h = (h ^ b) * 0x100000001b3ull;
    }
    return h;
}

inline bool name_ok(std::string_view s)
{
    if (s.empty() || s.size() >= SWOFTY_SPEECH_NAME_BYTES)
        return false;
    for (char c : s) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok)
            return false;
    }
    return true;
}

// One request to the game's speech system: an event, and the variant to say (-1: the game picks).
struct Part {
    std::string event;
    int variant = -1;
    bool operator==(const Part &) const = default;
};

// "event#index" names a variant; any other name is an event or a stem, resolved by the caller.
inline bool parse_part(std::string_view s, Part &out)
{
    size_t hash = s.find('#');
    if (hash == std::string_view::npos) {
        if (!name_ok(s))
            return false;
        out = Part{std::string(s), -1};
        return true;
    }
    std::string_view ev = s.substr(0, hash), ix = s.substr(hash + 1);
    if (!name_ok(ev) || ix.empty() || ix.size() > 3)
        return false;
    int v = 0;
    for (char c : ix) {
        if (c < '0' || c > '9')
            return false;
        v = v * 10 + (c - '0');
    }
    out = Part{std::string(ev), v};
    return true;
}

inline std::string two(unsigned n)
{
    char b[8];
    std::snprintf(b, sizeof b, "%02u", n % 100);
    return b;
}

// The fragments the game's engineer says for a value, in its own order and with its own fragment events (from its
// speech events and subtitles: eng_time_s_NN / eng_time_s_0N_nozero for whole seconds, eng_time_t_s_D for ".D
// seconds", eng_time_m_M variant 1 "M minutes" with eng_time_sb_SS "and SS" past a minute, and for a lap time
// eng_time_m_M variant 0, eng_time_s_SS and eng_time_t_D). False for a value the game has no fragments for.
inline bool compose(uint32_t kind, double value, std::vector<Part> &out)
{
    if (!std::isfinite(value) || value < 0)
        return false;
    if (kind == SWOFTY_SPEECH_NUMBER) {
        double r = std::round(value);
        if (std::fabs(r - value) > 1e-6 || r > 59)
            return false;
        unsigned n = unsigned(r);
        out.push_back({n < 10 ? "eng_time_s_" + two(n) + "_nozero" : "eng_time_s_" + two(n), -1});
        return true;
    }
    if (kind != SWOFTY_SPEECH_SECONDS && kind != SWOFTY_SPEECH_LAPTIME)
        return false;
    double tr = std::round(value * 10.0);
    if (tr >= 2400)
        return false;
    unsigned t = unsigned(tr), d = t % 10;
    if (kind == SWOFTY_SPEECH_LAPTIME) {
        if (t < 600)
            return false;
        unsigned m = t / 600, ss = (t % 600) / 10;
        out.push_back({"eng_time_m_" + std::to_string(m), 0});
        out.push_back({"eng_time_s_" + two(ss), -1});
        out.push_back({"eng_time_t_" + std::to_string(d), -1});
        return true;
    }
    if (t < 10) {
        out.push_back({"eng_time_t_s_" + std::to_string(d), -1});
        return true;
    }
    if (t < 600) {
        unsigned i = t / 10;
        out.push_back({i < 10 ? "eng_time_s_" + two(i) + "_nozero" : "eng_time_s_" + two(i), -1});
        out.push_back({"eng_time_t_s_" + std::to_string(d), -1});
        return true;
    }
    unsigned m = t / 600, ss = (t % 600) / 10;
    if (!ss)
        return false;
    out.push_back({"eng_time_m_" + std::to_string(m), 1});
    out.push_back({"eng_time_sb_" + two(ss), -1});
    out.push_back({"eng_time_t_s_" + std::to_string(d), -1});
    return true;
}

// The record of an event in the game's event table, found the way the game's poster probes it; 0 when it is not
// there. rd(address, value&) -> bool is a guarded read.
template <class Rd> uintptr_t find_event(Rd &&rd, uintptr_t speech, uint64_t key)
{
    uint64_t mult = 0, mask = 0;
    uintptr_t slots = 0, meta = 0;
    int32_t step = 0;
    uint8_t shift = 0;
    if (!speech || !rd(speech + EVENT_MULT, mult) || !rd(speech + EVENT_SLOTS, slots) || !rd(speech + EVENT_META, meta) ||
        !rd(speech + EVENT_MASK, mask) || !rd(speech + EVENT_STEP, step) || !rd(speech + EVENT_SHIFT, shift) || !slots ||
        !meta || meta <= slots || shift > 63)
        return 0;
    uint64_t h = key * mult;
    h = (h >> 33) ^ h;
    uint32_t want = uint32_t(step) + ((uint32_t(h) & 0x1f) >> shift);
    uint64_t idx = (h >> 5) & mask;
    uint64_t count = (meta - slots) / 8;
    for (uint32_t probe = 0; probe < MAX_PROBE && idx < count; probe++, idx++, want += uint32_t(step)) {
        uint8_t dist = 0;
        if (!rd(meta + idx, dist) || want > dist)
            return 0;
        if (want != dist)
            continue;
        uintptr_t record = 0;
        uint64_t k = 0;
        if (rd(slots + idx * 8, record) && record && rd(record, k) && k == key)
            return record;
    }
    return 0;
}

struct Variants {
    uintptr_t begin = 0;
    size_t count = 0;
};

template <class Rd> Variants variants(Rd &&rd, uintptr_t record)
{
    uintptr_t b = 0, e = 0;
    if (!record || !rd(record + RECORD_VARIANTS, b) || !rd(record + RECORD_VARIANTS_END, e) || !b || e < b ||
        (e - b) % VARIANT_STRIDE || (e - b) / VARIANT_STRIDE > MAX_VARIANTS)
        return {};
    return {b, size_t((e - b) / VARIANT_STRIDE)};
}

// The index to write at record+0x30 so that the game's next pick of an n-variant event lands on `want`.
inline uint64_t index_before(uint64_t want, size_t n, bool backwards)
{
    if (n < 2)
        return want;
    return backwards ? (want + 1) % n : (want + n - 1) % n;
}

inline bool prefix(std::string_view s, std::string_view p) { return s.size() >= p.size() && s.substr(0, p.size()) == p; }

// The event a stem's own name suggests: the stem less its variant suffix ("eng_gap_ahd_03" -> "eng_gap_ahd",
// "eng_time_laplast_02b" -> "eng_time_laplast"); empty when it has none.
inline std::string_view stem_event(std::string_view stem)
{
    size_t end = stem.size();
    if (end && stem[end - 1] >= 'a' && stem[end - 1] <= 'z')
        end--;
    size_t digits = end;
    while (digits && stem[digits - 1] >= '0' && stem[digits - 1] <= '9')
        digits--;
    if (digits == end || !digits || stem[digits - 1] != '_')
        return {};
    return stem.substr(0, digits - 1);
}

template <class Rd> bool sayable(Rd &&rd, uintptr_t record, int variant)
{
    Variants v = variants(rd, record);
    uint8_t flags = 0;
    return variant >= 0 && size_t(variant) < v.count && rd(v.begin + size_t(variant) * VARIANT_STRIDE + VARIANT_FLAGS, flags) &&
           (flags & VARIANT_SAYABLE);
}

// The stem of the speech system's item `item` (a variant's u64), empty when it cannot be read.
template <class Rd, class Str> std::string item_stem(Rd &&rd, Str &&str, uintptr_t speech, uint64_t item)
{
    uintptr_t table = 0, stem = 0;
    uint32_t count = 0;
    std::string out;
    if (rd(speech + ITEMS, table) && table && rd(speech + ITEM_COUNT, count) && item < count &&
        rd(table + uintptr_t(item) * ITEM_STRIDE + ITEM_STEM, stem) && stem)
        str(stem, out, sp::STEM_CHARS - 1);
    return out;
}

inline bool same_name(std::string_view a, std::string_view b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); i++) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z')
            x = char(x + 0x20);
        if (y >= 'A' && y <= 'Z')
            y = char(y + 0x20);
        if (x != y)
            return false;
    }
    return true;
}

// What to request for a stem or an "event#index": the event and the variant. A bare stem is an event of that name,
// or a variant (whose item's stem it is) of the event its name suggests. False when the game's table has neither.
// rd(address, value&) and str(address, std::string&, max) are guarded reads.
template <class Rd, class Str> bool resolve(Rd &&rd, Str &&str, uintptr_t speech, std::string_view text, Part &out)
{
    Part p;
    if (!parse_part(text, p))
        return false;
    if (p.variant >= 0) {
        uintptr_t rec = find_event(rd, speech, event_key(p.event));
        if (!rec || !sayable(rd, rec, p.variant))
            return false;
        out = p;
        return true;
    }
    std::string_view candidates[2] = {text, stem_event(text)};
    for (std::string_view c : candidates) {
        if (c.empty())
            continue;
        uintptr_t rec = find_event(rd, speech, event_key(c));
        if (!rec)
            continue;
        Variants v = variants(rd, rec);
        for (size_t i = 0; i < v.count; i++) {
            uint64_t item = 0;
            if (rd(v.begin + i * VARIANT_STRIDE, item) && same_name(item_stem(rd, str, speech, item), text)) {
                out = Part{std::string(c), v.count > 1 ? int(i) : -1};
                return true;
            }
        }
        if (c.data() == text.data() && c.size() == text.size() && v.count) {
            out = Part{std::string(c), -1};
            return true;
        }
    }
    return false;
}

inline std::string lowered(std::string_view s)
{
    std::string o(s);
    for (char &c : o)
        if (c >= 'A' && c <= 'Z')
            c = char(c + 0x20);
    return o;
}

// The line a speech event said: its request's event key (the request holds the line at +0xe8 and the key at +0xd0,
// so the key sits 0x18 before the line) is the event's, or its stem is the event's name or the name and a variant
// suffix.
inline bool from_event(std::string_view event, std::string_view stem, uint64_t request_key)
{
    if (request_key && request_key == event_key(event))
        return true;
    std::string st = lowered(stem), ev = lowered(event);
    return !st.empty() && (st == ev || stem_event(st) == ev);
}

// The mutes the addons hold. A speaker mute holds a line whose speaker starts with the mute's speaker and whose
// category matches; an event mute holds the lines of that speech event.
class Mutes {
public:
    int add(std::string_view addon, std::string_view speaker, uint8_t category)
    {
        if (!name_ok(speaker) || speaker.size() >= sp::SPEAKER_CHARS)
            return SWOFTY_SPEECH_BAD;
        return put(Mute{std::string(addon), std::string(speaker), category, false});
    }

    int add_event(std::string_view addon, std::string_view event)
    {
        if (!name_ok(event))
            return SWOFTY_SPEECH_BAD;
        return put(Mute{std::string(addon), lowered(event), 0, true});
    }

    int remove(std::string_view addon, std::string_view speaker, uint8_t category)
    {
        return take(Mute{std::string(addon), std::string(speaker), category, false});
    }

    int remove_event(std::string_view addon, std::string_view event)
    {
        return take(Mute{std::string(addon), lowered(event), 0, true});
    }

    bool any() const { return on_.load(std::memory_order_acquire); }

    bool muted(std::string_view speaker, uint8_t category, std::string_view stem = {}, uint64_t request_key = 0) const
    {
        if (!any())
            return false;
        std::lock_guard<std::mutex> g(lock_);
        for (const Mute &m : mutes_) {
            if (m.event ? from_event(m.name, stem, request_key)
                        : !speaker.empty() && prefix(speaker, m.name) &&
                              (m.category == SWOFTY_SPEECH_ANY_CATEGORY || m.category == category))
                return true;
        }
        return false;
    }

    size_t size() const
    {
        std::lock_guard<std::mutex> g(lock_);
        return mutes_.size();
    }

private:
    struct Mute {
        std::string addon, name;
        uint8_t category;
        bool event;
        bool same(const Mute &o) const { return addon == o.addon && name == o.name && category == o.category && event == o.event; }
    };

    int put(Mute m)
    {
        std::lock_guard<std::mutex> g(lock_);
        size_t held = 0;
        for (const Mute &x : mutes_) {
            if (x.same(m))
                return SWOFTY_SPEECH_OK;
            held += x.addon == m.addon;
        }
        if (held >= SWOFTY_SPEECH_MUTES)
            return SWOFTY_SPEECH_FULL;
        mutes_.push_back(std::move(m));
        on_.store(true, std::memory_order_release);
        return SWOFTY_SPEECH_OK;
    }

    int take(const Mute &m)
    {
        std::lock_guard<std::mutex> g(lock_);
        for (auto it = mutes_.begin(); it != mutes_.end(); ++it)
            if (it->same(m)) {
                mutes_.erase(it);
                on_.store(!mutes_.empty(), std::memory_order_release);
                return SWOFTY_SPEECH_OK;
            }
        return SWOFTY_SPEECH_UNKNOWN;
    }

    mutable std::mutex lock_;
    std::vector<Mute> mutes_;
    std::atomic<bool> on_{false};
};

// The lines the core said for an addon, which no mute holds back: the ids the game handed back for them, and until
// the game posts them, their events (a line's stem is its event's name, or the name and a variant suffix).
class Ours {
public:
    // Before the request: the game may post the line before the request call returns.
    void expect(std::string_view event, double now)
    {
        std::lock_guard<std::mutex> g(lock_);
        prune(now);
        pending_.push_back({std::string(event), now + SAID_SECONDS});
    }

    void said(uint32_t id)
    {
        std::lock_guard<std::mutex> g(lock_);
        if (id)
            remember(id);
    }

    bool exempt(uint32_t id, std::string_view stem, double now)
    {
        std::lock_guard<std::mutex> g(lock_);
        for (uint32_t i : ids_)
            if (i && i == id)
                return true;
        prune(now);
        for (auto it = pending_.begin(); it != pending_.end(); ++it)
            if (!stem.empty() && prefix(lower(stem), lower(it->event))) {
                pending_.erase(it);
                remember(id);
                return true;
            }
        return false;
    }

private:
    struct Pending {
        std::string event;
        double until;
    };

    static std::string lower(std::string_view s)
    {
        std::string o(s);
        for (char &c : o)
            if (c >= 'A' && c <= 'Z')
                c = char(c + 0x20);
        return o;
    }

    void remember(uint32_t id)
    {
        ids_[next_] = id;
        next_ = (next_ + 1) % OURS_IDS;
    }

    void prune(double now)
    {
        for (size_t i = 0; i < pending_.size();)
            if (pending_[i].until < now)
                pending_.erase(pending_.begin() + ptrdiff_t(i));
            else
                i++;
    }

    std::mutex lock_;
    uint32_t ids_[OURS_IDS] = {};
    size_t next_ = 0;
    std::vector<Pending> pending_;
};

// The muted lines the game still holds: each is retired on the flow tick by moving its state from playing (6) to the
// state the audio engine's end callback writes (8), so the game's speech update finishes it as if it had played.
struct Muted {
    uintptr_t line = 0;
    uint32_t id = 0;
    double at = 0;
    sp::events::Line payload{};
    bool fired = false;
};

enum class Retire : uint8_t { wait, done, gone };

class Retirer {
public:
    // False when the line is already held (the game posts a line again when it resumes it) or too many are.
    bool add(Muted m)
    {
        std::lock_guard<std::mutex> g(lock_);
        for (const Seen &s : seen_)
            if (s.line == m.line && s.id == m.id)
                return false;
        if (fresh_.size() >= MAX_RETIRE)
            return false;
        seen_[next_] = {m.line, m.id};
        next_ = (next_ + 1) % MAX_RETIRE;
        fresh_.push_back(m);
        return true;
    }

    // Once a frame on the flow thread. step(line, id) -> Retire moves one line on; fire(payload) fires
    // speech.line.dropped once per line. A line that does not reach playing within RETIRE_SECONDS is let go.
    template <class Step, class Fire, class Lost> void tick(double now, Step &&step, Fire &&fire, Lost &&lost)
    {
        {
            std::lock_guard<std::mutex> g(lock_);
            for (Muted &m : fresh_)
                lines_.push_back(m);
            fresh_.clear();
        }
        for (size_t i = 0; i < lines_.size();) {
            Muted &m = lines_[i];
            if (!m.fired) {
                m.fired = true;
                fire(m.payload);
            }
            Retire r = step(m.line, m.id);
            if (r == Retire::wait && now - m.at <= RETIRE_SECONDS) {
                i++;
                continue;
            }
            if (r == Retire::wait)
                lost(m);
            lines_.erase(lines_.begin() + ptrdiff_t(i));
        }
    }

    size_t size() const { return lines_.size(); }

private:
    struct Seen {
        uintptr_t line = 0;
        uint32_t id = 0;
    };
    std::mutex lock_;
    std::vector<Muted> fresh_, lines_;
    Seen seen_[MAX_RETIRE] = {};
    size_t next_ = 0;
};


// Wwise PCM media for an external source held in memory: RIFF/WAVE with the 0x18-byte fmt chunk Wwise writes for PCM
// (WAVE_FORMAT_EXTENSIBLE, cbSize 6, samples per block, then the AkChannelConfig serialized as channel count | type 1
// standard << 8 | mask << 12: centre for mono, left and right for stereo) and a data chunk.
inline std::vector<uint8_t> wem_pcm(uint32_t rate, uint16_t channels, const int16_t *samples, size_t count)
{
    std::vector<uint8_t> out;
    if (!rate || (channels != 1 && channels != 2) || !samples || !count || count % channels)
        return out;
    auto u16 = [&](uint32_t v) {
        out.push_back(uint8_t(v));
        out.push_back(uint8_t(v >> 8));
    };
    auto u32 = [&](uint32_t v) {
        u16(v & 0xffff);
        u16(v >> 16);
    };
    auto tag = [&](const char *t) { out.insert(out.end(), t, t + 4); };
    const uint32_t data = uint32_t(count * 2), block = channels * 2u;
    const uint32_t config = channels | (1u << 8) | ((channels == 1 ? 0x4u : 0x3u) << 12);
    out.reserve(44 + data + 8);
    tag("RIFF");
    u32(4 + 8 + 0x18 + 8 + data);
    tag("WAVE");
    tag("fmt ");
    u32(0x18);
    u16(0xfffe);
    u16(channels);
    u32(rate);
    u32(rate * block);
    u16(block);
    u16(16);
    u16(6);
    u16(0);
    u32(config);
    tag("data");
    u32(data);
    const uint8_t *b = reinterpret_cast<const uint8_t *>(samples);
    out.insert(out.end(), b, b + data);
    return out;
}

// The radio lines the core plays through the game's own engineer: each asks the speech queue for a carrier line of
// the carrier event, and when the game posts that line the core points its subtitle stem at the slot's key and hands
// Wwise the slot's media in place of the variant's file. A slot is matched to the line by the request id the game
// handed back, or, before that, by the line's stem starting with the carrier event's name.
inline constexpr size_t CARRY_SLOTS = 8;
inline constexpr double CARRY_ASK_SECONDS = 20.0, CARRY_KEEP_SECONDS = 5.0, CARRY_PLAY_SECONDS = 120.0;

enum class CarryState : uint8_t { free, asked, posted, playing, ended, failed };

struct CarryEnd {
    uint32_t radio = 0;
    bool finished = false;
};

class Carriers {
public:
    using Media = std::shared_ptr<const std::vector<uint8_t>>;

    int begin(uint32_t radio, Media media, std::string_view event, double now)
    {
        std::lock_guard<std::mutex> g(lock_);
        for (size_t i = 0; i < CARRY_SLOTS; i++) {
            Slot &s = slots_[i];
            if (s.state != CarryState::free)
                continue;
            s = Slot{};
            s.state = CarryState::asked;
            s.radio = radio;
            s.media = std::move(media);
            s.event = std::string(event);
            s.asked = now;
            on_.store(true, std::memory_order_release);
            return int(i);
        }
        return -1;
    }

    void requested(int slot, uint32_t request)
    {
        std::lock_guard<std::mutex> g(lock_);
        if (slot >= 0 && size_t(slot) < CARRY_SLOTS && slots_[slot].state != CarryState::free && !slots_[slot].request)
            slots_[slot].request = request;
    }

    void fail(int slot)
    {
        std::lock_guard<std::mutex> g(lock_);
        if (slot >= 0 && size_t(slot) < CARRY_SLOTS && slots_[slot].state == CarryState::asked)
            slots_[slot].state = CarryState::failed;
    }

    bool any() const { return on_.load(std::memory_order_acquire); }

    // The slot carrying this line, binding an asked slot to it on its first post; -1 for a line that is not one.
    // cancelled says the radio line was stopped before the game posted it, so the line is to be held back.
    int match(uintptr_t line, uint32_t id, std::string_view stem, double now, bool &cancelled)
    {
        cancelled = false;
        std::lock_guard<std::mutex> g(lock_);
        for (size_t i = 0; i < CARRY_SLOTS; i++) {
            Slot &s = slots_[i];
            if (s.line == line && s.line_id == id && s.state != CarryState::free && s.state != CarryState::asked) {
                cancelled = s.cancelled;
                return int(i);
            }
        }
        int best = -1;
        for (size_t i = 0; i < CARRY_SLOTS; i++) {
            Slot &s = slots_[i];
            if (s.state != CarryState::asked || now - s.asked > CARRY_ASK_SECONDS)
                continue;
            if (s.request && s.request == id) {
                best = int(i);
                break;
            }
            if (!s.request && !stem.empty() && prefix_ci(stem, s.event) && (best < 0 || s.asked < slots_[best].asked))
                best = int(i);
        }
        if (best < 0)
            return -1;
        Slot &s = slots_[best];
        s.state = CarryState::posted;
        s.line = line;
        s.line_id = id;
        s.posted = now;
        cancelled = s.cancelled;
        return best;
    }

    Media media(int slot) const
    {
        std::lock_guard<std::mutex> g(lock_);
        return slot >= 0 && size_t(slot) < CARRY_SLOTS ? slots_[slot].media : Media{};
    }

    // Marks the radio line's slot stopped: a slot the game has not posted yet is held back when it comes, one
    // that plays runs out (the game ends it).
    bool stop(uint32_t radio)
    {
        std::lock_guard<std::mutex> g(lock_);
        for (Slot &s : slots_)
            if (s.state != CarryState::free && s.radio == radio && !s.cancelled) {
                s.cancelled = true;
                s.reported = true;
                return true;
            }
        return false;
    }

    // Once a frame: read(line, id, state) reads a posted line's state (false when it cannot be read). Fills ends
    // with the radio lines whose carrier ended (finished) or never played (not finished), each once, and frees slots
    // that ended CARRY_KEEP_SECONDS ago.
    template <class Read> void tick(double now, Read &&read, std::vector<CarryEnd> &ends)
    {
        std::lock_guard<std::mutex> g(lock_);
        bool live = false;
        for (Slot &s : slots_) {
            switch (s.state) {
            case CarryState::free:
                continue;
            case CarryState::asked:
                if (now - s.asked > CARRY_ASK_SECONDS)
                    end(s, CarryState::failed, now);
                break;
            case CarryState::posted:
            case CarryState::playing: {
                uint32_t id = 0, state = 0;
                if (!read(s.line, id, state) || id != s.line_id) {
                    end(s, s.state == CarryState::playing ? CarryState::ended : CarryState::failed, now);
                    break;
                }
                if (state == STATE_PLAYING && s.state == CarryState::posted) {
                    s.state = CarryState::playing;
                    s.started = now;
                } else if (state >= STATE_WWISE_ENDED) {
                    end(s, s.state == CarryState::playing || s.started >= 0 ? CarryState::ended : CarryState::failed, now);
                } else if (now - s.posted > CARRY_PLAY_SECONDS) {
                    end(s, CarryState::failed, now);
                }
                break;
            }
            case CarryState::ended:
            case CarryState::failed:
                break;
            }
            if ((s.state == CarryState::ended || s.state == CarryState::failed) && !s.reported) {
                s.reported = true;
                ends.push_back({s.radio, s.state == CarryState::ended});
            }
            if ((s.state == CarryState::ended || s.state == CarryState::failed) && now - s.done >= CARRY_KEEP_SECONDS) {
                s = Slot{};
                continue;
            }
            live = true;
        }
        on_.store(live, std::memory_order_release);
    }

    CarryState state(int slot) const
    {
        std::lock_guard<std::mutex> g(lock_);
        return slot >= 0 && size_t(slot) < CARRY_SLOTS ? slots_[slot].state : CarryState::free;
    }

    int slot_of(uint32_t radio) const
    {
        std::lock_guard<std::mutex> g(lock_);
        for (size_t i = 0; i < CARRY_SLOTS; i++)
            if (slots_[i].state != CarryState::free && slots_[i].radio == radio)
                return int(i);
        return -1;
    }

private:
    struct Slot {
        CarryState state = CarryState::free;
        uint32_t radio = 0, request = 0, line_id = 0;
        uintptr_t line = 0;
        Media media;
        std::string event;
        double asked = 0, posted = -1, started = -1, done = 0;
        bool cancelled = false, reported = false;
    };

    static bool prefix_ci(std::string_view s, std::string_view p)
    {
        if (p.empty() || s.size() < p.size())
            return false;
        for (size_t i = 0; i < p.size(); i++) {
            char a = s[i], b = p[i];
            if (a >= 'A' && a <= 'Z')
                a = char(a + 0x20);
            if (b >= 'A' && b <= 'Z')
                b = char(b + 0x20);
            if (a != b)
                return false;
        }
        return true;
    }

    static void end(Slot &s, CarryState to, double now)
    {
        s.state = to;
        s.done = now;
    }

    mutable std::mutex lock_;
    Slot slots_[CARRY_SLOTS];
    std::atomic<bool> on_{false};
};

}
