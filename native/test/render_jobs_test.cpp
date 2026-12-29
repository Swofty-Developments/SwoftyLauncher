// Host-native unit test for the core's side of addon videos the launcher renders
// (native/src/core/hud/overlay/render_jobs_logic.hpp): the job id, page paths, the input JSON check, the job file, the
// launcher's state file, the state an addon sees, the book of this launch's jobs and the gate record. Built and run by
// native/test/run_tests.sh render_jobs.

#include "core/hud/overlay/render_jobs_logic.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <tuple>

static int failed = 0;

static void expect(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failed++;
}

namespace rj = hud::render_jobs;

static_assert(sizeof(rj::GateRecord) == 64);
static_assert(offsetof(rj::GateRecord, magic) == 0 && offsetof(rj::GateRecord, pid) == 8 && offsetof(rj::GateRecord, seq) == 12);
static_assert(offsetof(rj::GateRecord, unix_ms) == 16 && offsetof(rj::GateRecord, flags) == 24 &&
              offsetof(rj::GateRecord, held_ms) == 28);
static_assert(offsetof(rj::GateRecord, gpu_budget) == 32 && offsetof(rj::GateRecord, gpu_usage) == 40);
static_assert(offsetof(rj::GateRecord, vendor) == 48 && offsetof(rj::GateRecord, device) == 52 &&
              offsetof(rj::GateRecord, reserved) == 56);
static_assert(rj::GATE_VIEW_KNOWN == 1 && rj::GATE_COVERABLE == 2 && rj::GATE_PAUSED == 4 && rj::GATE_ONLINE == 8);

static void job_ids()
{
    expect(runtime::Sha256::of("abc", 3) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
           "sha256 of abc is the FIPS 180-4 vector");
    expect(rj::job_id("swofty.f1-broadcast-overlay", "web/f1tools/index.html", "{\"lap\":3}") ==
               "a252221faaaec046218e0da4a4fb72b9",
           "job id: the first 32 hex digits of sha256(addon \\n page \\n input)");
    expect(rj::job_id("a.b", "p.html", "{}") == "d232b634e01120c4291443152f37b625", "job id: a second vector");
    expect(rj::job_id("a.b", "p.html", "{ }") != rj::job_id("a.b", "p.html", "{}"), "job id: the input is hashed as given");
    expect(rj::job_ok(rj::job_id("a.b", "p.html", "{}")), "a job id passes job_ok");
    expect(!rj::job_ok("d232b634e01120c4291443152f37b62"), "job_ok: 31 characters");
    expect(!rj::job_ok("d232b634e01120c4291443152f37b625a"), "job_ok: 33 characters");
    expect(!rj::job_ok("../../../../../../../../../../xx"), "job_ok: a path");
    expect(!rj::job_ok("D232B634E01120C4291443152F37B625"), "job_ok: upper case");
}

static void pages()
{
    std::string why;
    expect(rj::page_ok("web/f1tools/index.html", why), "page: folders and a file");
    expect(rj::page_ok("index.html", why), "page: a file in the addon's folder");
    expect(rj::page_ok("a-b_c.d/E9.html", why), "page: letters, digits, '.', '_' and '-'");
    const char *bad[] = {"",
                         "/index.html",
                         "../index.html",
                         "web/../../index.html",
                         "web/..",
                         "./index.html",
                         "web/./index.html",
                         "web//index.html",
                         "web/",
                         "web\\index.html",
                         "C:/index.html",
                         "C:index.html",
                         "web/index.html?x=1",
                         "web/index.html#x",
                         "web/in dex.html",
                         "web/in%20dex.html",
                         "web/\"x.html",
                         "web/\xc3\xa9.html"};
    for (const char *p : bad) {
        std::string label = std::string("page refused: '") + p + "'";
        why.clear();
        expect(!rj::page_ok(p, why) && !why.empty(), label.c_str());
    }
    expect(rj::page_ok(std::string(rj::PAGE_MAX, 'a'), why), "page: PAGE_MAX bytes");
    expect(!rj::page_ok(std::string(rj::PAGE_MAX + 1, 'a'), why), "page: PAGE_MAX + 1 bytes is refused");
    expect(rj::addon_ok("swofty.f1-broadcast-overlay"), "addon id: swofty.f1-broadcast-overlay");
    expect(!rj::addon_ok("") && !rj::addon_ok("..") && !rj::addon_ok(".") && !rj::addon_ok("a/b") && !rj::addon_ok("a\\b") &&
               !rj::addon_ok("a:b"),
           "addon id: empty, '.', '..' and separators are refused");
}

