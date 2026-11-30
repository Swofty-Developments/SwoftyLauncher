#include "core/audio/speech_control_logic.hpp"
#include "core/audio/speech_logic.hpp"
#include "core/hooks/core_events.hpp"
#include "core/runtime/build.hpp"
#include "core/runtime/build_proof.hpp"
#include "core/runtime/loader/core_sets.hpp"
#include "core/runtime/loader/introspection.hpp"
#include "core/runtime/loader/mixin_gate.hpp"
#include "core/runtime/runtime.hpp"
#include "core/runtime/settings.hpp"

#include <safetyhook.hpp>
#include "core/runtime/stage.hpp"

#include <windows.h>

#include <swofty/game/audio.hpp>
#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

// Speech events (core/audio/speech_logic.hpp, docs/reference/std/speech.md): a wrap of Game_SpeechSystem_PostLine at
// priority -100, below the addons' wraps and the characters voice mute, so a line an addon's wrap does not pass on
// fires nothing. The wrap reads the line after the game has posted it and queues it; the flow tick fires speech.line, speech.line.timed and
// speech.line.end. On with the feature events, on a build where the speech line layout is proven;
// SWOFTY_SPEECH_EVENTS=0 turns it off. The log names the first 4 posted lines; SWOFTY_SPEECH_LOG=all names every line
// (speaker, category and stem), to find which stem a talking point or a cutscene plays.
//
// Speech control (core/audio/speech_control_logic.hpp, the SwoftyCoreSpeech export): the same wrap holds back a line an
// addon's mute covers before the game posts it (no Wwise event, so no audio and no radio beep; its subtitle stem is
// cleared for that call, so the caller's subtitle record is empty) and the flow tick retires it by moving its state from
// playing (6) to 8, what the audio engine's end callback writes, so the game's speech update runs its finished
// handlers as if it had played; speech.line.dropped fires for it. say_event and say_stems ask the game's speech request
// interface (the object at [global]+0xb0 that the game's engineer and cutscenes request their lines from: vtable +0x90
// available, +0x98 request(name, preload, flag) -> request id) for each part, after pointing a multi-variant event's
// last-said index (speech_control_logic.hpp) at the variant before the one asked for.

