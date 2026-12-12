#include "core.hpp"

#include <swofty/json.hpp>

#include "log.hpp"
#include "paths.hpp"
#include "queue.hpp"

namespace f1m {

namespace {

constexpr size_t SMALL_FILE = 1u << 16;

struct Pending {
    Reply reply;
};

void done_from_plugin(SwoftyF1mStatus status, const void *data, size_t size, void *user)
{
    std::unique_ptr<Pending> p(static_cast<Pending *>(user));
    Status s{static_cast<Code>(status.code), status.reason ? status.reason : ""};
    if (status.code < SWOFTY_F1M_OK || status.code > SWOFTY_F1M_FAILED)
        s = Status::failed("the plugin answered an unknown status " + std::to_string(status.code));
    std::string result = data && size ? std::string(static_cast<const char *>(data), size) : std::string();
    if (!result.empty()) {
        swofty::json::Error err;
        swofty::json::parse(result, &err);
        if (!err.ok())
            result = swofty::json::dump(swofty::json::Value(result));
    }
    p->reply(s, result);
}

} // namespace

int Core::start(const Env &env)
{
    env_ = env;
    sha_ = env.exe_sha256;

    grant_ = read_grant(read_file(env.native_dir / "session.json", SMALL_FILE), env.now);
    grant_ok_ = grant_.state == GrantState::fresh;
    bool opened = false;
    if (grant_ok_ && !grant_.grant.log.empty())
        opened = log().open(from_utf8(grant_.grant.log) / "native.log");
    if (!opened && !env.saved_dir.empty())
        opened = log().open(env.saved_dir / "Swofty" / "native.log");

    std::string_view loader = env.loader_log;
    while (!loader.empty()) {
        auto nl = loader.find('\n');
        auto one = loader.substr(0, nl);
        if (!one.empty())
            log().line("loader: %.*s", static_cast<int>(one.size()), one.data());
        if (nl == std::string_view::npos)
            break;
        loader.remove_prefix(nl + 1);
    }
    log().line("swofty std native %s (std %s, plugin api %d) started", NATIVE_VERSION, STD_VERSION, SWOFTY_F1M_API_VERSION);
    log().line("exe %s, sha256 %s (hashed in %.2f s)", utf8(env.exe).c_str(), sha_.c_str(), env.hash_seconds);

    const auto *known = known_build(sha_);
    build_ = known ? known->name : "";
    if (known)
        log().line("build: %s, a build the core knows", known->name);
    else
        log().line("build: unknown (only Steam 1.11.0 is known); every capability is unavailable: build, and the core "
                   "touches nothing in the game");

    std::string why;
    auto arm_text = read_file(env.native_dir / "arm.json", SMALL_FILE);
    auto arm = arm_text ? parse_arm(*arm_text, &why) : std::nullopt;
    if (arm) {
        arm_ = std::move(*arm);
        std::string caps;
        for (const auto &c : arm_.capabilities)
            caps += (caps.empty() ? "" : ", ") + c;
        log().line("arm.json: %s", caps.c_str());
        for (const auto &[addon, list] : arm_.addons) {
            std::string l;
            for (const auto &c : list)
                l += (l.empty() ? "" : ", ") + c;
            log().line("  %s asks for %s", addon.c_str(), l.c_str());
        }
    } else {
        log().line("arm.json: %s; nothing is armed", arm_text ? why.c_str() : "missing");
    }
    log().line("session: %s (%s)%s", grant_state_name(grant_.state), grant_.why.c_str(),
               grant_ok_ && !grant_.grant.capabilities.empty() ? "" : "; session-scoped calls are refused");
    if (grant_ok_)
        for (const auto &c : grant_.grant.capabilities)
            log().line("  granted %s for this session", c.c_str());
    log().line("log: %s", log().path().empty() ? "(no file: neither the session folder nor the Saved folder opened)"
                                               : utf8(log().path()).c_str());

    conflict_ = find_conflict(env.exe.parent_path(), env.paks_dir, env.port_answers, community_port());
    if (!conflict_.name.empty())
        log().line("conflict: %s is installed (%s); every capability is unavailable while it is", conflict_.name.c_str(),
                   conflict_.where.c_str());

    rows_.clear();
    if (known) {
        int found = 0, missing = 0;
        for (auto &r : resolve_rows(env.sections)) {
            if (r.why.empty())
                found++;
            else
                missing++;
            rows_[r.id] = r.why;
        }
        log().line("rows: %d of %d resolve on this build", found, found + missing);
        for (const auto &[id, w] : rows_)
            if (!w.empty())
                log().line("  %s: %s", id.c_str(), w.c_str());
    }

    TableInputs in;
    in.build = build_;
    in.conflict = conflict_.name;
    in.arm = arm_;
    in.row_missing = [this](const std::string &row) -> std::string {
        auto it = rows_.find(row);
        return it == rows_.end() ? std::string("not in the database") : it->second;
    };
    table_.compute(in);
    for (const auto &[name, s] : table_.all())
        log().line("capability %s: %s", name.c_str(), text(s).c_str());

    std::string tick = rows_.count("engine.tick") && rows_["engine.tick"].empty() ? "engine.tick (no tick hook in this core yet)"
                                                                                : "engine.tick";
    game_queue().set_available(false, tick);
    log().line("game thread queue: unavailable: %s", tick.c_str());

    if (env.bridge) {
        bridge_ = std::make_unique<Bridge>([this](const Call &c, Reply r) { dispatch(c, std::move(r)); },
                                           [this] { return hello_json(); });
        std::string bwhy;
        uint16_t port = bridge_->start(env.first_port, env.last_port, &bwhy);
        if (port)
            log().line("bridge: ws://127.0.0.1:%u%s", static_cast<unsigned>(port), Bridge::HELLO_PATH);
        else
            log().line("bridge: off, %s", bwhy.c_str());
    }
    return 0;
}

void Core::stop()
{
    if (bridge_)
        bridge_->stop();
    bridge_.reset();
}

std::filesystem::path Core::log_path() const { return log().path(); }

std::string Core::hello_json() const
{
    swofty::json::Object o;
    o["name"] = std::string("swofty-std-native");
    o["version"] = std::string(NATIVE_VERSION);
    o["std"] = std::string(STD_VERSION);
    o["api"] = static_cast<int64_t>(SWOFTY_F1M_API_VERSION);
    o["build"] = build_.empty() ? std::string("unknown") : build_;
    o["available"] = true;
    swofty::json::Error err;
    o["capabilities"] = swofty::json::parse(table_.json(), &err);
    swofty::json::Object g;
    g["state"] = std::string(grant_state_name(grant_.state));
    swofty::json::Array caps;
    if (grant_ok_)
        for (const auto &c : grant_.grant.capabilities)
            caps.emplace_back(c);
    g["capabilities"] = std::move(caps);
    o["session"] = std::move(g);
    return swofty::json::dump(swofty::json::Value(std::move(o)));
}

Status Core::check_plugin_call(std::string_view capability, std::string_view method) const
{
    return table_.check_call(capability, method, arm_, nullptr, grant());
}

void Core::dispatch(const Call &call, Reply reply)
{
    if (call.capability.empty()) {
        if (call.method == "hello" || call.method == "capabilities")
            reply(Status::good(), hello_json());
        else
            reply(Status::refused("unknown core method " + call.method), {});
        return;
    }
    if (call.capability.rfind("plugin:", 0) == 0) {
        std::string name = call.capability.substr(7);
        std::pair<SwoftyF1mServeFn, void *> served{nullptr, nullptr};
        {
            std::lock_guard<std::mutex> lock(serve_m_);
            auto it = served_.find(name);
            if (it != served_.end())
                served = it->second;
        }
        if (!served.first) {
            reply(Status::unavailable("no plugin serves " + name), {});
            return;
        }
        served.first(call.method.c_str(), call.args.c_str(), done_from_plugin, new Pending{std::move(reply)}, served.second);
        return;
    }
    Status s = table_.check_call(call.capability, call.method, arm_, &call.addon, grant());
    if (!s.ok()) {
        reply(s, {});
        return;
    }
    reply(Status::unavailable(call.capability + "." + call.method + " is not in this core yet"), {});
}

Status Core::serve(const std::string &name, SwoftyF1mServeFn fn, void *user)
{
    if (name.empty() || !fn)
        return Status::refused("a service needs a name and a function");
    std::lock_guard<std::mutex> lock(serve_m_);
    if (served_.count(name))
        return Status::refused(name + " is served already");
    served_[name] = {fn, user};
    return Status::good();
}

Status Core::unserve(const std::string &name)
{
    std::lock_guard<std::mutex> lock(serve_m_);
    if (!served_.erase(name))
        return Status::refused(name + " is not served");
    return Status::good();
}

size_t Core::unserve_where(const std::function<bool(void *fn)> &owned)
{
    std::lock_guard<std::mutex> lock(serve_m_);
    size_t dropped = 0;
    for (auto it = served_.begin(); it != served_.end();) {
        if (owned(reinterpret_cast<void *>(it->second.first))) {
            it = served_.erase(it);
            dropped++;
        } else {
            ++it;
        }
    }
    return dropped;
}

Status Core::emit(std::string_view event, std::string_view json)
{
    if (!bridge_)
        return Status::unavailable("bridge");
    if (!json.empty()) {
        swofty::json::Error err;
        swofty::json::parse(json, &err);
        if (!err.ok())
            return Status::refused("the event's data is not JSON");
    }
    bridge_->emit(event, json);
    return Status::good();
}

Core &core()
{
    static Core *c = new Core;
    return *c;
}

} // namespace f1m