static void inputs()
{
    const char *good[] = {"{}",
                          "[]",
                          "0",
                          "-0.5e+3",
                          "12E-2",
                          "\"text\"",
                          "true",
                          "false",
                          "null",
                          " {\"a\" : [1, 2, {\"b\": null}], \"c\": true} \n",
                          "{\"s\": \"\\u00e9\\n\\\"\\\\\\/\\b\\f\\r\\t\"}",
                          "\"\xc3\xa9\xe2\x82\xac\xf0\x9f\x8f\x81\"",
                          "\"\\ud83c\\udfc1\"",
                          "\"\\uD83C\\uDFC1 \\uffff\"",
                          "1.7976931348623157e308",
                          "-1e308",
                          "1e-400",
                          "0.000000000000000000000000000000000000000000000001"};
    for (const char *t : good) {
        std::string label = std::string("json ok: ") + t;
        expect(rj::json_ok(t, rj::INPUT_DEPTH_MAX), label.c_str());
    }
    const char *bad[] = {"",
                         " ",
                         "{",
                         "}",
                         "{\"a\":}",
                         "{\"a\" 1}",
                         "{a:1}",
                         "{'a':1}",
                         "{\"a\":1,}",
                         "[1,]",
                         "[1 2]",
                         "{} {}",
                         "01",
                         "1.",
                         ".5",
                         "+1",
                         "1e",
                         "0x10",
                         "NaN",
                         "Infinity",
                         "tru",
                         "nul",
                         "\"open",
                         "\"\\x\"",
                         "\"\\u12\"",
                         "\"tab\there\"",
                         "\"\xc3\x28\"",
                         "\"\xc0\xaf\"",
                         "\"\xed\xa0\x80\"",
                         "\"\xf4\x90\x80\x80\"",
                         "\"\xe2\x82\"",
                         "\"\\ud83c\"",
                         "\"\\udfc1\"",
                         "\"\\ud83c\\u0041\"",
                         "\"\\ud83cx\"",
                         "\"\\ud83c\\ud83c\"",
                         "\"\\ud83c\\n\"",
                         "1e400",
                         "-1e400",
                         "1.8e308",
                         "[1, 2e999]"};
    for (const char *t : bad) {
        std::string label = std::string("json refused: ") + t;
        expect(!rj::json_ok(t, rj::INPUT_DEPTH_MAX), label.c_str());
    }
    std::string nul("{\"a\":1}\0", 8);
    expect(!rj::json_ok(nul, rj::INPUT_DEPTH_MAX), "json refused: a NUL after the value");
    std::string deep = std::string(rj::INPUT_DEPTH_MAX, '[') + std::string(rj::INPUT_DEPTH_MAX, ']');
    expect(rj::json_ok(deep, rj::INPUT_DEPTH_MAX), "json ok: nested INPUT_DEPTH_MAX deep");
    std::string deeper = "[" + deep + "]";
    expect(!rj::json_ok(deeper, rj::INPUT_DEPTH_MAX), "json refused: nested one deeper");
    std::string huge(1 << 20, '[');
    expect(!rj::json_ok(huge, rj::INPUT_DEPTH_MAX), "json refused: a megabyte of '[' (no recursion)");
    expect(!rj::json_ok(std::string(400, '9'), rj::INPUT_DEPTH_MAX), "json refused: a 400-digit integer overflows a double");
    expect(rj::json_ok(std::string(300, '9'), rj::INPUT_DEPTH_MAX), "json ok: a 300-digit integer fits a double");
}

