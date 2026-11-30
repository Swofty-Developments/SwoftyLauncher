#include "core/audio/voice_logic.hpp"
#include "core/hooks/core_events.hpp"
#include "core/runtime/build.hpp"
#include "core/runtime/build_proof.hpp"
#include "core/runtime/loader/core_sets.hpp"
#include "core/runtime/loader/introspection.hpp"
#include "core/runtime/loader/mixin_gate.hpp"
#include "core/runtime/runtime.hpp"
#include "core/runtime/settings.hpp"
#include "core/runtime/stage.hpp"

#include <windows.h>

#include <swofty/mixin.hpp>

#include <atomic>
#include <cstring>
#include <deque>
#include <mutex>
#include <optional>
#include <string>

// Voice commands (core/audio/voice_logic.hpp, docs/reference/std/voice.md, re/db/subsystems/voice.md): the game's own
// voice commands with an addon in place of the game's speech recogniser. The core wraps Voice_Create_Recogniser_Thunk:
// when an addon registered as the recogniser before the game sets up speech recognition, the wrap hands back the
// core's recogniser instead of the Speech Platform one. The game then gives it its keyword lists and calls it to start
// and stop listening as the Talk binding and the voice panel decide. The core tells the addon, takes back the text it
// heard, and on the game's next speech update posts the matching command's result through the module's own result
// callback, so the game's own path runs (the panel, the command, the engineer's answer). Other text fires
// voice.command; a handled one shows as recognised through the module's UI action callback (RecognisedHidden),
// anything else as not recognised (the game's default keyword). Without a recogniser the game keeps its own.
// SWOFTY_VOICE=0 turns it off.