namespace {

namespace game = swofty::game;
static_assert(offsetof(game::SpeechSystem, speakers) == swofty_core::speech::SPEAKERS);
static_assert(offsetof(game::SpeechSystem, speaker_count) == swofty_core::speech::SPEAKER_COUNT);
static_assert(offsetof(game::SpeechSpeaker, name) == swofty_core::speech::SPEAKER_NAME);
static_assert(offsetof(game::SpeechLine, speaker) == swofty_core::speech::LINE_SPEAKER);
static_assert(offsetof(game::SpeechLine, duration_ms) == swofty_core::speech::LINE_DURATION);
static_assert(offsetof(game::SpeechLine, id) == swofty_core::speech::LINE_ID);
static_assert(offsetof(game::SpeechLine, subtitle_stem) == swofty_core::speech::LINE_STEM);
static_assert(offsetof(game::SpeechLine, category) == swofty_core::speech::LINE_CATEGORY);
static_assert(offsetof(game::SpeechLine, state) == swofty_core::speech::LINE_STATE);

namespace bp = runtime::build_proof;
namespace sl = swofty_core::speech;
namespace mem = swofty::mem;

constexpr const char *MIXIN = "swofty_core.dll (speech events)";
constexpr const char *POST_FN = "Game_SpeechSystem_PostLine";
constexpr const char *const BINDINGS[] = {POST_FN};
constexpr bp::Proof LAYOUT{"the speech line layout (line +0x80 speaker index, +0x88 duration, +0x8c id, +0x138 subtitle stem, "
                           "+0x140 category, +0x144 state; the speech system's speaker table +0x728 and count +0x7cc)",
                           bp::bit(bp::Build::kb) | bp::bit(bp::Build::steam_1_0_145)};
constexpr bp::Gate GATE{"[speech] voice line events", &LAYOUT, BINDINGS};
constexpr int32_t PRIORITY = -100;

using PostLine = void(void *speech, void *line, uint8_t retrigger);
using VoAvailable = bool(void *iface);
using VoRequest = uint32_t(void *iface, const char *event, uint8_t preload, uint8_t flag);

namespace sc = swofty_core::speech_control;

constexpr bp::Proof CONTROL{"the speech request interface ([global]+0xb0; vtable +0x90 available, +0x98 request by event "
                            "name; +0xa0 -> +0xc30 the speech system) and the speech event table (speech +0x6e8 to "
                            "+0x71c; a record's variants +0x10/+0x18, last index +0x30, backwards +0x38)",
                            bp::bit(bp::Build::kb) | bp::bit(bp::Build::steam_1_0_145)};
constexpr bp::Gate CONTROL_GATE{"[speech] saying the game's own lines", &CONTROL};
constexpr runtime::Sig VO_GLOBAL{"the speech request interface global",
                                 "56 57 48 83 EC 28 48 8B 05 ?? ?? ?? ?? 48 8B B0 B0 00 00 00 48 85 F6 74 ?? 8B B9 20 05 00 00",
                                 0x601db08, runtime::Sig::riprel, 6, 9, 7};
constexpr uintptr_t VO_IFACE = 0xb0, VO_OWNER = 0xa0, VO_SPEECH = 0xc30, VT_AVAILABLE = 0x90, VT_REQUEST = 0x98;
constexpr uint32_t LOG_DROPPED = 8;
constexpr uintptr_t LINE_REQUEST_KEY = 0x18;

constexpr runtime::Sig AK_POST{"AK::SoundEngine::PostEvent by id",
                               "48 8B C4 48 89 58 08 48 89 68 10 48 89 70 18 4C 89 70 20 41 57 48 83 EC 70 45 33 D2 49 8B F1 "
                               "41 8B E8 4C 8B F2 44 8B F9 44 39 94 24 A8 00 00 00",
                               0x4908830};
constexpr char CARRY_EVENT[] = "eng_radiocheck";
constexpr uint32_t AK_CODEC_PCM = 1, LOG_CARRIED = 20;

struct AkExternalSource {
    uint32_t cookie, codec;
    const wchar_t *file;
    const void *memory;
    uint32_t memory_size, file_id;
};
static_assert(sizeof(AkExternalSource) == 32);

using AkPostEvent = uint32_t(uint32_t event, uint64_t object, uint32_t flags, void *callback, void *cookie, uint32_t externals,
                             AkExternalSource *sources, uint32_t playing);

PostLine *post_orig = nullptr;
runtime::loader::MixinGate gate;
std::atomic<bool> wanted{false}, armed{false};
sl::Tracker tracker;
std::atomic<uint32_t> posted{0};
sc::Mutes mutes;
sc::Ours ours;
sc::Retirer retirer;
std::atomic<uint32_t> dropped_count{0};
std::atomic<uintptr_t> vo_global{0};
std::atomic<bool> vo_tried{false};
std::mutex say_lock;
sc::Carriers carriers;
safetyhook::InlineHook h_post;
std::mutex post_hook_lock;
std::atomic<bool> post_hook_failed{false};
std::atomic<uint32_t> carried_count{0};
std::mutex carry_ends_lock;
std::vector<sc::CarryEnd> carry_ends;
thread_local const std::vector<uint8_t> *carry_media = nullptr;
char carry_stems[sc::CARRY_SLOTS][24];
bool carry_subtitle[sc::CARRY_SLOTS];

double now() { return double(GetTickCount64()) / 1000.0; }

bool switched_on()
{
    char v[8] = {};
    DWORD n = GetEnvironmentVariableA("SWOFTY_SPEECH_EVENTS", v, sizeof v);
    return !(n && n < sizeof v && !strcmp(v, "0"));
}

// SWOFTY_SPEECH_LOG=all: log every posted line, not only the first 4. Read once.
bool log_all()
{
    static const bool on = [] {
        char v[8] = {};
        DWORD n = GetEnvironmentVariableA("SWOFTY_SPEECH_LOG", v, sizeof v);
        return n && n < sizeof v && !_stricmp(v, "all");
    }();
    return on;
}

bool rd_str(uintptr_t at, std::string &out, size_t max) { return mem::c_string(at, out, max); }

swofty::speech::events::Line line_payload(const sl::Posted &p)
{
    swofty::speech::events::Line l{};
    l.size = sizeof l;
    l.payload_version = swofty::speech::events::Line::version;
    l.id = p.id;
    l.speaker_index = p.speaker_index;
    l.category = p.category;
    l.retrigger = p.retrigger;
    l.reason = swofty::speech::End::finished;
    sl::copy_text(l.speaker, sizeof l.speaker, p.speaker);
    sl::copy_text(l.stem, sizeof l.stem, p.stem);
    return l;
}

uint64_t request_key(void *line)
{
    uint64_t key = 0;
    return mem::read(reinterpret_cast<uintptr_t>(line) - LINE_REQUEST_KEY, key) ? key : 0;
}

bool hold_back(void *speech, void *line, uint8_t retrigger)
{
    sl::Posted p;
    auto rd = [](uintptr_t at, auto &v) { return mem::read(at, v); };
    double t = now();
    if (!sl::capture(reinterpret_cast<uintptr_t>(speech), reinterpret_cast<uintptr_t>(line), retrigger, t, rd, rd_str, p))
        return false;
    if (!mutes.muted(p.speaker, p.category, p.stem, request_key(line)) || ours.exempt(p.id, p.stem, t))
        return false;
    *reinterpret_cast<const char **>(reinterpret_cast<uintptr_t>(line) + sl::LINE_STEM) = nullptr;
    sc::Muted m{reinterpret_cast<uintptr_t>(line), p.id, t, line_payload(p), false};
    if (retirer.add(m) && ++dropped_count <= LOG_DROPPED)
        swofty::log("[speech] line %u held back by a mute: speaker %s, category %u, stem %s", p.id,
                    p.speaker.empty() ? "?" : p.speaker.c_str(), unsigned(p.category), p.stem.empty() ? "(none)" : p.stem.c_str());
    return true;
}

uint32_t post_event_hook(uint32_t event, uint64_t object, uint32_t flags, void *callback, void *cookie, uint32_t externals,
                         AkExternalSource *sources, uint32_t playing)
{
    const std::vector<uint8_t> *media = carry_media;
    if (media && externals == 1 && sources) {
        carry_media = nullptr;
        AkExternalSource own = sources[0];
        own.codec = AK_CODEC_PCM;
        own.file = nullptr;
        own.memory = media->data();
        own.memory_size = uint32_t(media->size());
        own.file_id = 0;
        return h_post.call<uint32_t>(event, object, flags, callback, cookie, externals, &own, playing);
    }
    return h_post.call<uint32_t>(event, object, flags, callback, cookie, externals, sources, playing);
}

bool post_hook()
{
    std::lock_guard<std::mutex> g(post_hook_lock);
    if (h_post)
        return true;
    if (post_hook_failed.load())
        return false;
    uintptr_t at = runtime::holds(CONTROL_GATE) ? runtime::find(AK_POST, "speech carry", "speech") : 0;
    if (!at) {
        post_hook_failed = true;
        swofty::log("[speech] radio through the game's engineer is off: AK::SoundEngine::PostEvent was not found");
        return false;
    }
    auto r = safetyhook::InlineHook::create(reinterpret_cast<void *>(at), reinterpret_cast<void *>(&post_event_hook));
    if (!r) {
        post_hook_failed = true;
        swofty::log("[speech] radio through the game's engineer is off: the hook on AK::SoundEngine::PostEvent failed");
        return false;
    }
    h_post = std::move(*r);
    swofty::log("[speech] radio through the game's engineer: AK::SoundEngine::PostEvent hooked at base+0x%llx",
                (unsigned long long)(at - swofty::api->module_base()));
    return true;
}

void carry(void *speech, void *line, uint8_t retrigger, int slot, const sl::Posted &p, bool cancelled)
{
    uintptr_t l = reinterpret_cast<uintptr_t>(line);
    if (cancelled) {
        *reinterpret_cast<const char **>(l + sl::LINE_STEM) = nullptr;
        retirer.add(sc::Muted{l, p.id, now(), line_payload(p), true});
        swofty::log("[speech] carrier line %u held back: its radio line stopped before the game posted it", p.id);
        return;
    }
    *reinterpret_cast<const char **>(l + sl::LINE_STEM) = carry_subtitle[slot] ? carry_stems[slot] : nullptr;
    sc::Carriers::Media media = carriers.media(slot);
    carry_media = media.get();
    post_orig(speech, line, retrigger);
    bool handed = media && !carry_media;
    carry_media = nullptr;
    if (handed || retrigger) {
        uint32_t n = ++carried_count;
        if (n <= LOG_CARRIED || log_all())
            swofty::log("[speech] carrier line %u (slot %d, %s) posted with retrigger %u: %s", p.id, slot,
                        p.stem.empty() ? "no stem" : p.stem.c_str(), unsigned(retrigger),
                        handed ? "the radio clip went to Wwise in place of the game's file" : "no Wwise post in this call");
    }
}

void post_entry(void *speech, void *line, uint8_t retrigger)
{
    if (line && carriers.any()) {
        sl::Posted p;
        auto rd = [](uintptr_t at, auto &v) { return mem::read(at, v); };
        double t = now();
        bool cancelled = false;
        if (sl::capture(reinterpret_cast<uintptr_t>(speech), reinterpret_cast<uintptr_t>(line), retrigger, t, rd, rd_str, p))
            if (int slot = carriers.match(reinterpret_cast<uintptr_t>(line), p.id, p.stem, t, cancelled); slot >= 0) {
                carry(speech, line, retrigger, slot, p, cancelled);
                return;
            }
    }
    if (line && mutes.any() && hold_back(speech, line, retrigger))
        return;
    post_orig(speech, line, retrigger);
    if (line) {
        sl::Posted p;
        auto rd = [](uintptr_t at, auto &v) { return mem::read(at, v); };
        if (sl::capture(reinterpret_cast<uintptr_t>(speech), reinterpret_cast<uintptr_t>(line), retrigger, now(), rd, rd_str,
                        p)) {
            uint32_t n = ++posted;
            if (n <= 4 || log_all())
                swofty::log("[speech] line %u posted: speaker %s, category %u, stem %s, request key %016llx", p.id,
                            p.speaker.empty() ? "?" : p.speaker.c_str(), unsigned(p.category),
                            p.stem.empty() ? "(none)" : p.stem.c_str(), (unsigned long long)request_key(line));
            tracker.post(std::move(p));
        }
    }
}

sl::Read read_line(uintptr_t line)
{
    sl::Read r;
    r.ok = mem::read(line + sl::LINE_ID, r.id) && mem::read(line + sl::LINE_DURATION, r.duration_ms) &&
           mem::read(line + sl::LINE_STATE, r.state);
    return r;
}

void emit(const sl::Moment &m)
{
    namespace se = swofty::speech::events;
    switch (m.kind) {
    case sl::Kind::line: {
        se::Line p = m.payload;
        swofty_core::hooks::events::speech_line(p);
        break;
    }
    case sl::Kind::timed: {
        se::Timed p;
        static_cast<se::Line &>(p) = m.payload;
        swofty_core::hooks::events::speech_line_timed(p);
        break;
    }
    case sl::Kind::ended: {
        se::Ended p;
        static_cast<se::Line &>(p) = m.payload;
        swofty_core::hooks::events::speech_line_end(p);
        break;
    }
    }
}

std::vector<runtime::CoreMixins> speech_mixins()
{
    std::vector<runtime::CoreMixins> out;
    if (gate.offered() || !runtime::code_ready())
        return out;
    gate.offer();
    if (!runtime::enabled("events", nullptr))
        return out;
    if (!switched_on()) {
        swofty::log("[speech] voice line events off (SWOFTY_SPEECH_EVENTS=0)");
        return out;
    }
    if (!runtime::holds(GATE))
        return out;
    wanted = true;
    out.push_back({MIXIN, {{POST_FN, SWOFTY_MIXIN_WRAP, PRIORITY, (void *)&post_entry, (void **)&post_orig}}});
    return out;
}

void speech_commit()
{
    if (!wanted || !gate.settle())
        return;
    armed = runtime::core_mixins_active(MIXIN);
    swofty::log("[speech] voice line events %s",
                runtime::loader::install_state(armed.load(), "armed: speech.line, speech.line.timed and speech.line.end "
                                                             "fire from Game_SpeechSystem_PostLine"));
}

sc::Retire retire_step(uintptr_t line, uint32_t id)
{
    uint32_t cur = 0, state = 0;
    if (!mem::read(line + sl::LINE_ID, cur) || cur != id || !mem::read(line + sl::LINE_STATE, state))
        return sc::Retire::gone;
    if (state >= sc::STATE_WWISE_ENDED)
        return sc::Retire::done;
    if (state != sc::STATE_PLAYING)
        return sc::Retire::wait;
    auto *at = reinterpret_cast<volatile LONG *>(line + sl::LINE_STATE);
    if (InterlockedCompareExchange(at, LONG(sc::STATE_WWISE_ENDED), LONG(sc::STATE_PLAYING)) != LONG(sc::STATE_PLAYING))
        return sc::Retire::wait;
    static std::atomic<uint32_t> retired{0};
    if (++retired <= LOG_DROPPED || log_all())
        swofty::log("[speech] muted line %u retired: state 6 -> 8", id);
    return sc::Retire::done;
}

void fire_dropped(const swofty::speech::events::Line &l)
{
    swofty::speech::events::Dropped p;
    static_cast<swofty::speech::events::Line &>(p) = l;
    swofty_core::hooks::events::speech_line_dropped(p);
}

void retire_lost(const sc::Muted &m)
{
    uint32_t state = 0;
    mem::read(m.line + sl::LINE_STATE, state);
    swofty::log("[speech] muted line %u never reached playing (state %u); left to the game", m.id, state);
}

struct Vo {
    void *iface = nullptr;
    uintptr_t vtable = 0, speech = 0;
};

uintptr_t vo_slot()
{
    if (!vo_tried.exchange(true)) {
        if (runtime::holds(CONTROL_GATE))
            vo_global = runtime::find(VO_GLOBAL, "speech control", "speech");
        swofty::log("[speech] saying the game's own lines %s", vo_global.load() ? "is on" : "is off");
    }
    return vo_global.load();
}

bool vo(Vo &out)
{
    uintptr_t slot = vo_slot(), g = 0, iface = 0, vt = 0, owner = 0, speech = 0;
    if (!slot || !mem::read(slot, g) || !g || !mem::read(g + VO_IFACE, iface) || !iface || !mem::read(iface, vt) || !vt)
        return false;
    if (!mem::read(iface + VO_OWNER, owner) || !owner || !mem::read(owner + VO_SPEECH, speech) || !speech)
        return false;
    out = {reinterpret_cast<void *>(iface), vt, speech};
    return true;
}

template <class F> F *slot_fn(const Vo &v, uintptr_t off)
{
    uintptr_t fn = 0;
    return mem::read(v.vtable + off, fn) && fn ? reinterpret_cast<F *>(fn) : nullptr;
}

auto guarded() { return [](uintptr_t at, auto &v) { return mem::read(at, v); }; }

std::string caller(const void *from)
{
    std::string dll;
    return settings_addon(from, dll);
}

int say_parts(const std::vector<sc::Part> &parts, const std::string &addon, uint32_t *id)
{
    if (id)
        *id = 0;
    std::lock_guard<std::mutex> g(say_lock);
    Vo v;
    if (!vo(v))
        return SWOFTY_SPEECH_OFF;
    auto *available = slot_fn<VoAvailable>(v, VT_AVAILABLE);
    auto *request = slot_fn<VoRequest>(v, VT_REQUEST);
    if (!available || !request || !available(v.iface))
        return SWOFTY_SPEECH_OFF;
    auto rd = guarded();
    std::vector<uintptr_t> records;
    for (const sc::Part &p : parts) {
        uintptr_t rec = sc::find_event(rd, v.speech, sc::event_key(p.event));
        if (!rec || (p.variant >= 0 && !sc::sayable(rd, rec, p.variant)))
            return SWOFTY_SPEECH_UNKNOWN;
        records.push_back(rec);
    }
    for (size_t i = 0; i < parts.size(); i++) {
        const sc::Part &p = parts[i];
        if (p.variant >= 0) {
            sc::Variants vs = sc::variants(rd, records[i]);
            uint8_t backwards = 0;
            rd(records[i] + sc::RECORD_BACKWARDS, backwards);
            *reinterpret_cast<volatile uint64_t *>(records[i] + sc::RECORD_INDEX) =
                sc::index_before(uint64_t(p.variant), vs.count, backwards != 0);
        }
        ours.expect(p.event, now());
        uint32_t got = request(v.iface, p.event.c_str(), 0, 0);
        ours.said(got);
        if (log_all() || i == 0)
            swofty::log("[speech] %s said %s%s%d: request %u", addon.c_str(), p.event.c_str(), p.variant >= 0 ? "#" : "",
                        p.variant, got);
        if (!got)
            return i ? SWOFTY_SPEECH_OK : SWOFTY_SPEECH_UNKNOWN;
        if (i == 0 && id)
            *id = got;
    }
    return SWOFTY_SPEECH_OK;
}

int c_mute(const char *speaker, uint8_t category)
{
    std::string addon = caller(__builtin_return_address(0));
    if (addon.empty())
        return SWOFTY_SPEECH_NO_ADDON;
    if (!armed.load())
        return SWOFTY_SPEECH_OFF;
    int r = mutes.add(addon, speaker ? speaker : "", category);
    swofty::log("[speech] %s mutes %s (category %u): %d", addon.c_str(), speaker ? speaker : "", unsigned(category), r);
    return r;
}

int c_unmute(const char *speaker, uint8_t category)
{
    std::string addon = caller(__builtin_return_address(0));
    if (addon.empty())
        return SWOFTY_SPEECH_NO_ADDON;
    int r = mutes.remove(addon, speaker ? speaker : "", category);
    swofty::log("[speech] %s unmutes %s (category %u): %d", addon.c_str(), speaker ? speaker : "", unsigned(category), r);
    return r;
}

int c_mute_event(const char *event)
{
    std::string addon = caller(__builtin_return_address(0));
    if (addon.empty())
        return SWOFTY_SPEECH_NO_ADDON;
    if (!armed.load())
        return SWOFTY_SPEECH_OFF;
    int r = mutes.add_event(addon, event ? event : "");
    swofty::log("[speech] %s mutes event %s: %d", addon.c_str(), event ? event : "", r);
    return r;
}

int c_unmute_event(const char *event)
{
    std::string addon = caller(__builtin_return_address(0));
    if (addon.empty())
        return SWOFTY_SPEECH_NO_ADDON;
    int r = mutes.remove_event(addon, event ? event : "");
    swofty::log("[speech] %s unmutes event %s: %d", addon.c_str(), event ? event : "", r);
    return r;
}

int c_say_event(const char *event, const SwoftySpeechValue *values, uint32_t count, uint32_t *id)
{
    std::string addon = caller(__builtin_return_address(0));
    if (id)
        *id = 0;
    if (addon.empty())
        return SWOFTY_SPEECH_NO_ADDON;
    if (!event || !sc::name_ok(event) || count > SWOFTY_SPEECH_VALUES || (count && !values))
        return SWOFTY_SPEECH_BAD;
    std::vector<sc::Part> parts{{event, -1}};
    for (uint32_t i = 0; i < count; i++)
        if (!sc::compose(values[i].kind, values[i].value, parts))
            return SWOFTY_SPEECH_BAD;
    if (parts.size() > SWOFTY_SPEECH_PARTS * 2)
        return SWOFTY_SPEECH_BAD;
    return say_parts(parts, addon, id);
}

int c_say_stems(const char *const *stems, uint32_t count, uint32_t *id)
{
    std::string addon = caller(__builtin_return_address(0));
    if (id)
        *id = 0;
    if (addon.empty())
        return SWOFTY_SPEECH_NO_ADDON;
    if (!stems || !count || count > SWOFTY_SPEECH_PARTS)
        return SWOFTY_SPEECH_BAD;
    for (uint32_t i = 0; i < count; i++) {
        sc::Part p;
        if (!stems[i] || !sc::parse_part(stems[i], p))
            return SWOFTY_SPEECH_BAD;
    }
    Vo v;
    if (!vo(v))
        return SWOFTY_SPEECH_OFF;
    std::vector<sc::Part> parts;
    for (uint32_t i = 0; i < count; i++) {
        sc::Part p;
        if (!sc::resolve(guarded(), rd_str, v.speech, stems[i], p))
            return SWOFTY_SPEECH_UNKNOWN;
        parts.push_back(std::move(p));
    }
    return say_parts(parts, addon, id);
}

int c_has_event(const char *event)
{
    Vo v;
    return event && sc::name_ok(event) && vo(v) && sc::find_event(guarded(), v.speech, sc::event_key(event)) ? 1 : 0;
}

int c_has_stem(const char *stem)
{
    Vo v;
    sc::Part p;
    return stem && vo(v) && sc::resolve(guarded(), rd_str, v.speech, stem, p) ? 1 : 0;
}

constinit const SwoftySpeech control_table{sizeof(SwoftySpeech), SWOFTY_SPEECH_VERSION, c_mute,      c_unmute,
                                           c_say_event,          c_say_stems,           c_has_event, c_has_stem,
                                           c_mute_event,         c_unmute_event};

runtime::loader::FunctionSet speech_core_set{runtime::loader::CoreSetId::speech, speech_mixins, speech_commit};

}