static void job_files()
{
    std::string id = rj::job_id("a.b", "web/p.html", "{\"x\": [1]}");
    std::string f = rj::job_file("a.b", id, "web/p.html", "{\"x\": [1]}");
    expect(f == "{\"version\": 1, \"addon\": \"a.b\", \"job\": \"" + id +
                    "\", \"page\": \"web/p.html\", \"input\": {\"x\": [1]}}\n",
           "job file: the contract's fields, the input as given");
    expect(rj::json_ok(f, rj::INPUT_DEPTH_MAX + 1), "job file: strict JSON");
    expect(rj::job_file_size("a.b", "web/p.html", "{\"x\": [1]}") == f.size(), "job file: its size is known before it is built");
    json::Value doc;
    expect(json::parse(f, doc) && doc["version"].num() == 1 && doc["addon"].str() == "a.b" && doc["job"].str() == id &&
               doc["page"].str() == "web/p.html" && doc["input"]["x"].a.size() == 1,
           "job file: reads back");
}

static void states()
{
    rj::JobState s;
    expect(!rj::parse_state("", s), "state: a missing file is no state (queued)");
    expect(!rj::parse_state("{\"state\": \"rend", s), "state: a half-written file is no state");
    expect(!rj::parse_state(std::string("\x00\xff\xfe garbage", 11), s), "state: garbage is no state");
    expect(!rj::parse_state("[]", s), "state: an array is no state");
    expect(!rj::parse_state("{}", s), "state: no state field");
    expect(!rj::parse_state("{\"state\": \"bogus\"}", s), "state: an unknown state");
    expect(!rj::parse_state("{\"state\": 3}", s), "state: a number for the state");
    expect(!rj::parse_state("{\"state\": \"rendering\", \"frame\": -1}", s), "state: a negative frame");
    expect(!rj::parse_state("{\"state\": \"rendering\", \"frame\": 1.5}", s), "state: a fractional frame");
    expect(!rj::parse_state("{\"state\": \"rendering\", \"frames\": 4294967296}", s), "state: frames past 32 bits");
    expect(!rj::parse_state("{\"state\": \"rendering\", \"frames\": \"980\"}", s), "state: frames as text");
    expect(!rj::parse_state("{\"state\": \"failed\", \"error\": 5}", s), "state: a number for the error");
    expect(!rj::parse_state("{\"state\": \"queued\", \"x\": [[[[1]]]]}", s), "state: nested deeper than STATE_DEPTH_MAX");
    expect(!rj::parse_state("{\"state\": \"queued\"} x", s), "state: trailing bytes");
    std::string big = "{\"state\": \"queued\", \"error\": \"" + std::string(rj::STATE_FILE_MAX, 'e') + "\"}";
    expect(!rj::parse_state(big, s), "state: a file over STATE_FILE_MAX");

    expect(rj::parse_state("{\"state\": \"queued\"}", s) && s.state == SWOFTY_RENDER_QUEUED && s.frame == 0 && s.frames == 0,
           "state: queued");
    expect(rj::parse_state("{\"state\": \"rendering\", \"frame\": 120, \"frames\": 980}", s) &&
               s.state == SWOFTY_RENDER_RENDERING && s.frame == 120 && s.frames == 980,
           "state: rendering with frame of frames");
    expect(rj::parse_state("{\"state\": \"done\", \"frame\": 980, \"frames\": 980, \"pack\": \"C:\\\\x\\\\a.swseq\"}", s) &&
               s.state == SWOFTY_RENDER_DONE && s.frames == 980 && s.launcher_pack == "C:\\x\\a.swseq",
           "state: done (the pack field is the launcher's, kept for the log; the core uses its own path)");
    expect(
        rj::parse_state(
            "{\"state\": \"done\", \"frames\": 980, \"pack\": \"/home/me/.local/share/swofty/cache/render/a.b/x.swseq\"}", s) &&
            s.launcher_pack.rfind("/home/", 0) == 0,
        "state: a Linux path from a native launcher is read, not used");
    expect(!rj::parse_state("{\"state\": \"done\", \"pack\": 5}", s), "state: a number for the pack");
    expect(rj::parse_state("{\"state\": \"failed\", \"frame\": 3, \"frames\": 980, \"error\": \"waited too long\"}", s) &&
               s.state == SWOFTY_RENDER_FAILED && s.error == "waited too long",
           "state: failed with its error");
    expect(rj::parse_state("{\"state\": \"unavailable\", \"error\": \"SWOFTY_NO_RENDER=1\"}", s) &&
               s.state == SWOFTY_RENDER_UNAVAILABLE && s.error == "SWOFTY_NO_RENDER=1",
           "state: unavailable with its error");
    expect(rj::parse_state("{\"frames\": 0, \"state\": \"queued\", \"frame\": null, \"later\": {\"field\": true}}", s) &&
               s.state == SWOFTY_RENDER_QUEUED,
           "state: fields in any order, null counts and unknown fields");

    expect(!rj::settled(SWOFTY_RENDER_QUEUED) && !rj::settled(SWOFTY_RENDER_RENDERING), "queued and rendering wait");
    expect(rj::settled(SWOFTY_RENDER_DONE) && rj::settled(SWOFTY_RENDER_FAILED) && rj::settled(SWOFTY_RENDER_UNAVAILABLE),
           "done, failed and unavailable have settled");
}