namespace {

namespace bp = runtime::build_proof;
namespace vl = swofty_core::voice;
namespace vc = swofty::voice;

constexpr const char *MIXIN = "swofty_core.dll (voice commands)";
constexpr const char *CREATE_FN = "Voice_Create_Recogniser_Thunk";
constexpr const char *const BINDINGS[] = {CREATE_FN};
constexpr bp::Proof LAYOUT{"the speech module layout (config +0x8 status, +0x138 allocator, +0x170 result callback; "
                           "module +0x86b20 UI action callback, +0x86b28 its context; the 0x70-byte result)",
                           bp::bit(bp::Build::kb) | bp::bit(bp::Build::steam_1_0_145)};
constexpr bp::Gate GATE{"[voice] voice commands", &LAYOUT, BINDINGS};
constexpr int32_t PRIORITY = 0;
constexpr const char *NOUN = "swofty_voice_command";

using Create = void *(int32_t *config, void *node);
using PostResult = void(vl::GameResult *result);
using UiAction = void(void *ctx, uint32_t kind, uint32_t id, const char *noun, char flag);

Create *create_orig = nullptr;
runtime::loader::MixinGate gate;
std::atomic<bool> wanted{false}, armed{false}, installed{false}, game_kept{false}, listening{false};

struct Provider {
    std::string addon;
    void *user = nullptr;
    SwoftyVoiceListenFn listen = nullptr;
};

struct Heard {
    std::string text;
    float confidence;
};

std::mutex lock;
Provider provider;
bool set_up = false;
uint8_t *config = nullptr;
vl::Grammar grammar;
vl::Commands commands;
std::deque<vl::Action> actions;
std::deque<bool> listen_changes;
std::optional<Heard> heard_text;

bool switched_on()
{
    static const bool on = [] {
        char v[8] = {};
        DWORD n = GetEnvironmentVariableA("SWOFTY_VOICE", v, sizeof v);
        return !(n && n < sizeof v && !strcmp(v, "0"));
    }();
    return on;
}

bool on() { return switched_on() && runtime::enabled("events", nullptr); }

std::string caller(const void *from)
{
    std::string dll;
    return settings_addon(from, dll);
}

Provider current_provider()
{
    std::lock_guard<std::mutex> g(lock);
    return provider;
}

void tell_provider(bool open)
{
    {
        std::lock_guard<std::mutex> g(lock);
        listen_changes.push_back(open);
    }
    Provider p = current_provider();
    if (p.listen)
        p.listen(p.user, open ? 1 : 0);
}

void post(const vl::Action &a)
{
    auto fn = *reinterpret_cast<PostResult **>(config + vl::CONFIG_ON_RESULT);
    if (!fn)
        return;
    vl::GameResult r = vl::game_result(a.phrase, a.confidence);
    r.text_ptr = r.text;
    fn(&r);
}

void show_recognised()
{
    uint8_t *module = config - vl::MODULE_CONFIG;
    auto fn = *reinterpret_cast<UiAction **>(module + vl::MODULE_ON_UI_ACTION);
    void *ctx = *reinterpret_cast<void **>(module + vl::MODULE_ON_UI_ACTION_CTX);
    if (fn && ctx)
        fn(ctx, vl::UI_RECOGNISED_HIDDEN, 0, NOUN, 0);
}

void run(const vl::Action &a)
{
    switch (a.kind) {
    case vl::Action::Kind::post:
    case vl::Action::Kind::not_recognised:
        post(a);
        break;
    case vl::Action::Kind::recognised:
        show_recognised();
        break;
    }
}

struct Allocator {
    const void *const *vtable;
};

struct ConfigShim {
    uint8_t pad[vl::CONFIG_ALLOCATOR];
    Allocator *allocator;
};

struct Recogniser {
    const void *const *vtable;
};

void *a_free(void *, void *) { return nullptr; }

const void *const ALLOCATOR_VTABLE[8] = {(void *)&a_free, (void *)&a_free, (void *)&a_free, (void *)&a_free,
                                         (void *)&a_free, (void *)&a_free, (void *)&a_free, (void *)&a_free};
Allocator allocator{ALLOCATOR_VTABLE};
ConfigShim shim{{}, &allocator};

void *r_destroy(Recogniser *self, int)
{
    installed = false;
    swofty::log("[voice] the game released the core's recogniser");
    return self;
}

int r_update(Recogniser *)
{
    std::deque<vl::Action> due;
    {
        std::lock_guard<std::mutex> g(lock);
        due.swap(actions);
    }
    for (const vl::Action &a : due)
        run(a);
    return 0;
}

int r_add_list(Recogniser *, const char *name, const char *const *phrases)
{
    std::lock_guard<std::mutex> g(lock);
    grammar.add_list(name, phrases);
    return 0;
}

int r_commit(Recogniser *)
{
    std::lock_guard<std::mutex> g(lock);
    swofty::log("[voice] the game gave the core's recogniser %zu keyword list(s)", grammar.lists());
    return 0;
}

int r_set_active(Recogniser *, const uint64_t *hash, const char *const *phrases, int count)
{
    std::lock_guard<std::mutex> g(lock);
    grammar.set_active(hash ? *hash : 0, phrases, count);
    swofty::log("[voice] active list %s: %zu command(s)", grammar.active_name().c_str(), grammar.active_size());
    return 0;
}

bool r_has_active(Recogniser *)
{
    std::lock_guard<std::mutex> g(lock);
    return grammar.has_active();
}

int r_start(Recogniser *)
{
    bool was = listening.exchange(true);
    if (!was)
        tell_provider(true);
    return was ? 2 : 0;
}

int r_stop(Recogniser *)
{
    bool was = listening.exchange(false);
    if (was)
        tell_provider(false);
    return was ? 2 : 0;
}

int r_kind(Recogniser *) { return 2; }

ConfigShim *r_config(Recogniser *) { return &shim; }

const void *const RECOGNISER_VTABLE[10] = {(void *)&r_destroy, (void *)&r_update,     (void *)&r_add_list,
                                           (void *)&r_commit,  (void *)&r_set_active, (void *)&r_has_active,
                                           (void *)&r_start,   (void *)&r_stop,       (void *)&r_kind,
                                           (void *)&r_config};
Recogniser recogniser{RECOGNISER_VTABLE};

void *create_entry(int32_t *cfg, void *node)
{
    Provider p;
    {
        std::lock_guard<std::mutex> g(lock);
        set_up = true;
        p = provider;
    }
    if (!p.listen || !cfg) {
        game_kept = true;
        swofty::log("[voice] no addon recognises speech: the game keeps its own recogniser");
        return create_orig(cfg, node);
    }
    config = reinterpret_cast<uint8_t *>(cfg);
    *reinterpret_cast<int32_t *>(config + vl::CONFIG_STATUS) = vl::STATUS_READY;
    installed = true;
    swofty::log("[voice] %s recognises speech in place of the game's recogniser", p.addon.c_str());
    return &recogniser;
}

int v_recognise(const SwoftyVoiceRecogniser *r)
{
    std::string addon = caller(__builtin_return_address(0));
    if (!on())
        return SWOFTY_VOICE_OFF;
    if (addon.empty())
        return SWOFTY_VOICE_NO_ADDON;
    std::lock_guard<std::mutex> g(lock);
    if (!provider.addon.empty() && provider.addon != addon)
        return SWOFTY_VOICE_TAKEN;
    if (!r || r->size < sizeof(SwoftyVoiceRecogniser) || !r->listen) {
        provider = {};
        swofty::log("[voice] %s withdrew as the recogniser", addon.c_str());
        return SWOFTY_VOICE_OK;
    }
    if (set_up && !installed)
        return SWOFTY_VOICE_LATE;
    provider = {addon, r->user, r->listen};
    swofty::log("[voice] %s is the recogniser", addon.c_str());
    return SWOFTY_VOICE_OK;
}

int v_heard(const char *text, float confidence)
{
    std::string addon = caller(__builtin_return_address(0));
    if (!on())
        return SWOFTY_VOICE_OFF;
    std::lock_guard<std::mutex> g(lock);
    if (addon.empty() || addon != provider.addon)
        return SWOFTY_VOICE_NOT_RECOGNISER;
    if (text && *text && vl::check_text(text, vc::TEXT_BYTES) != SWOFTY_VOICE_OK)
        return SWOFTY_VOICE_BAD_TEXT;
    heard_text = Heard{text ? text : "", confidence};
    return SWOFTY_VOICE_OK;
}

int v_commands(char *out, size_t cap, size_t *len)
{
    if (!on())
        return SWOFTY_VOICE_OFF;
    std::string all;
    {
        std::lock_guard<std::mutex> g(lock);
        grammar.append(all);
        commands.append(all);
    }
    return vl::copy_out(all, out, cap, len);
}

int v_add(const char *phrase, uint32_t *id)
{
    std::string addon = caller(__builtin_return_address(0));
    if (!on())
        return SWOFTY_VOICE_OFF;
    if (addon.empty())
        return SWOFTY_VOICE_NO_ADDON;
    uint32_t got = 0;
    int r;
    {
        std::lock_guard<std::mutex> g(lock);
        r = commands.add(addon, phrase, got);
    }
    if (id)
        *id = got;
    if (r == SWOFTY_VOICE_OK)
        swofty::log("[voice] %s added the command \"%s\" (%08x)", addon.c_str(), phrase, got);
    return r;
}

int v_state()
{
    bool has;
    {
        std::lock_guard<std::mutex> g(lock);
        has = provider.listen != nullptr;
    }
    return vl::state(on() && armed.load(), installed.load(), game_kept.load(), has, listening.load());
}

const SwoftyVoice table = {sizeof(SwoftyVoice), SWOFTY_VOICE_VERSION, v_recognise, v_heard, v_commands, v_add, v_state};

void fire_listen(bool open)
{
    vc::events::Listen p{};
    p.on = open ? 1 : 0;
    swofty_core::hooks::events::voice_listen(p);
}

void handle(const Heard &h)
{
    vl::Decision d;
    {
        std::lock_guard<std::mutex> g(lock);
        d = vl::decide(h.text, grammar, commands);
    }
    bool handled = false;
    if (d.kind == vl::Decision::Kind::other) {
        vc::events::Command p = vl::command_payload(d, h.text, h.confidence);
        handled = !swofty_core::hooks::events::voice_command(p);
    }
    vl::Action a = vl::action_for(d, handled, h.confidence);
    swofty::log("[voice] heard \"%s\": %s", h.text.c_str(),
                d.kind == vl::Decision::Kind::game ? ("the game's command \"" + d.phrase + "\"").c_str()
                : handled                          ? "handled by an addon"
                                                   : "not recognised");
    std::lock_guard<std::mutex> g(lock);
    actions.push_back(std::move(a));
}

std::vector<runtime::CoreMixins> voice_mixins()
{
    std::vector<runtime::CoreMixins> out;
    if (gate.offered() || !runtime::code_ready())
        return out;
    gate.offer();
    if (!on()) {
        swofty::log("[voice] voice commands off (%s)", switched_on() ? "the events feature is off" : "SWOFTY_VOICE=0");
        return out;
    }
    if (!runtime::holds(GATE))
        return out;
    wanted = true;
    out.push_back({MIXIN, {{CREATE_FN, SWOFTY_MIXIN_WRAP, PRIORITY, (void *)&create_entry, (void **)&create_orig}}});
    return out;
}

void voice_commit()
{
    if (!wanted || !gate.settle())
        return;
    armed = runtime::core_mixins_active(MIXIN);
    swofty::log("[voice] voice commands %s",
                runtime::loader::install_state(armed.load(), "armed: an addon can take the place of the game's "
                                                             "speech recogniser"));
}

runtime::loader::FunctionSet voice_core_set{runtime::loader::CoreSetId::voice, voice_mixins, voice_commit};

}

bool runtime::voice_live() { return armed.load() && on(); }

void runtime::voice_tick()
{
    if (!armed.load())
        return;
    std::deque<bool> changes;
    std::optional<Heard> h;
    {
        std::lock_guard<std::mutex> g(lock);
        changes.swap(listen_changes);
        h.swap(heard_text);
    }
    for (bool open : changes)
        fire_listen(open);
    if (h)
        handle(*h);
}

extern "C" __declspec(dllexport) const SwoftyVoice *SwoftyCoreVoice(void) { return &table; }