bool runtime::speech_live() { return armed.load() || (wanted.load() && !gate.settled()); }

bool runtime::speech_radio_active() { return armed.load() && tracker.radio_active(); }

void runtime::speech_tick()
{
    if (!armed.load())
        return;
    tracker.tick(now(), runtime::session_serial(), read_line, emit);
    retirer.tick(now(), retire_step, fire_dropped, retire_lost);
    if (carriers.any()) {
        std::vector<sc::CarryEnd> ends;
        carriers.tick(
            now(),
            [](uintptr_t line, uint32_t &id, uint32_t &state) {
                return mem::read(line + sl::LINE_ID, id) && mem::read(line + sl::LINE_STATE, state);
            },
            ends);
        if (!ends.empty()) {
            std::lock_guard<std::mutex> g(carry_ends_lock);
            carry_ends.insert(carry_ends.end(), ends.begin(), ends.end());
        }
    }
}

bool runtime::speech_carry(uint32_t radio, const int16_t *samples, size_t count, uint32_t rate, uint16_t channels,
                           const std::string &text)
{
    if (!armed.load() || !post_hook())
        return false;
    auto media = std::make_shared<const std::vector<uint8_t>>(sc::wem_pcm(rate, channels, samples, count));
    if (media->empty())
        return false;
    std::lock_guard<std::mutex> g(say_lock);
    Vo v;
    if (!vo(v))
        return false;
    auto *available = slot_fn<VoAvailable>(v, VT_AVAILABLE);
    auto *request = slot_fn<VoRequest>(v, VT_REQUEST);
    if (!available || !request || !available(v.iface) || !sc::find_event(guarded(), v.speech, sc::event_key(CARRY_EVENT)))
        return false;
    int slot = carriers.begin(radio, media, CARRY_EVENT, now());
    if (slot < 0)
        return false;
    snprintf(carry_stems[slot], sizeof carry_stems[slot], "swofty_radio_%d", slot);
    std::string key = std::string("lng_subtitle_") + carry_stems[slot];
    carry_subtitle[slot] = runtime::lang_batch({runtime::LangOp{false, "*", key, text.c_str()}}) == 0;
    uint32_t got = request(v.iface, CARRY_EVENT, 0, 0);
    if (!got) {
        carriers.fail(slot);
        swofty::log("[speech] radio line %08x: the game refused the carrier event %s", radio, CARRY_EVENT);
        return false;
    }
    carriers.requested(slot, got);
    if (carried_count.load() < LOG_CARRIED || log_all())
        swofty::log("[speech] radio line %08x goes through the game's engineer: carrier %s request %u, slot %d, %zu bytes of "
                    "PCM, subtitle %s",
                    radio, CARRY_EVENT, got, slot, media->size(), carry_subtitle[slot] ? "on" : "off (no string override)");
    return true;
}

void runtime::speech_carry_stop(uint32_t radio) { carriers.stop(radio); }

void runtime::speech_carry_ends(std::vector<std::pair<uint32_t, bool>> &out)
{
    std::lock_guard<std::mutex> g(carry_ends_lock);
    for (const sc::CarryEnd &e : carry_ends)
        out.emplace_back(e.radio, e.finished);
    carry_ends.clear();
}

extern "C" __declspec(dllexport) const SwoftySpeech *SwoftyCoreSpeech(void) { return &control_table; }