static rj::Found found(uint32_t state, uint64_t job_time, uint64_t state_time)
{
    rj::Found f;
    f.job = true;
    f.job_time = job_time;
    f.state = state != 0;
    f.state_time = state_time;
    f.s.state = state;
    if (state == SWOFTY_RENDER_FAILED || state == SWOFTY_RENDER_UNAVAILABLE)
        f.s.error = "waited too long";
    f.pack = state == SWOFTY_RENDER_DONE;
    return f;
}

static void seen()
{
    expect(rj::seen(found(0, 100, 0), 1023).state == SWOFTY_RENDER_QUEUED, "seen: no state file is queued");
    expect(rj::seen(found(SWOFTY_RENDER_RENDERING, 100, 200), 1023).state == SWOFTY_RENDER_RENDERING, "seen: rendering");
    rj::JobState s = rj::seen(found(SWOFTY_RENDER_FAILED, 100, 200), 1023);
    expect(s.state == SWOFTY_RENDER_FAILED && s.error == "waited too long", "seen: failed after the job file was written");
    expect(rj::seen(found(SWOFTY_RENDER_FAILED, 100, 100), 1023).state == SWOFTY_RENDER_FAILED,
           "seen: failed as old as the job file stays failed");
    s = rj::seen(found(SWOFTY_RENDER_FAILED, 300, 200), 1023);
    expect(s.state == SWOFTY_RENDER_QUEUED && s.error.empty(), "seen: failed older than a new job file is queued");
    expect(rj::seen(found(SWOFTY_RENDER_UNAVAILABLE, 300, 200), 1023).state == SWOFTY_RENDER_QUEUED,
           "seen: unavailable older than a new job file is queued");
    expect(rj::seen(found(SWOFTY_RENDER_DONE, 300, 200), 1023).state == SWOFTY_RENDER_DONE,
           "seen: done stays done when its job file is written again (the pack is reused)");
    rj::Found gone = found(SWOFTY_RENDER_DONE, 100, 200);
    gone.pack = false;
    s = rj::seen(gone, 1023);
    expect(s.state == SWOFTY_RENDER_FAILED && s.error == "the finished pack is missing from the launcher's cache",
           "seen: done without its pack is failed");
    rj::Found long_path = found(SWOFTY_RENDER_DONE, 100, 200);
    long_path.pack_fits = false;
    s = rj::seen(long_path, 1023);
    expect(s.state == SWOFTY_RENDER_FAILED && s.error == "the pack's path is longer than 1023 bytes",
           "seen: done with a path too long for the state struct is failed");
}

