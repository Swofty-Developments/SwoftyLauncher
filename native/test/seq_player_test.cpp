// Host test for hud::seq::Player (src/core/hud/overlay/seq_player.cpp): packs of flat grey 1920x1080 baseline JPEGs
// whose grey level names the frame, played by the real decoder thread against the steady clock. run_seq_player_test.sh.
#include "core/hud/overlay/seq_player.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

using namespace hud::seq;
using Bytes = std::vector<uint8_t>;
using Clock = std::chrono::steady_clock;

namespace {

int failures = 0, checks = 0;

#if defined(__SANITIZE_THREAD__)
constexpr bool TSAN = true;
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
constexpr bool TSAN = true;
#else
constexpr bool TSAN = false;
#endif
#else
constexpr bool TSAN = false;
#endif

void expect(bool ok, const std::string &what)
{
    checks++;
    if (!ok) {
        failures++;
        std::printf("FAIL %s\n", what.c_str());
    }
}

// A check on how fast frames decode. ThreadSanitizer makes decoding many times slower, so there it is reported, not
// failed; the run is there for races, and the checks on content, order and timing of the clock still hold.
void expect_speed(bool ok, const std::string &what)
{
    if (TSAN && !ok) {
        std::printf("slower under ThreadSanitizer, not checked: %s\n", what.c_str());
        return;
    }
    expect(ok, what);
}

// ----- a baseline JPEG of one flat grey: every 8x8 block has only its DC coefficient ----------------------------

struct Bits {
    Bytes out;
    uint32_t acc = 0;
    int n = 0;
    void put(uint32_t code, int len)
    {
        for (int i = len - 1; i >= 0; i--) {
            acc = (acc << 1) | ((code >> i) & 1);
            if (++n == 8) {
                out.push_back(uint8_t(acc));
                if (acc == 0xFF)
                    out.push_back(0);
                acc = 0;
                n = 0;
            }
        }
    }
    void flush()
    {
        while (n)
            put(1, 1);
    }
};

// The standard luminance DC table (ITU T.81 K.3): code lengths 2,3,3,3,3,3,4,5,6,7,8,9 for categories 0..11.
const uint8_t DC_BITS[16] = {0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0};
const uint8_t DC_VALS[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
// An AC table with the end of block (0x00) as its only code, one bit long.
const uint8_t AC_BITS[16] = {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

void dc_code(int category, uint32_t &code, int &len)
{
    uint32_t c = 0;
    int k = 0;
    for (int l = 1; l <= 16; l++) {
        for (int i = 0; i < DC_BITS[l - 1]; i++, k++) {
            if (DC_VALS[k] == category) {
                code = c;
                len = l;
                return;
            }
            c++;
        }
        c <<= 1;
    }
}

void put_diff(Bits &b, int diff)
{
    int mag = diff < 0 ? -diff : diff, cat = 0;
    while (mag >> cat)
        cat++;
    uint32_t code = 0;
    int len = 0;
    dc_code(cat, code, len);
    b.put(code, len);
    if (cat)
        b.put(uint32_t(diff < 0 ? diff + (1 << cat) - 1 : diff), cat);
}

void seg(Bytes &o, uint8_t marker, const Bytes &body)
{
    o.push_back(0xFF);
    o.push_back(marker);
    o.push_back(uint8_t((body.size() + 2) >> 8));
    o.push_back(uint8_t(body.size() + 2));
    o.insert(o.end(), body.begin(), body.end());
}

Bytes flat_jpeg(uint8_t grey, uint32_t w = 1920, uint32_t h = 1080)
{
    Bytes o{0xFF, 0xD8};
    Bytes dqt{0};
    dqt.insert(dqt.end(), 64, 1);
    seg(o, 0xDB, dqt);
    Bytes sof{8, uint8_t(h >> 8), uint8_t(h), uint8_t(w >> 8), uint8_t(w), 3, 1, 0x11, 0, 2, 0x11, 0, 3, 0x11, 0};
    seg(o, 0xC0, sof);
    Bytes dht{0x00};
    dht.insert(dht.end(), DC_BITS, DC_BITS + 16);
    dht.insert(dht.end(), DC_VALS, DC_VALS + 12);
    dht.push_back(0x10);
    dht.insert(dht.end(), AC_BITS, AC_BITS + 16);
    dht.push_back(0x00);
    seg(o, 0xC4, dht);
    seg(o, 0xDA, {3, 1, 0x00, 2, 0x00, 3, 0x00, 0, 63, 0});
    // A flat block's DC coefficient is 8 x (level - 128) with a quantiser of 1.
    int dc[3] = {8 * (int(grey) - 128), 0, 0}, pred[3] = {0, 0, 0};
    Bits b;
    uint32_t blocks = ((w + 7) / 8) * ((h + 7) / 8);
    for (uint32_t i = 0; i < blocks; i++)
        for (int c = 0; c < 3; c++) {
            put_diff(b, dc[c] - pred[c]);
            pred[c] = dc[c];
            b.put(0, 1);
        }
    b.flush();
    o.insert(o.end(), b.out.begin(), b.out.end());
    o.push_back(0xFF);
    o.push_back(0xD9);
    return o;
}

uint8_t level_of(int32_t frame, int base) { return uint8_t(base + (frame % 90) * 2); }

// ----- packs -----------------------------------------------------------------------------------------------------

void put32(Bytes &b, size_t at, uint32_t v)
{
    for (int i = 0; i < 4; i++)
        b[at + i] = uint8_t(v >> (8 * i));
}

void put64(Bytes &b, size_t at, uint64_t v)
{
    for (int i = 0; i < 8; i++)
        b[at + i] = uint8_t(v >> (8 * i));
}

Bytes make_pack(const std::vector<Bytes> &frames)
{
    uint32_t count = uint32_t(frames.size());
    uint64_t data = HEADER_SIZE + INDEX_ENTRY * count, total = data;
    for (const Bytes &f : frames)
        total += f.size();
    Bytes out(data, 0);
    memcpy(out.data(), MAGIC.data(), MAGIC.size());
    put32(out, 8, 64);
    put32(out, 12, 1920);
    put32(out, 16, 1080);
    put32(out, 20, 50);
    put32(out, 24, 1);
    put32(out, 28, count);
    put64(out, 40, 64);
    put64(out, 48, data);
    put64(out, 56, total);
    uint64_t at = data;
    for (uint32_t i = 0; i < count; i++) {
        put64(out, 64 + 16 * i, at);
        put32(out, 64 + 16 * i + 8, uint32_t(frames[i].size()));
        put32(out, 64 + 16 * i + 12, crc32(frames[i].data(), frames[i].size()));
        at += frames[i].size();
    }
    for (const Bytes &f : frames)
        out.insert(out.end(), f.begin(), f.end());
    return out;
}

Bytes video(int frames, int base, int corrupt = -1)
{
    std::vector<Bytes> fs;
    for (int i = 0; i < frames; i++)
        fs.push_back(flat_jpeg(level_of(i, base)));
    Bytes pack = make_pack(fs);
    if (corrupt >= 0) {
        uint64_t at = 0;
        memcpy(&at, &pack[64 + 16 * size_t(corrupt)], 8);
        pack[at + 100] ^= 0x55;
    }
    return pack;
}

// Reads from memory; can slow every read, or start failing (the file deleted) or end early (the file cut short).
struct MemSource : Source {
    const Bytes *data;
    std::atomic<int> delay_ms{0};
    std::atomic<bool> gone{false};
    std::atomic<uint64_t> cut{UINT64_MAX};
    explicit MemSource(const Bytes *d) : data(d) {}
    uint64_t size() override { return data->size(); }
    bool read_at(uint64_t offset, void *dst, size_t n) override
    {
        if (int d = delay_ms.load())
            std::this_thread::sleep_for(std::chrono::milliseconds(d));
        if (gone.load() || offset > data->size() || n > data->size() - offset || offset + n > cut.load())
            return false;
        memcpy(dst, data->data() + offset, n);
        return true;
    }
};

struct Out {
    std::vector<Bytes> mem;
    std::atomic<uint64_t> completed{UINT64_MAX};
    Out() : mem(BUFS, Bytes(size_t(1920) * 1080 * 4)) {}
    Buffers buffers()
    {
        Buffers b;
        for (int i = 0; i < BUFS; i++)
            b.mem[i] = mem[i].data();
        b.pitch = 1920 * 4;
        b.gpu_done = [this](uint64_t v) { return completed.load() >= v; };
        return b;
    }
    // The grey level at a pixel in the middle of a buffer.
    int level(int buf) const { return mem[size_t(buf)][(size_t(540) * 1920 + 960) * 4]; }
};

uint64_t now_us(Clock::time_point t0)
{
    return uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - t0).count());
}

bool wait_state(Player &p, State s, int ms)
{
    for (int i = 0; i < ms; i++) {
        if (p.status().state == s)
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return p.status().state == s;
}

struct Run {
    bool monotonic = true, content_ok = true;
    int32_t last = -1;
    double max_pick_us = 0, ended_at_s = -1, max_gap_s = 0;
    uint32_t picks = 0, long_picks = 0;
};

// A pick only looks at what the decoder has finished and never waits for a decode or a read. The OS may take the
// thread away during one now and then (a busy CI runner), so one pick in fifty may run long, never more: a pick that
// waited for the decoder would be long every time the decoder is at work.
constexpr double LONG_PICK_US = 2000;

bool picks_short(uint32_t long_picks, uint32_t picks) { return long_picks <= 1 + picks / 50; }

std::string pick_times(const Run &r)
{
    return std::to_string(r.long_picks) + " of " + std::to_string(r.picks) + " over 2 ms, longest " +
           std::to_string(r.max_pick_us) + " us";
}

// Presents at about 144 Hz from play until end_s, checking each pick's buffer holds that frame's grey.
Run present(Player &p, Out &o, int base, double end_s, uint64_t fence_from = 0)
{
    Run r;
    auto t0 = Clock::now();
    p.play();
    uint64_t fence = fence_from, prev = 0;
    while (now_us(t0) < uint64_t(end_s * 1e6)) {
        auto a = Clock::now();
        uint64_t t = now_us(t0);
        r.max_gap_s = std::max(r.max_gap_s, double(t - prev) / 1e6);
        prev = t;
        Pick k = p.pick(t);
        double us = std::chrono::duration<double, std::micro>(Clock::now() - a).count();
        r.max_pick_us = std::max(r.max_pick_us, us);
        r.long_picks += us > LONG_PICK_US;
        r.picks++;
        if (k.buf >= 0) {
            if (k.frame < r.last)
                r.monotonic = false;
            if (std::abs(o.level(k.buf) - int(level_of(k.frame, base))) > 2)
                r.content_ok = false;
            r.last = k.frame;
            if (fence_from)
                p.used(k.buf, ++fence);
        }
        if (r.ended_at_s < 0 && p.status().state == State::ended)
            r.ended_at_s = double(now_us(t0)) / 1e6;
        std::this_thread::sleep_for(std::chrono::microseconds(6900));
    }
    return r;
}

// Ended at the first present at or after the video's length: within the longest gap between two presents (the
// build slot stops the test while the PC is hot) and a little scheduling slack.
bool on_time(const Run &r, double length_s)
{
    return r.ended_at_s >= length_s - 0.001 && r.ended_at_s <= length_s + r.max_gap_s + 0.03;
}

std::unique_ptr<Player> opened(const Bytes &pack, MemSource **src = nullptr)
{
    auto s = std::make_unique<MemSource>(&pack);
    if (src)
        *src = s.get();
    auto p = std::make_unique<Player>();
    std::string why;
    expect(p->open(std::move(s), why), "open: " + why);
    return p;
}

void test_open_refuses()
{
    Bytes junk(4096, 0x42);
    Player p;
    std::string why;
    expect(!p.open(std::make_unique<MemSource>(&junk), why) && !why.empty(), "junk refused");
    Bytes pack = video(3, 20);
    Bytes cut(pack.begin(), pack.begin() + 70);
    Player q;
    expect(!q.open(std::make_unique<MemSource>(&cut), why), "pack cut inside its index refused");
    Player r;
    expect(!r.open(nullptr, why), "no source refused");
}

void test_preroll_and_on_time()
{
    Bytes pack = video(100, 20);
    Out o;
    auto p = opened(pack);
    p->start(o.buffers());
    expect(wait_state(*p, State::ready, 2000), "first frame ready before play");
    Pick first = p->pick(0);
    expect(first.buf >= 0 && first.frame == 0 && o.level(first.buf) == level_of(0, 20), "first frame shown before play");
    Run r = present(*p, o, 20, 2.3);
    Status s = p->status();
    expect(r.monotonic, "frames never go back");
    expect(r.content_ok, "each pick's buffer holds that frame");
    expect_speed(r.last == 99, "last frame reached (" + std::to_string(r.last) + ")");
    expect(on_time(r, 2.0), "ended on time (" + std::to_string(r.ended_at_s) + " s)");
    expect_speed(r.max_gap_s > 0.05 || s.dropped < 8, "few frames dropped at full speed (" + std::to_string(s.dropped) + ")");
    expect(picks_short(r.long_picks, r.picks), "pick stays short (" + pick_times(r) + ")");
    std::printf("on time: %u picks, %u dropped, ended at %.3f s, longest pick %.0f us\n", r.picks, s.dropped, r.ended_at_s,
                r.max_pick_us);
}

void test_slow_decoder_ends_on_time()
{
    Bytes pack = video(50, 40);
    Out o;
    MemSource *src;
    auto p = opened(pack, &src);
    src->delay_ms = 60;
    p->start(o.buffers());
    expect(wait_state(*p, State::ready, 2000), "slow: first frame ready");
    Run r = present(*p, o, 40, 1.4);
    Status s = p->status();
    expect(r.monotonic && r.content_ok, "slow: frames in order and right");
    expect(on_time(r, 1.0), "slow: ended on time (" + std::to_string(r.ended_at_s) + " s)");
    expect(s.dropped > 20, "slow: late frames dropped (" + std::to_string(s.dropped) + ")");
    expect(picks_short(r.long_picks, r.picks), "slow: pick never waits for the decoder (" + pick_times(r) + ")");
    std::printf("slow decoder (60 ms a frame): %u dropped of 50, ended at %.3f s, longest pick %.0f us\n", s.dropped,
                r.ended_at_s, r.max_pick_us);
}

void test_gpu_fence_holds_buffers()
{
    Bytes pack = video(60, 30);
    Out o;
    o.completed = 0;
    auto p = opened(pack);
    p->start(o.buffers());
    expect(wait_state(*p, State::ready, 2000), "fence: ready");
    // Every buffer picked is in use by a list that has not completed: none of them may be written again.
    auto t0 = Clock::now();
    p->play();
    std::vector<std::pair<int, int>> held;
    uint64_t fence = 0;
    while (now_us(t0) < 600000) {
        Pick k = p->pick(now_us(t0));
        if (k.buf >= 0) {
            p->used(k.buf, ++fence);
            bool seen = false;
            for (auto &h : held)
                seen |= h.first == k.buf;
            if (!seen)
                held.push_back({k.buf, o.level(k.buf)});
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(7));
    }
    bool untouched = true;
    for (auto &h : held)
        untouched &= o.level(h.first) == h.second;
    expect(untouched, "fence: no buffer the GPU still reads was written");
    int32_t stuck = p->status().frame;
    o.completed = UINT64_MAX;
    Run r = present(*p, o, 30, 0.3, fence);
    expect(r.content_ok, "fence: frames after the GPU is done hold their pictures");
    expect_speed(p->status().frame > uint32_t(stuck), "fence: playback goes on once the GPU is done");
}

void test_file_gone_and_cut()
{
    for (int mode = 0; mode < 2; mode++) {
        const char *what = mode ? "cut short" : "deleted";
        Bytes pack = video(100, 20);
        Out o;
        MemSource *src;
        auto p = opened(pack, &src);
        p->start(o.buffers());
        expect(wait_state(*p, State::ready, 2000), std::string(what) + ": ready");
        auto t0 = Clock::now();
        p->play();
        bool failed = false;
        uint32_t picks = 0, long_picks = 0;
        while (now_us(t0) < 1500000) {
            uint64_t t = now_us(t0);
            if (t > 300000) {
                if (mode)
                    src->cut = pack.size() / 2;
                else
                    src->gone = true;
            }
            auto a = Clock::now();
            Pick k = p->pick(t);
            long_picks += std::chrono::duration<double, std::micro>(Clock::now() - a).count() > LONG_PICK_US;
            picks++;
            if (p->status().state == State::failed) {
                failed = true;
                expect(k.buf < 0, std::string(what) + ": nothing drawn once failed");
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(7));
        }
        expect(failed, std::string(what) + ": the sequence fails");
        expect(picks_short(long_picks, picks), std::string(what) + ": pick stays short (" + std::to_string(long_picks) + " of " +
                                                   std::to_string(picks) + " over 2 ms)");
        expect(p->status().bad == Player::MAX_BAD, std::string(what) + ": after MAX_BAD bad frames");
        auto a = Clock::now();
        p->stop();
        p->join();
        // A decoder stuck retrying the file would not end at all; half a second leaves room for a busy runner.
        expect(Clock::now() - a < std::chrono::milliseconds(500), std::string(what) + ": decoder ended at once");
    }
}

void test_one_bad_frame_is_skipped()
{
    Bytes pack = video(50, 20, 10);
    Out o;
    auto p = opened(pack);
    p->start(o.buffers());
    expect(wait_state(*p, State::ready, 2000), "bad frame: ready");
    Run r = present(*p, o, 20, 1.2);
    Status s = p->status();
    expect(s.state == State::ended && r.content_ok && s.bad <= 1, "bad frame: skipped, video ends");
    expect_speed(s.bad == 1 && r.last == 49, "bad frame: found and skipped, last frame reached");
}

void test_stop_while_decoding()
{
    Bytes pack = video(10, 20);
    Out o;
    MemSource *src;
    auto p = opened(pack, &src);
    src->delay_ms = 200;
    p->start(o.buffers());
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    auto a = Clock::now();
    p->stop();
    double stop_us = std::chrono::duration<double, std::micro>(Clock::now() - a).count();
    // The decoder is inside a 200 ms read: a stop that waited for it would take most of that.
    expect(stop_us < 50000, "stop does not wait (" + std::to_string(stop_us) + " us)");
    expect(!p->stopped(), "decoder still finishing its frame");
    bool ended = false;
    for (int i = 0; i < 400 && !ended; i++) {
        ended = p->stopped();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    expect(ended, "decoder ends after its frame");
    expect(p->pick(0).buf < 0, "nothing drawn after stop");
    p->join();
    Player q;
    q.stop(true);
    expect(q.status().state == State::failed && q.stopped(), "lost before start: failed, nothing running");
}

void test_two_at_once()
{
    Bytes a = video(75, 20), b = video(75, 120);
    Out oa, ob;
    auto pa = opened(a), pb = opened(b);
    pa->start(oa.buffers());
    pb->start(ob.buffers());
    expect(wait_state(*pa, State::ready, 2000) && wait_state(*pb, State::ready, 2000), "two: both ready");
    Run ra, rb;
    std::thread other([&] { rb = present(*pb, ob, 120, 1.7); });
    ra = present(*pa, oa, 20, 1.7);
    other.join();
    expect(ra.content_ok && rb.content_ok && ra.monotonic && rb.monotonic, "two: each shows its own frames");
    expect_speed(ra.last == 74 && rb.last == 74, "two: both reach their last frame");
    expect(on_time(ra, 1.5) && on_time(rb, 1.5), "two: both end on time");
}

void test_destroy_running()
{
    Bytes pack = video(40, 20);
    Out o;
    auto a = Clock::now();
    {
        auto p = opened(pack);
        p->start(o.buffers());
        p->play();
        p->pick(0);
    }
    expect(Clock::now() - a < std::chrono::milliseconds(500), "destroying a running player ends its decoder");
}

// A pack on disk, read the way the core reads it: positioned reads from one open file.
struct FileSource : Source {
    FILE *f;
    explicit FileSource(const char *path) : f(std::fopen(path, "rb")) {}
    ~FileSource() override
    {
        if (f)
            std::fclose(f);
    }
    uint64_t size() override
    {
        if (!f || std::fseek(f, 0, SEEK_END))
            return 0;
        long n = std::ftell(f);
        return n < 0 ? 0 : uint64_t(n);
    }
    bool read_at(uint64_t offset, void *dst, size_t n) override
    {
        return f && !std::fseek(f, long(offset), SEEK_SET) && std::fread(dst, 1, n, f) == n;
    }
};

// Plays a real pack in real time at about 144 Hz with the GPU two presents behind, as the overlay would: every frame
// decodes, the video ends on time, and few frames drop on one decoder thread.
int play_file(const char *path)
{
    Player p;
    std::string why;
    if (!p.open(std::make_unique<FileSource>(path), why)) {
        std::printf("%s: %s\n", path, why.c_str());
        return 1;
    }
    Out o;
    p.start(o.buffers());
    auto ready_at = Clock::now();
    bool ready = wait_state(p, State::ready, 2000);
    double preroll_ms = std::chrono::duration<double, std::milli>(Clock::now() - ready_at).count();
    const Header &h = p.header();
    double length_s = double(h.count) * h.fps_den / h.fps_num;
    auto t0 = Clock::now();
    p.play();
    uint64_t fence = 0, prev = 0;
    double max_pick_us = 0, max_gap_s = 0, ended_at_s = -1;
    std::vector<uint64_t> in_flight;
    while (now_us(t0) < uint64_t((length_s + 0.5) * 1e6)) {
        auto a = Clock::now();
        uint64_t t = now_us(t0);
        max_gap_s = std::max(max_gap_s, double(t - prev) / 1e6);
        prev = t;
        Pick k = p.pick(t);
        max_pick_us = std::max(max_pick_us, std::chrono::duration<double, std::micro>(Clock::now() - a).count());
        if (k.buf >= 0)
            p.used(k.buf, ++fence);
        o.completed.store(fence >= 2 ? fence - 2 : 0);
        if (ended_at_s < 0 && p.status().state == State::ended)
            ended_at_s = double(now_us(t0)) / 1e6;
        std::this_thread::sleep_for(std::chrono::microseconds(6900));
    }
    Status st = p.status();
    p.stop();
    p.join();
    std::printf("%s: %u frames (%.2f s), ready %s after %.0f ms, ended at %.3f s, dropped %u, bad %u, longest pick %.0f us, "
                "longest gap %.3f s\n",
                path, h.count, length_s, ready ? "yes" : "NO", preroll_ms, ended_at_s, st.dropped, st.bad, max_pick_us,
                max_gap_s);
    bool ok = ready && st.bad == 0 && ended_at_s >= length_s - 0.001 && ended_at_s <= length_s + max_gap_s + 0.03 &&
              st.dropped * 20 <= h.count;
    std::printf("%s\n", ok ? "ok" : "FAILED: not ready, a bad frame, late, or more than 5% dropped");
    return ok ? 0 : 1;
}

}

int main(int argc, char **argv)
{
    if (argc > 1)
        return play_file(argv[1]);
    Bytes one = flat_jpeg(77);
    expect(check_frame(one.data(), one.size(), crc32(one.data(), one.size()), 1920, 1080) == FrameError::ok,
           "the test's JPEG passes the frame checks");
    test_open_refuses();
    test_preroll_and_on_time();
    test_slow_decoder_ends_on_time();
    test_gpu_fence_holds_buffers();
    test_file_gone_and_cut();
    test_one_bad_frame_is_skipped();
    test_stop_while_decoding();
    test_two_at_once();
    test_destroy_running();
    std::printf("seq_player_test: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
