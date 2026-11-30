// Host unit test for speech control (std lib speech): the value composition, the speech event table probe and stem
// resolution against a fake event table, the mutes, the exemption of the core's own lines and the retiring of muted
// lines (core/audio/speech_control_logic.hpp), and the SDK calls in swofty/systems/speech.hpp through
// swofty/fake_speech.hpp.
#include "core/audio/speech_control_logic.hpp"

#include <swofty/fake_speech.hpp>
#include <swofty/systems/speech.hpp>

#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace sc = swofty_core::speech_control;
namespace sp = swofty::speech;

static int fails;

static void expect(bool ok, const std::string &what)
{
    printf("%s: %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}

static std::string parts(const std::vector<sc::Part> &ps)
{
    std::string o;
    for (const sc::Part &p : ps) {
        if (!o.empty())
            o += " ";
        o += p.event;
        if (p.variant >= 0)
            o += "#" + std::to_string(p.variant);
    }
    return o;
}

static std::string composed(uint32_t kind, double v)
{
    std::vector<sc::Part> ps;
    return sc::compose(kind, v, ps) ? parts(ps) : "refused";
}

struct Memory {
    std::map<uintptr_t, uint8_t> bytes;

    template <class T> void put(uintptr_t at, T v)
    {
        uint8_t b[sizeof(T)];
        std::memcpy(b, &v, sizeof v);
        for (size_t i = 0; i < sizeof v; i++)
            bytes[at + i] = b[i];
    }

    template <class T> bool get(uintptr_t at, T &v) const
    {
        uint8_t b[sizeof(T)];
        for (size_t i = 0; i < sizeof(T); i++) {
            auto it = bytes.find(at + i);
            if (it == bytes.end())
                return false;
            b[i] = it->second;
        }
        std::memcpy(&v, b, sizeof v);
        return true;
    }
};

constexpr uintptr_t SPEECH = 0x10000, SLOTS = 0x20000, META = SLOTS + 16 * 8, RECORDS = 0x30000, VARIANTS = 0x40000,
                    ITEMS = 0x50000, STRINGS = 0x60000;
static uint32_t items = 0;
static uintptr_t strings = STRINGS;
constexpr uint64_t SLOT_COUNT = 16;

static uint64_t home(uint64_t key)
{
    uint64_t h = key * 3;
    h = (h >> 33) ^ h;
    return (h >> 5) & (SLOT_COUNT - 1);
}

// A table of SLOT_COUNT slots with step 1 and shift 5, so a key at probe distance k from its home slot has meta k+1.
static void table(Memory &m)
{
    m.put<uint64_t>(SPEECH + sc::EVENT_MULT, 3);
    m.put<uint64_t>(SPEECH + sc::EVENT_SLOTS, SLOTS);
    m.put<uint64_t>(SPEECH + sc::EVENT_META, META);
    m.put<uint64_t>(SPEECH + sc::EVENT_MASK, SLOT_COUNT - 1);
    m.put<int32_t>(SPEECH + sc::EVENT_STEP, 1);
    m.put<uint8_t>(SPEECH + sc::EVENT_SHIFT, 5);
    items = 0;
    strings = STRINGS;
    m.put<uint64_t>(SPEECH + sc::ITEMS, ITEMS);
    m.put<uint32_t>(SPEECH + sc::ITEM_COUNT, 0);
    for (uint64_t i = 0; i < SLOT_COUNT + 8; i++) {
        m.put<uint64_t>(SLOTS + i * 8, 0);
        m.put<uint8_t>(META + i, 0);
    }
}

static void event(Memory &m, int n, std::string_view name, std::vector<std::string> stems, uint8_t flags = 2)
{
    uint64_t key = sc::event_key(name), idx = home(key);
    uint8_t dist = 1;
    while (true) {
        uint8_t used = 0;
        m.get(META + idx, used);
        if (!used)
            break;
        idx++;
        dist++;
    }
    uintptr_t rec = RECORDS + uintptr_t(n) * 0x100, var = VARIANTS + uintptr_t(n) * 0x1000;
    m.put<uint64_t>(SLOTS + idx * 8, rec);
    m.put<uint8_t>(META + idx, dist);
    m.put<uint64_t>(rec, key);
    m.put<uint64_t>(rec + sc::RECORD_VARIANTS, var);
    m.put<uint64_t>(rec + sc::RECORD_VARIANTS_END, var + stems.size() * sc::VARIANT_STRIDE);
    m.put<uint64_t>(rec + sc::RECORD_INDEX, 0);
    m.put<uint8_t>(rec + sc::RECORD_BACKWARDS, 0);
    for (size_t i = 0; i < stems.size(); i++) {
        uint32_t item = items++;
        for (size_t k = 0; k <= stems[i].size(); k++)
            m.put<char>(strings + k, k < stems[i].size() ? stems[i][k] : '\0');
        m.put<uint64_t>(ITEMS + item * sc::ITEM_STRIDE + sc::ITEM_STEM, strings);
        strings += 0x80;
        m.put<uint32_t>(SPEECH + sc::ITEM_COUNT, items);
        m.put<uint64_t>(var + i * sc::VARIANT_STRIDE, item);
        m.put<uint8_t>(var + i * sc::VARIANT_STRIDE + sc::VARIANT_FLAGS, flags);
    }
}

static void test_compose()
{
    expect(composed(SWOFTY_SPEECH_SECONDS, 1.4) == "eng_time_s_01_nozero eng_time_t_s_4", "1.4 s: one point four seconds");
    expect(composed(SWOFTY_SPEECH_SECONDS, 0.3) == "eng_time_t_s_3", "0.3 s: point three seconds");
    expect(composed(SWOFTY_SPEECH_SECONDS, 10.04) == "eng_time_s_10 eng_time_t_s_0", "10.04 s rounds to 10.0");
    expect(composed(SWOFTY_SPEECH_SECONDS, 59.96) == "refused", "59.96 s rounds to a whole minute, which has no fragments");
    expect(composed(SWOFTY_SPEECH_SECONDS, 70.3) == "eng_time_m_1#1 eng_time_sb_10 eng_time_t_s_3",
           "70.3 s: a minute and ten point three seconds");
    expect(composed(SWOFTY_SPEECH_SECONDS, 239.9) == "eng_time_m_3#1 eng_time_sb_59 eng_time_t_s_9", "239.9 s");
    expect(composed(SWOFTY_SPEECH_SECONDS, 60.5) == "refused", "60.5 s has no fragments");
    expect(composed(SWOFTY_SPEECH_SECONDS, 240) == "refused", "240 s is past the fragments");
    expect(composed(SWOFTY_SPEECH_SECONDS, -1) == "refused", "a negative time");
    expect(composed(SWOFTY_SPEECH_SECONDS, 0.0 / 0.0) == "refused", "NaN");
    expect(composed(SWOFTY_SPEECH_LAPTIME, 83.4) == "eng_time_m_1#0 eng_time_s_23 eng_time_t_4", "lap 1:23.4");
    expect(composed(SWOFTY_SPEECH_LAPTIME, 120.0) == "eng_time_m_2#0 eng_time_s_00 eng_time_t_0", "lap 2:00.0");
    expect(composed(SWOFTY_SPEECH_LAPTIME, 59.9) == "refused", "a lap under a minute");
    expect(composed(SWOFTY_SPEECH_NUMBER, 7) == "eng_time_s_07_nozero", "number 7");
    expect(composed(SWOFTY_SPEECH_NUMBER, 12) == "eng_time_s_12", "number 12");
    expect(composed(SWOFTY_SPEECH_NUMBER, 60) == "refused", "number 60");
    expect(composed(SWOFTY_SPEECH_NUMBER, 1.5) == "refused", "a number with a fraction");
    expect(composed(9, 1) == "refused", "an unknown kind");
}

static void test_names()
{
    expect(sc::event_key("FileName") == 0x503e2ac46be8d2a8ull, "event_key is the game's fnv1a-64 of the lowercased name");
    sc::Part p;
    expect(sc::parse_part("eng_gap_ahd#2", p) && p == sc::Part{"eng_gap_ahd", 2}, "event#index");
    expect(sc::parse_part("RedFlag_Deploy", p) && p == sc::Part{"RedFlag_Deploy", -1}, "a bare name");
    expect(!sc::parse_part("", p) && !sc::parse_part("a b", p) && !sc::parse_part("x#", p) && !sc::parse_part("x#a", p) &&
               !sc::parse_part("x#1234", p) && !sc::parse_part(std::string(96, 'a'), p),
           "malformed names are refused");
    expect(sc::stem_event("eng_gap_ahd_03") == "eng_gap_ahd", "stem_event strips _03");
    expect(sc::stem_event("eng_time_laplast_02b") == "eng_time_laplast", "stem_event strips _02b");
    expect(sc::stem_event("eng_time_s_12") == "eng_time_s", "stem_event strips a number");
    expect(sc::stem_event("radio").empty() && sc::stem_event("_01").empty(), "no suffix, no event");
    expect(sc::index_before(2, 7, false) == 1 && sc::index_before(0, 7, false) == 6 && sc::index_before(2, 7, true) == 3 &&
               sc::index_before(6, 7, true) == 0 && sc::index_before(0, 1, false) == 0,
           "index_before points the last-said index one before the variant");
}

static void test_table()
{
    Memory m;
    table(m);
    event(m, 0, "eng_gap_ahd", {"eng_gap_ahd_01", "eng_gap_ahd_02", "eng_gap_ahd_03"});
    event(m, 1, "eng_time_s_12", {"eng_time_s_12"});
    event(m, 2, "eng_time_m_1", {"eng_time_m_1_01", "eng_time_m_1_02"});
    event(m, 3, "vc_pos01", {"eng_vc_pos1_01", "eng_vc_pos1_02"});
    event(m, 4, "eng_quiet", {"eng_quiet_01"}, 0);
    auto rd = [&](uintptr_t at, auto &v) { return m.get(at, v); };
    auto str = [&](uintptr_t at, std::string &out, size_t max) {
        out.clear();
        for (size_t k = 0; k < max; k++) {
            char c = 0;
            if (!m.get(at + k, c))
                return false;
            if (!c)
                return true;
            out += c;
        }
        return true;
    };
    expect(sc::find_event(rd, SPEECH, sc::event_key("eng_gap_ahd")) == RECORDS, "find_event finds an event");
    expect(sc::find_event(rd, SPEECH, sc::event_key("ENG_TIME_S_12")) == RECORDS + 0x100, "names are case-blind");
    expect(!sc::find_event(rd, SPEECH, sc::event_key("eng_nope")), "a missing event");
    expect(!sc::find_event(rd, 0x99000, sc::event_key("eng_gap_ahd")), "an unreadable speech system");
    expect(sc::variants(rd, RECORDS).count == 3, "variants counts the entries");
    expect(sc::item_stem(rd, str, SPEECH, 2) == "eng_gap_ahd_03" && sc::item_stem(rd, str, SPEECH, 99).empty(),
           "a variant's item names its stem");
    sc::Part p;
    expect(sc::resolve(rd, str, SPEECH, "eng_gap_ahd_03", p) && p == sc::Part{"eng_gap_ahd", 2}, "a stem picks its variant");
    expect(sc::resolve(rd, str, SPEECH, "eng_time_s_12", p) && p == sc::Part{"eng_time_s_12", -1}, "a single-variant fragment");
    expect(sc::resolve(rd, str, SPEECH, "eng_time_m_1_02", p) && p == sc::Part{"eng_time_m_1", 1}, "eng_time_m_1_02");
    expect(sc::resolve(rd, str, SPEECH, "eng_gap_ahd", p) && p == sc::Part{"eng_gap_ahd", -1}, "an event name lets the game pick");
    expect(sc::resolve(rd, str, SPEECH, "vc_pos01#1", p) && p == sc::Part{"vc_pos01", 1}, "event#index");
    expect(!sc::resolve(rd, str, SPEECH, "eng_vc_pos1_02", p), "a stem its name does not lead to needs event#index");
    expect(!sc::resolve(rd, str, SPEECH, "vc_pos01#2", p), "an index past the variants");
    expect(!sc::resolve(rd, str, SPEECH, "eng_quiet#0", p), "a variant the game cannot say");
    expect(!sc::resolve(rd, str, SPEECH, "eng_gap_ahd_09", p), "a stem the event does not hold");
}

static void test_mutes()
{
    sc::Mutes mutes;
    expect(!mutes.any() && !mutes.muted("engineer1", 2), "no mutes");
    expect(mutes.add("a", "engineer", sp::CATEGORY_RADIO) == SWOFTY_SPEECH_OK, "mute engineer radio");
    expect(mutes.add("a", "engineer", sp::CATEGORY_RADIO) == SWOFTY_SPEECH_OK && mutes.size() == 1, "the same mute twice");
    expect(mutes.muted("engineer1", 2) && !mutes.muted("engineer1", 1) && !mutes.muted("drivers", 2), "prefix and category");
    expect(mutes.add("a", "", 2) == SWOFTY_SPEECH_BAD && mutes.add("a", "eng ineer", 2) == SWOFTY_SPEECH_BAD,
           "a malformed speaker");
    expect(mutes.add("b", "drivers", SWOFTY_SPEECH_ANY_CATEGORY) == SWOFTY_SPEECH_OK && mutes.muted("drivers", 0),
           "any category");
    for (int i = 0; i < 7; i++)
        mutes.add("a", "s" + std::to_string(i), 2);
    expect(mutes.add("a", "s9", 2) == SWOFTY_SPEECH_FULL && mutes.add("c", "s9", 2) == SWOFTY_SPEECH_OK,
           "eight mutes an addon");
    expect(mutes.remove("b", "engineer", 2) == SWOFTY_SPEECH_UNKNOWN, "another addon's mute is not lifted");
    expect(mutes.remove("a", "engineer", 2) == SWOFTY_SPEECH_OK && !mutes.muted("engineer1", 2), "unmute");

    sc::Mutes ev;
    expect(ev.add_event("a", "Eng_RadioCheck") == SWOFTY_SPEECH_OK && ev.any(), "mute an event");
    expect(ev.muted("engineer1", 2, "eng_radiocheck_04") && ev.muted("drivers", 0, "eng_radiocheck"),
           "its variants, whatever the speaker");
    expect(!ev.muted("engineer1", 2, "eng_radiocheckx_01") && !ev.muted("engineer1", 2, "eng_gap_ahd_01"),
           "other events are not held");
    expect(ev.muted("engineer1", 2, "", sc::event_key("eng_radiocheck")), "the request's event key");
    expect(!ev.muted("engineer1", 2) && ev.add_event("a", "bad name") == SWOFTY_SPEECH_BAD, "no stem, a bad name");
    expect(ev.remove("a", "eng_radiocheck", 0) == SWOFTY_SPEECH_UNKNOWN, "a speaker unmute does not lift an event mute");
    expect(ev.remove_event("a", "ENG_RADIOCHECK") == SWOFTY_SPEECH_OK && !ev.any(), "unmute the event");
}

static void test_ours()
{
    sc::Ours ours;
    ours.expect("eng_gap_ahd", 10.0);
    expect(!ours.exempt(5, "eng_time_s_12", 10.1), "another event's line is not exempt");
    expect(ours.exempt(5, "eng_gap_ahd_03", 10.1), "the said event's line is exempt");
    expect(ours.exempt(5, "", 10.2), "then its id is");
    expect(!ours.exempt(6, "eng_gap_ahd_01", 10.2), "the expectation is used once");
    ours.said(9);
    expect(ours.exempt(9, "x", 11), "an id the game handed back");
    ours.expect("eng_time_s_12", 20.0);
    expect(!ours.exempt(7, "eng_time_s_12", 20.0 + sc::SAID_SECONDS + 1), "an expectation expires");
}

static void test_retire()
{
    sc::Retirer r;
    sc::Muted m{0x5000, 42, 1.0, {}, false};
    expect(r.add(m) && !r.add(m), "a reposted line is held once");
    int fired = 0, steps = 0, lost = 0;
    auto fire = [&](const sp::events::Line &) { fired++; };
    auto lose = [&](const sc::Muted &) { lost++; };
    r.tick(1.0, [&](uintptr_t, uint32_t) { return ++steps < 2 ? sc::Retire::wait : sc::Retire::done; }, fire, lose);
    expect(fired == 1 && r.size() == 1, "dropped fires at once, the line waits for playing");
    r.tick(1.1, [&](uintptr_t, uint32_t) { return ++steps < 2 ? sc::Retire::wait : sc::Retire::done; }, fire, lose);
    expect(fired == 1 && r.size() == 0 && !lost, "then it is retired");
    r.add(sc::Muted{0x6000, 43, 1.0, {}, false});
    r.tick(1.0 + sc::RETIRE_SECONDS + 1, [](uintptr_t, uint32_t) { return sc::Retire::wait; }, fire, lose);
    expect(lost == 1 && r.size() == 0, "a line that never plays is let go");
}

static void test_sdk()
{
    swofty::fake::Speech fake;
    expect(sp::say("eng_gap_ahd").result == sp::Result::off && !sp::control_available(), "no table: off");
    fake.install();
    fake.known("eng_gap_ahd");
    fake.known("eng_time_s_12");
    expect(sp::control_available(), "the fake has the table");
    sp::Said s = sp::say("eng_gap_ahd", {sp::seconds(1.4)});
    expect(s.result == sp::Result::ok && s.id == 1 && fake.said().back() == "eng_gap_ahd 1:1.4", "say an event with a value");
    expect(sp::say("eng_nope").result == sp::Result::unknown, "an unknown event");
    expect(sp::say(sp::Event{"eng_gap_ahd", {sp::number(1), sp::number(2), sp::number(3), sp::number(4), sp::number(5)}})
                   .result == sp::Result::bad,
           "too many values");
    s = sp::say(sp::Stems{{"eng_gap_ahd", "eng_time_s_12"}});
    expect(s.result == sp::Result::ok && fake.said().back() == "eng_gap_ahd eng_time_s_12", "say stems");
    expect(sp::say(sp::Stems{}).result == sp::Result::bad, "no stems");
    expect(sp::has_event("eng_gap_ahd") && !sp::has_stem("eng_gap_ahd_09"), "has_event, has_stem");
    expect(sp::mute("engineer", sp::CATEGORY_RADIO) == sp::Result::ok && fake.muted().size() == 1, "mute");
    expect(sp::unmute("engineer", sp::CATEGORY_RADIO) == sp::Result::ok && sp::unmute("engineer") == sp::Result::unknown,
           "unmute");
    expect(sp::mute_event("eng_radiocheck") == sp::Result::ok && fake.muted_events().count("eng_radiocheck") &&
               sp::unmute_event("eng_radiocheck") == sp::Result::ok && sp::unmute_event("eng_radiocheck") == sp::Result::unknown,
           "mute_event, unmute_event");
    std::vector<std::string> dropped;
    swofty::events::on<sp::events::Dropped>().after(
        [&](const sp::events::Dropped &l, const swofty::events::Context &) { dropped.push_back(std::string(sp::stem(l))); });
    fake.dropped(3, "engineer1", "eng_radiocheck_02");
    expect(dropped.size() == 1 && dropped[0] == "eng_radiocheck_02", "speech.line.dropped reaches a handler");
    fake.set_table_present(false);
    expect(sp::mute("engineer") == sp::Result::off && sp::say("eng_gap_ahd").result == sp::Result::off,
           "a core without the table answers off");
}

static void test_wem()
{
    std::vector<int16_t> mono{1, -2, 3, -4};
    std::vector<uint8_t> w = sc::wem_pcm(48000, 1, mono.data(), mono.size());
    auto u16 = [&](size_t at) { return uint32_t(w[at] | w[at + 1] << 8); };
    auto u32 = [&](size_t at) { return u16(at) | u16(at + 2) << 16; };
    expect(w.size() == 12 + 8 + 0x18 + 8 + 8 && !memcmp(w.data(), "RIFF", 4) && u32(4) == w.size() - 8 &&
               !memcmp(w.data() + 8, "WAVE", 4),
           "a RIFF/WAVE the size of its chunks");
    expect(!memcmp(w.data() + 12, "fmt ", 4) && u32(16) == 0x18 && u16(20) == 0xfffe && u16(22) == 1 && u32(24) == 48000 &&
               u32(28) == 96000 && u16(32) == 2 && u16(34) == 16 && u16(36) == 6 && u32(40) == 0x4101,
           "Wwise's PCM fmt: extensible, cbSize 6, mono centre channel config");
    expect(!memcmp(w.data() + 44, "data", 4) && u32(48) == 8 && int16_t(u16(52)) == 1 && int16_t(u16(58)) == -4, "the samples");
    std::vector<int16_t> stereo{1, 2, 3, 4};
    std::vector<uint8_t> s2 = sc::wem_pcm(22050, 2, stereo.data(), stereo.size());
    expect(s2.size() > 44 && (s2[40] | s2[41] << 8) == 0x3102, "stereo: left and right");
    expect(sc::wem_pcm(48000, 2, mono.data(), 3).empty() && sc::wem_pcm(48000, 3, mono.data(), 3).empty() &&
               sc::wem_pcm(0, 1, mono.data(), 4).empty(),
           "odd sample counts, 3 channels and no rate are refused");
}

static void test_carriers()
{
    sc::Carriers c;
    auto media = std::make_shared<const std::vector<uint8_t>>(std::vector<uint8_t>{1, 2, 3});
    expect(!c.any(), "no carriers at first");
    int a = c.begin(0x80000001, media, "eng_radiocheck", 10.0);
    expect(a == 0 && c.any() && c.state(a) == sc::CarryState::asked, "a slot is asked for");
    bool cancelled = true;
    expect(c.match(0x1000, 5, "eng_gap_ahd_01", 10.1, cancelled) == -1, "another event's line is not the carrier");
    expect(c.match(0x1000, 7, "Eng_RadioCheck_04", 10.1, cancelled) == a && !cancelled && c.state(a) == sc::CarryState::posted,
           "the carrier event's line binds the slot before the request returns");
    c.requested(a, 7);
    expect(c.match(0x1000, 7, "", 10.2, cancelled) == a, "the bound line matches again on its second post");
    expect(c.media(a) == media, "the slot holds the media");
    uint32_t id = 7, state = 1;
    bool readable = true;
    auto read = [&](uintptr_t, uint32_t &i, uint32_t &st) {
        i = id;
        st = state;
        return readable;
    };
    std::vector<sc::CarryEnd> ends;
    c.tick(10.3, read, ends);
    expect(ends.empty() && c.state(a) == sc::CarryState::posted, "posted, not playing yet");
    state = sc::STATE_PLAYING;
    c.tick(10.5, read, ends);
    expect(ends.empty() && c.state(a) == sc::CarryState::playing, "playing at state 6");
    state = sc::STATE_WWISE_ENDED;
    c.tick(14.0, read, ends);
    expect(ends.size() == 1 && ends[0].radio == 0x80000001 && ends[0].finished && c.state(a) == sc::CarryState::ended,
           "the end of the game's line ends the radio line, once");
    c.tick(15.0, read, ends);
    expect(ends.size() == 1 && c.any(), "reported once, kept a while");
    c.tick(14.0 + sc::CARRY_KEEP_SECONDS, read, ends);
    expect(c.state(a) == sc::CarryState::free && !c.any(), "freed after the keep time");

    int b = c.begin(0x80000002, media, "eng_radiocheck", 20.0);
    c.requested(b, 42);
    expect(c.match(0x2000, 41, "eng_radiocheck_02", 20.1, cancelled) == -1, "with a request id only that line matches");
    expect(c.match(0x2000, 42, "eng_radiocheck_02", 20.1, cancelled) == b, "the request id matches");
    id = 43;
    ends.clear();
    c.tick(20.2, read, ends);
    expect(ends.size() == 1 && !ends[0].finished, "a slot reused before it played never played");

    int d = c.begin(0x80000003, media, "eng_radiocheck", 30.0);
    expect(c.stop(0x80000003), "stop before the game posts it");
    expect(c.match(0x3000, 9, "eng_radiocheck_01", 30.1, cancelled) == d && cancelled, "the line comes in cancelled");
    ends.clear();
    c.tick(30.0 + sc::CARRY_ASK_SECONDS + 1, read, ends);
    expect(ends.empty(), "a stopped line is not reported again");

    sc::Carriers e;
    int f = e.begin(1, media, "eng_radiocheck", 0.0);
    ends.clear();
    e.tick(sc::CARRY_ASK_SECONDS + 0.5, read, ends);
    expect(f == 0 && ends.size() == 1 && !ends[0].finished, "a carrier the game never posts fails");
    for (size_t i = 0; i < sc::CARRY_SLOTS; i++)
        e.begin(uint32_t(10 + i), media, "eng_radiocheck", 100.0);
    expect(e.begin(99, media, "eng_radiocheck", 100.0) == -1, "full");
}

int main()
{
    test_wem();
    test_carriers();
    test_compose();
    test_names();
    test_table();
    test_mutes();
    test_ours();
    test_retire();
    test_sdk();
    printf(fails ? "speech control test: %d failure(s)\n" : "speech control test: ok\n", fails);
    return fails ? 1 : 0;
}