static void book()
{
    const std::string A = "a.b", J = "d232b634e01120c4291443152f37b625", K = "a252221faaaec046218e0da4a4fb72b9";
    rj::Book b;
    expect(b.waiting() == 0 && b.open().empty() && !b.find(A, J), "book: empty");
    expect(rj::Book::rewrite_due(nullptr, 5), "book: a request for a job not in the book writes its job file");

    auto [t, fresh] = b.track(A, J);
    expect(fresh && t->addon == A && t->job == J && t->s.state == SWOFTY_RENDER_QUEUED, "book: a new job is queued");
    t->written_ms = 1000;
    expect(b.waiting() == 1 && b.open().size() == 1, "book: a queued job waits, so the gate goes out");
    expect(!rj::Book::rewrite_due(t, 1000 + rj::REWRITE_MS - 1), "book: a second request within REWRITE_MS writes nothing");
    expect(rj::Book::rewrite_due(t, 1000 + rj::REWRITE_MS), "book: a request REWRITE_MS later writes the job file again");
    expect(!b.track(A, J).second && b.track(A, J).first == t, "book: tracking a job again finds the same entry");

    // The launcher fails the job: the gate stops.
    expect(rj::Book::update(*t, rj::seen(found(SWOFTY_RENDER_FAILED, 100, 200), 1023), ""), "B1: failed is a change");
    expect(t->s.state == SWOFTY_RENDER_FAILED && b.waiting() == 0 && b.open().empty(), "B1: a failed job stops the gate");
    // A request writes the job file again: the old failure no longer counts, and the gate starts.
    t->written_ms = 1000 + rj::REWRITE_MS;
    expect(rj::Book::update(*t, rj::seen(found(SWOFTY_RENDER_FAILED, 300, 200), 1023), ""), "B1: request again is a change");
    expect(t->s.state == SWOFTY_RENDER_QUEUED && b.waiting() == 1, "B1: request again, the job waits and the gate starts");
    expect(rj::gate_due(0, 0, false, 0, 0), "B1: the gate's first write goes out at once");
    // The launcher answers the new job file with queued, then renders.
    expect(!rj::Book::update(*t, rj::seen(found(SWOFTY_RENDER_QUEUED, 300, 400), 1023), "") && b.waiting() == 1,
           "B1: the launcher writes queued, the gate goes on");
    expect(rj::Book::update(*t, rj::seen(found(SWOFTY_RENDER_RENDERING, 300, 500), 1023), "") && b.waiting() == 1,
           "B1: then rendering");
    auto open = b.open();
    expect(open.size() == 1 && std::get<2>(open[0]) == 1000 + rj::REWRITE_MS,
           "book: the worker's list carries when the job file was written, so an overtaken read is dropped");

    rj::Found done = found(SWOFTY_RENDER_DONE, 300, 600);
    done.s.frames = 250;
    expect(rj::Book::update(*t, rj::seen(done, 1023), "Z:\\data\\cache\\render\\a.b\\x.swseq") &&
               t->pack == "Z:\\data\\cache\\render\\a.b\\x.swseq" && t->s.frames == 250 && b.waiting() == 0,
           "book: done keeps the core's pack path and stops the gate");
    rj::Book::update(*t, rj::seen(found(SWOFTY_RENDER_FAILED, 300, 700), 1023), "x");
    expect(t->s.state == SWOFTY_RENDER_FAILED && t->pack.empty(), "book: a state other than done has no pack");

    // Cancel, then request: the job starts afresh.
    expect(b.erase(A, J) && !b.find(A, J) && b.waiting() == 0, "book: cancel drops the job");
    auto again = b.track(A, J);
    expect(again.second && again.first->s.state == SWOFTY_RENDER_QUEUED && again.first->written_ms == 0 && b.waiting() == 1,
           "book: a request after cancel is a new, queued job");
    b.track(A, K);
    expect(b.waiting() == 2 && b.open().size() == 2, "book: two jobs wait");
    rj::Book::update(*b.find(A, K), rj::seen(found(SWOFTY_RENDER_UNAVAILABLE, 100, 200), 1023), "");
    expect(b.waiting() == 1 && b.open().size() == 1, "book: only jobs not settled are read and counted");
}

