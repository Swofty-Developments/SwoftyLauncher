// The plugin ABI's tables (swofty_f1m_api.h) over the core. Every game-touching entry first asks the capability table
// (and, for a session-scoped method, the session grant), so until the core's database proves a capability's rows on
// this build the entry answers unavailable: <row>.
#include <cstring>
#include <list>
#include <mutex>

#include "core.hpp"
#include "log.hpp"
#include "queue.hpp"

namespace f1m {

namespace {

SwoftyF1mStatus gate(const char *capability, const char *method)
{
    Status s = core().check_plugin_call(capability, method);
    if (!s.ok())
        return to_c(s);
    return to_c(Status::unavailable(std::string(capability) + "." + method + " is not in this core yet"));
}

SwoftyF1mStatus write_json(const char *capability, const char *method, char *json, size_t cap, size_t *len)
{
    if (len)
        *len = 0;
    if (json && cap)
        json[0] = 0;
    return gate(capability, method);
}

SwoftyF1mStatus game_capability(const char *name) { return to_c(core().status(name ? name : "")); }

SwoftyF1mStatus game_state(char *json, size_t cap, size_t *len) { return write_json(SWOFTY_F1M_CAP_GAME, "state", json, cap, len); }

SwoftyF1mStatus game_subscribe(const char *event, SwoftyF1mEventFn fn, void *user, uint32_t *token)
{
    (void)event;
    (void)fn;
    (void)user;
    if (token)
        *token = 0;
    return gate(SWOFTY_F1M_CAP_GAME, "subscribe");
}

SwoftyF1mStatus game_unsubscribe(uint32_t token)
{
    (void)token;
    return to_c(Status::good());
}

SwoftyF1mStatus game_post(SwoftyF1mJobFn job, void *user)
{
    if (!job)
        return to_c(Status::refused("no job"));
    return to_c(game_queue().post([job, user] { job(user); }));
}

const char *game_build() { return intern(core().build_sha()); }

const char *game_session_nonce()
{
    const Grant *g = core().grant();
    return intern(g ? g->nonce : std::string());
}

int game_granted(const char *capability)
{
    const Grant *g = core().grant();
    return g && capability && g->covers(capability);
}

void game_log(const char *line)
{
    if (line)
        log().line("plugin: %s", line);
}

SwoftyF1mStatus career_export(SwoftyF1mDoneFn, void *) { return gate(SWOFTY_F1M_CAP_CAREER_LIVE, "export"); }
SwoftyF1mStatus career_import(const void *, size_t, int, SwoftyF1mDoneFn, void *) { return gate(SWOFTY_F1M_CAP_CAREER_LIVE, "import"); }
SwoftyF1mStatus career_save_slot(const char *, SwoftyF1mDoneFn, void *) { return gate(SWOFTY_F1M_CAP_CAREER_LIVE, "save_slot"); }
SwoftyF1mStatus career_load_slot(const char *, SwoftyF1mDoneFn, void *) { return gate(SWOFTY_F1M_CAP_CAREER_LIVE, "load_slot"); }
SwoftyF1mStatus flow_hold(const char *) { return gate(SWOFTY_F1M_CAP_CAREER_FLOW, "hold"); }
SwoftyF1mStatus flow_release() { return gate(SWOFTY_F1M_CAP_CAREER_FLOW, "release"); }
SwoftyF1mStatus flow_advance_to(int64_t, SwoftyF1mDoneFn, void *) { return gate(SWOFTY_F1M_CAP_CAREER_FLOW, "advance_to"); }
SwoftyF1mStatus flow_close_blockers(SwoftyF1mDoneFn, void *) { return gate(SWOFTY_F1M_CAP_CAREER_FLOW, "close_blockers"); }

SwoftyF1mStatus race_frame(char *json, size_t cap, size_t *len) { return write_json(SWOFTY_F1M_CAP_RACE_READ, "frame", json, cap, len); }
SwoftyF1mStatus race_set_controllers(const char *) { return gate(SWOFTY_F1M_CAP_RACE_CONTROL, "set_controllers"); }
SwoftyF1mStatus race_command(int32_t, const char *, const char *, SwoftyF1mDoneFn, void *) { return gate(SWOFTY_F1M_CAP_RACE_CONTROL, "command"); }
SwoftyF1mStatus race_no_pause_layers(const char *) { return gate(SWOFTY_F1M_CAP_RACE_CONTROL, "no_pause_layers"); }
SwoftyF1mStatus puppet_begin() { return gate(SWOFTY_F1M_CAP_RACE_PUPPET, "begin"); }
SwoftyF1mStatus puppet_end() { return gate(SWOFTY_F1M_CAP_RACE_PUPPET, "end"); }
SwoftyF1mStatus puppet_apply(const char *, const char *) { return gate(SWOFTY_F1M_CAP_RACE_PUPPET, "apply"); }
SwoftyF1mStatus puppet_incidents(int) { return gate(SWOFTY_F1M_CAP_RACE_PUPPET, "incidents"); }

SwoftyF1mStatus bridge_emit(const char *event, const char *json)
{
    if (!event || !*event)
        return to_c(Status::refused("an event needs a name"));
    return to_c(core().emit(event, json ? json : ""));
}

SwoftyF1mStatus bridge_serve(const char *name, SwoftyF1mServeFn fn, void *user) { return to_c(core().serve(name ? name : "", fn, user)); }
SwoftyF1mStatus bridge_unserve(const char *name) { return to_c(core().unserve(name ? name : "")); }

const SwoftyF1mGame GAME = {
    sizeof(SwoftyF1mGame), SWOFTY_F1M_GAME_VERSION, game_capability, game_state, game_subscribe, game_unsubscribe, game_post,
    game_build, game_session_nonce, game_granted, game_log,
};

const SwoftyF1mCareer CAREER = {
    sizeof(SwoftyF1mCareer), SWOFTY_F1M_CAREER_VERSION, career_export, career_import, career_save_slot, career_load_slot,
    flow_hold, flow_release, flow_advance_to, flow_close_blockers,
};

const SwoftyF1mRace RACE = {
    sizeof(SwoftyF1mRace), SWOFTY_F1M_RACE_VERSION, race_frame, race_set_controllers, race_command, race_no_pause_layers,
    puppet_begin, puppet_end, puppet_apply, puppet_incidents,
};

const SwoftyF1mBridge BRIDGE = {sizeof(SwoftyF1mBridge), SWOFTY_F1M_BRIDGE_VERSION, bridge_emit, bridge_serve, bridge_unserve};

} // namespace

const SwoftyF1mHost *host_for(const char *plugin)
{
    static std::mutex m;
    static std::list<SwoftyF1mHost> *hosts = new std::list<SwoftyF1mHost>;
    std::lock_guard<std::mutex> lock(m);
    hosts->push_back({sizeof(SwoftyF1mHost), SWOFTY_F1M_HOST_VERSION, intern(plugin ? plugin : ""), &GAME, &CAREER, &RACE, &BRIDGE});
    return &hosts->back();
}

} // namespace f1m

extern "C" {
SWOFTY_F1M_EXPORT const SwoftyF1mGame *SwoftyF1mCoreGame(void) { return &f1m::GAME; }
SWOFTY_F1M_EXPORT const SwoftyF1mCareer *SwoftyF1mCoreCareer(void) { return &f1m::CAREER; }
SWOFTY_F1M_EXPORT const SwoftyF1mRace *SwoftyF1mCoreRace(void) { return &f1m::RACE; }
SWOFTY_F1M_EXPORT const SwoftyF1mBridge *SwoftyF1mCoreBridge(void) { return &f1m::BRIDGE; }
}