static void gate()
{
    rj::GateRecord r{};
    r.pid = 0x01020304;
    r.seq = 7;
    r.unix_ms = 0x0000018d2c3b4a59ull;
    r.flags = rj::GATE_VIEW_KNOWN | rj::GATE_COVERABLE;
    r.held_ms = 5000;
    r.gpu_budget = 0x280000000ull;
    r.gpu_usage = 0x40000000ull;
    r.vendor = 0x10de;
    r.device = 0x2684;
    r.reserved = 0xffffffffffffffffull;
    static const uint8_t want[64] = {
        0x53, 0x57, 0x47, 0x41, 0x54, 0x45, 0x00, 0x01, 0x04, 0x03, 0x02, 0x01, 0x07, 0x00, 0x00, 0x00,
        0x59, 0x4a, 0x3b, 0x2c, 0x8d, 0x01, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x88, 0x13, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x80, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00,
        0xde, 0x10, 0x00, 0x00, 0x84, 0x26, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    };
    uint8_t got[64];
    std::memset(got, 0xcc, sizeof got);
    rj::encode_gate(r, got);
    expect(std::memcmp(got, want, sizeof want) == 0, "gate: the record byte for byte (little-endian, reserved 0)");

    constexpr uint8_t MENU = SWOFTY_LIVE_HUD_MENU, CUTSCENE = SWOFTY_LIVE_HUD_CUTSCENE, REPLAY = SWOFTY_LIVE_HUD_REPLAY,
                      PHOTO = SWOFTY_LIVE_HUD_PHOTO, PAUSED = SWOFTY_LIVE_HUD_PAUSED;
    constexpr uint32_t VPAUSED = frontend::view::PAUSED, VPHOTO = frontend::view::PHOTO;
    expect(rj::gate_flags(false, 0, 0, false) == 0, "gate flags: an unknown view");
    expect(rj::gate_flags(false, MENU, VPAUSED, false) == 0, "gate flags: an unknown view is never coverable or paused");
    expect(rj::gate_flags(true, 0, 0, false) == rj::GATE_VIEW_KNOWN, "gate flags: driving");
    expect(rj::gate_flags(true, MENU, 0, false) == (rj::GATE_VIEW_KNOWN | rj::GATE_COVERABLE), "gate flags: a menu");
    expect(rj::gate_flags(true, CUTSCENE, 0, false) == (rj::GATE_VIEW_KNOWN | rj::GATE_COVERABLE), "gate flags: a cutscene");
    expect(rj::gate_flags(true, REPLAY, 0, false) == (rj::GATE_VIEW_KNOWN | rj::GATE_COVERABLE), "gate flags: a replay");
    expect(rj::gate_flags(true, PAUSED, VPAUSED, false) == (rj::GATE_VIEW_KNOWN | rj::GATE_PAUSED),
           "gate flags: a session's pause menu is paused, not coverable");
    expect(rj::gate_flags(true, REPLAY | PHOTO, VPHOTO, false) == rj::GATE_VIEW_KNOWN, "gate flags: photo mode from a replay");
    expect(rj::gate_flags(true, MENU, 0, true) == (rj::GATE_VIEW_KNOWN | rj::GATE_COVERABLE | rj::GATE_ONLINE),
           "gate flags: a room or online session sets bit 3");

    rj::Hold h;
    expect(h.step(rj::GATE_VIEW_KNOWN, 1000) == 0, "hold: driving holds nothing");
    expect(h.step(rj::GATE_VIEW_KNOWN | rj::GATE_COVERABLE, 1000) == 0, "hold: starts at 0");
    expect(h.step(rj::GATE_VIEW_KNOWN | rj::GATE_COVERABLE, 6000) == 5000, "hold: coverable for 5 s");
    expect(h.step(rj::GATE_VIEW_KNOWN | rj::GATE_PAUSED, 6050) == 0, "hold: a session's pause menu is a break");
    expect(h.step(rj::GATE_VIEW_KNOWN | rj::GATE_PAUSED, 20000) == 0, "hold: paused never holds");
    expect(h.step(rj::GATE_VIEW_KNOWN, 20050) == 0, "hold: driving is a break");
    expect(h.step(rj::GATE_VIEW_KNOWN | rj::GATE_COVERABLE, 7000) == 0 &&
               h.step(rj::GATE_VIEW_KNOWN | rj::GATE_COVERABLE, 7250) == 250,
           "hold: starts again after the break");
    rj::Hold s;
    s.step(rj::GATE_COVERABLE, 0);
    expect(s.step(rj::GATE_COVERABLE, 0x100000005ull) == 0xffffffffu, "hold: saturates at 32 bits");

    expect(rj::gate_due(1, 1, false, 100, 100), "gate due: the first write at once");
    expect(!rj::gate_due(3, 3, true, 1249, 1000), "gate due: not before 250 ms with the same flags");
    expect(rj::gate_due(3, 3, true, 1250, 1000), "gate due: every 250 ms");
    expect(rj::gate_due(1, 3, true, 1001, 1000), "gate due: at once when the flags change");
}

int main()
{
    job_ids();
    pages();
    inputs();
    job_files();
    states();
    seen();
    book();
    gate();
    std::printf("%s\n", failed ? "FAILED" : "all passed");
    return failed ? 1 : 0;
}
