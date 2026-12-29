#include <windows.h>

#include "core/hud/overlay/render_jobs_logic.hpp"

#include "core/apply/moments.hpp"
#include "core/frontend/view_state.hpp"
#include "core/hud/overlay/overlay.hpp"
#include "core/hud/overlay/settings.hpp"
#include "core/live/live_hud.hpp"
#include "core/runtime/files.hpp"
#include "core/runtime/off_thread.hpp"
#include "core/runtime/runtime.hpp"
#include "core/runtime/settings.hpp"

#include <d3d12.h>
#include <dxgi1_6.h>

#include <swofty/mixin.hpp>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

// The core's side of addon videos the launcher renders (render_jobs_logic.hpp has the contract's pure parts). An addon's
// request writes a job file; its state reads the launcher's state file; the gate record goes out from a worker, and only
// while a job this game asked for has not settled, so a game without render jobs writes nothing.

namespace hud::render_jobs {

namespace {

constexpr uint64_t TICK_MS = 50, KEEP_MS = 1000, STATES_EVERY_MS = 500, ADAPTER_RETRY_MS = 2000;
// A request rewrites its job file at most this often, so the launcher's cache sees the job asked for again.
constexpr uint64_t REWRITE_MS = 10 * 60 * 1000;
constexpr size_t TOLD_MAX = 256;

struct Caller {
    std::string id, dll;
};

Caller caller(const void *from)
{
    Caller c;
    c.id = settings_addon(from, c.dll);
    return c;
}

struct Tracked {
    std::string addon, job;
    uint32_t state = 0;
    uint64_t written_ms = 0;
};

struct Jobs {
    std::mutex lock;
    std::map<std::string, Tracked> tracked;
    std::set<std::string> told;
};

// Never destroyed: the worker may still read it while the process exits.
Jobs &jobs()
{
    static Jobs *j = new Jobs;
    return *j;
}

void tick();

::runtime::OffThread &worker()
{
    static ::runtime::OffThread *w = new ::runtime::OffThread(tick, TICK_MS, KEEP_MS);
    return *w;
}

std::wstring jobs_dir(const std::wstring &root, const std::string &addon)
{
    return root + L"render\\jobs\\" + ::runtime::wide(addon) + L"\\";
}

void make_dirs(const std::wstring &dir)
{
    for (size_t i = dir.find_first_of(L"\\/", 3); i != std::wstring::npos; i = dir.find_first_of(L"\\/", i + 1))
        CreateDirectoryW(dir.substr(0, i).c_str(), nullptr);
}

bool exists(const std::wstring &path)
{
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

// Shares delete, so the launcher's rename of a new state file over this one goes ahead while it is read.
std::string read_shared(const std::wstring &path, size_t limit)
{
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return {};
    std::string out;
    LARGE_INTEGER size{};
    if (GetFileSizeEx(f, &size) && size.QuadPart > 0 && uint64_t(size.QuadPart) <= limit) {
        out.resize(size_t(size.QuadPart));
        DWORD got = 0;
        if (!ReadFile(f, out.data(), DWORD(out.size()), &got, nullptr) || got != out.size())
            out.clear();
    }
    CloseHandle(f);
    return out;
}

// <file>.part, then renamed over <file>.
bool write_atomic(const std::wstring &file, const void *data, size_t size, DWORD &err)
{
    std::wstring part = file + L".part";
    HANDLE f = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return err = GetLastError(), false;
    DWORD put = 0;
    bool ok = WriteFile(f, data, DWORD(size), &put, nullptr) && put == size;
    if (!ok)
        err = GetLastError();
    CloseHandle(f);
    if (ok && !MoveFileExW(part.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        ok = false;
        err = GetLastError();
    }
    if (!ok)
        DeleteFileW(part.c_str());
    return ok;
}

void copy_text(char *dst, size_t cap, const std::string &src)
{
    size_t n = std::min(src.size(), cap - 1);
    if (n < src.size())
        while (n > 0 && (static_cast<unsigned char>(src[n]) & 0xc0) == 0x80)
            n--;
    memcpy(dst, src.data(), n);
    dst[n] = 0;
}

struct Read {
    bool known = false;
    JobState s;
    std::string pack;
};

// The job as the launcher left it. Unknown without a job file; queued without a whole state file. A done job's pack is
// where the data folder puts it, in the game's own path for it, and must be there.
Read read_job(const std::wstring &root, const std::string &addon, const std::string &job)
{
    Read r;
    std::wstring dir = jobs_dir(root, addon), name = ::runtime::wide(job);
    if (!exists(dir + name + L".json"))
        return r;
    r.known = true;
    if (!parse_state(read_shared(dir + name + L".state", STATE_FILE_MAX), r.s))
        r.s = JobState{};
    if (r.s.state != SWOFTY_RENDER_DONE)
        return r;
    std::wstring pack = root + L"cache\\render\\" + ::runtime::wide(addon) + L"\\" + name + L".swseq";
    uint64_t size = 0;
    r.pack = ::runtime::narrow(pack);
    if (!::runtime::file_size(pack, &size) || !size) {
        r.s.state = SWOFTY_RENDER_FAILED;
        r.s.error = "the finished pack is missing from the launcher's cache";
        r.pack.clear();
    } else if (r.pack.size() >= sizeof(SwoftyRenderState::pack)) {
        r.s.state = SWOFTY_RENDER_FAILED;
        r.s.error = "the pack's path is longer than " + std::to_string(sizeof(SwoftyRenderState::pack) - 1) + " bytes";
        r.pack.clear();
    }
    return r;
}

// Under the jobs lock: logs the job's state when it changes.
void note(Tracked &t, const Read &r)
{
    if (t.state == r.s.state)
        return;
    t.state = r.s.state;
    if (r.s.state == SWOFTY_RENDER_DONE)
        swofty::log("[render] %s job %s: done (%u frames), pack %s (the launcher wrote %s)", t.addon.c_str(), t.job.c_str(),
                    r.s.frames, r.pack.c_str(), r.s.launcher_pack.empty() ? "no path" : r.s.launcher_pack.c_str());
    else if (r.s.state == SWOFTY_RENDER_FAILED || r.s.state == SWOFTY_RENDER_UNAVAILABLE)
        swofty::log("[render] %s job %s: %s: %s", t.addon.c_str(), t.job.c_str(), state_name(r.s.state),
                    r.s.error.empty() ? "no reason given" : r.s.error.c_str());
    else
        swofty::log("[render] %s job %s: %s", t.addon.c_str(), t.job.c_str(), state_name(r.s.state));
}

int refuse(const std::string &who, const char *call, int code, const std::string &why)
{
    Jobs &j = jobs();
    std::lock_guard<std::mutex> g(j.lock);
    if (j.told.size() < TOLD_MAX && j.told.insert(who + "\n" + call + "\n" + why).second)
        swofty::log("[render] api: %s %s -> %s: %s", who.c_str(), call,
                    code == SWOFTY_ASSET_UNAVAILABLE ? "unavailable" : "invalid", why.c_str());
    return code;
}

bool may_request(std::string &why)
{
    const auto &s = hud::overlay::settings();
    if (!s.gate)
        return why = "the overlay feature is off", false;
    if (!s.sequences)
        return why = "sequences are switched off (SWOFTY_OVERLAY_KILL)", false;
    if (::runtime::state_root().empty())
        return why = "the game has no launcher data folder", false;
    return true;
}

int rq_available()
{
    std::string why;
    return may_request(why) ? 1 : 0;
}

int request(const Caller &c, SwoftyText page, SwoftyText input, char *out, size_t cap)
{
    std::string who = c.id.empty() ? c.dll : c.id, why;
    if (out && cap)
        out[0] = 0;
    if (c.id.empty() || !addon_ok(c.id))
        return refuse(who, "request", SWOFTY_ASSET_INVALID, "no addon in settings.json lists " + c.dll + " under a usable id");
    if (!may_request(why))
        return refuse(who, "request", SWOFTY_ASSET_UNAVAILABLE, why);
    if (!out || cap < JOB_CHARS + 1)
        return refuse(who, "request", SWOFTY_ASSET_INVALID, "the job id buffer holds fewer than 33 bytes");
    std::string_view pv(page.data ? page.data : "", page.data ? page.size : 0);
    std::string_view iv(input.data ? input.data : "", input.data ? input.size : 0);
    if (!page_ok(pv, why))
        return refuse(who, "request", SWOFTY_ASSET_INVALID, why);
    if (!json_ok(iv, INPUT_DEPTH_MAX))
        return refuse(who, "request", SWOFTY_ASSET_INVALID,
                      "the input for " + std::string(pv) + " is not JSON (UTF-8, nested at most " +
                          std::to_string(INPUT_DEPTH_MAX) + " deep)");
    std::string id = job_id(c.id, pv, iv), text = job_file(c.id, id, pv, iv);
    if (text.size() > JOB_FILE_MAX)
        return refuse(who, "request", SWOFTY_ASSET_INVALID,
                      "the job file for " + std::string(pv) + " would be " + std::to_string(text.size()) +
                          " bytes; the most is " + std::to_string(JOB_FILE_MAX));
    const std::wstring &root = ::runtime::state_root();
    std::wstring dir = jobs_dir(root, c.id), file = dir + ::runtime::wide(id) + L".json";
    std::string key = c.id + "/" + id;
    Jobs &j = jobs();
    uint64_t now = ::runtime::OffThread::now_ms(), written = 0;
    {
        std::lock_guard<std::mutex> g(j.lock);
        auto it = j.tracked.find(key);
        if (it != j.tracked.end())
            written = it->second.written_ms;
    }
    bool write = !written || now - written >= REWRITE_MS || !exists(file);
    if (write) {
        make_dirs(dir);
        DWORD err = 0;
        if (!write_atomic(file, text.data(), text.size(), err))
            return refuse(who, "request", SWOFTY_ASSET_UNAVAILABLE,
                          "could not write " + ::runtime::narrow(file) + " (error " + std::to_string(err) + ")");
    }
    Read r = read_job(root, c.id, id);
    bool waits;
    {
        std::lock_guard<std::mutex> g(j.lock);
        auto [it, fresh] = j.tracked.try_emplace(key, Tracked{c.id, id, 0, 0});
        if (write)
            it->second.written_ms = now;
        if (fresh) {
            it->second.state = r.s.state;
            swofty::log("[render] api: %s request %s (%.*s, %zu byte(s) of input) -> %s", c.id.c_str(), id.c_str(),
                        int(pv.size()), pv.data(), iv.size(), state_name(r.s.state));
        } else {
            note(it->second, r);
        }
        waits = !settled(it->second.state);
    }
    if (waits)
        worker().want();
    memcpy(out, id.c_str(), JOB_CHARS + 1);
    return SWOFTY_ASSET_OK;
}

int rq_request(SwoftyText page, SwoftyText input, char *out, size_t cap)
{
    return request(caller(__builtin_return_address(0)), page, input, out, cap);
}

int state(const Caller &c, const char *job, SwoftyRenderState *out)
{
    if (!out || out->size < offsetof(SwoftyRenderState, pack))
        return SWOFTY_ASSET_INVALID;
    if (c.id.empty() || !addon_ok(c.id) || !job || !job_ok(job))
        return SWOFTY_ASSET_INVALID;
    const std::wstring &root = ::runtime::state_root();
    if (root.empty())
        return SWOFTY_ASSET_UNAVAILABLE;
    Read r = read_job(root, c.id, job);
    if (!r.known)
        return SWOFTY_ASSET_INVALID;
    {
        Jobs &j = jobs();
        std::lock_guard<std::mutex> g(j.lock);
        auto it = j.tracked.find(c.id + "/" + job);
        if (it != j.tracked.end())
            note(it->second, r);
    }
    SwoftyRenderState full;
    memset(&full, 0, sizeof full);
    full.size = sizeof full;
    full.state = r.s.state;
    full.frame = r.s.frame;
    full.frames = r.s.frames;
    copy_text(full.pack, sizeof full.pack, r.pack);
    if (r.s.state == SWOFTY_RENDER_FAILED || r.s.state == SWOFTY_RENDER_UNAVAILABLE)
        copy_text(full.error, sizeof full.error, r.s.error);
    uint32_t size = out->size;
    memcpy(out, &full, std::min<size_t>(size, sizeof full));
    out->size = size;
    return SWOFTY_ASSET_OK;
}

int rq_state(const char *job, SwoftyRenderState *out) { return state(caller(__builtin_return_address(0)), job, out); }

int cancel(const Caller &c, const char *job)
{
    if (c.id.empty() || !addon_ok(c.id) || !job || !job_ok(job))
        return SWOFTY_ASSET_INVALID;
    const std::wstring &root = ::runtime::state_root();
    if (root.empty())
        return SWOFTY_ASSET_UNAVAILABLE;
    bool deleted = DeleteFileW((jobs_dir(root, c.id) + ::runtime::wide(job) + L".json").c_str()) != 0, was;
    {
        Jobs &j = jobs();
        std::lock_guard<std::mutex> g(j.lock);
        was = j.tracked.erase(c.id + "/" + job) != 0;
    }
    if (deleted || was)
        swofty::log("[render] api: %s cancel %s -> ok%s", c.id.c_str(), job, deleted ? "" : " (its job file was gone)");
    return SWOFTY_ASSET_OK;
}

int rq_cancel(const char *job) { return cancel(caller(__builtin_return_address(0)), job); }

// The worker's state; only tick touches it.
struct Gate {
    // written: a write was tried since the gate started.
    bool writing = false, written = false, room_read = false, room = false, adapter_tried = false, adapter_told = false;
    bool dir_made = false;
    size_t waiting = 0;
    uint32_t seq = 0, last_flags = 0, vendor = 0, device = 0;
    uint64_t last_ms = 0, states_ms = 0, adapter_ms = 0;
    DWORD write_error = 0;
    Hold hold;
    IDXGIAdapter3 *adapter = nullptr;
};

Gate &gate()
{
    static Gate *g = new Gate;
    return *g;
}

// Reads the state files of the jobs that have not settled; returns how many still wait.
size_t refresh(const std::wstring &root)
{
    Jobs &j = jobs();
    std::vector<std::pair<std::string, std::string>> open;
    {
        std::lock_guard<std::mutex> g(j.lock);
        for (auto &[key, t] : j.tracked)
            if (!settled(t.state))
                open.emplace_back(t.addon, t.job);
    }
    size_t waiting = 0;
    for (auto &[addon, job] : open) {
        Read r = read_job(root, addon, job);
        std::lock_guard<std::mutex> g(j.lock);
        auto it = j.tracked.find(addon + "/" + job);
        if (it == j.tracked.end())
            continue;
        if (!r.known) {
            swofty::log("[render] %s job %s: its job file is gone; the game no longer waits for it", addon.c_str(), job.c_str());
            j.tracked.erase(it);
            continue;
        }
        note(it->second, r);
        if (!settled(it->second.state))
            waiting++;
    }
    return waiting;
}

void find_adapter(Gate &g, uint64_t now)
{
    if (g.adapter || (g.adapter_tried && now - g.adapter_ms < ADAPTER_RETRY_MS))
        return;
    g.adapter_tried = true;
    g.adapter_ms = now;
    const char *why = nullptr;
    ID3D12Device *dev = hud::overlay::overlay.live_dev.load();
    IDXGIFactory4 *factory = nullptr;
    IDXGIAdapter3 *a = nullptr;
    if (!dev || hud::overlay::overlay.lost_once.load()) {
        why = "the overlay has no GPU device yet";
    } else {
        LUID luid = dev->GetAdapterLuid();
        HMODULE dxgi = GetModuleHandleW(L"dxgi.dll");
        using CreateFn = HRESULT(WINAPI *)(REFIID, void **);
        auto create =
            dxgi ? reinterpret_cast<CreateFn>(reinterpret_cast<void *>(GetProcAddress(dxgi, "CreateDXGIFactory1"))) : nullptr;
        if (!create || FAILED(create(__uuidof(IDXGIFactory4), reinterpret_cast<void **>(&factory))) || !factory)
            why = "dxgi.dll gave no IDXGIFactory4";
        else if (FAILED(factory->EnumAdapterByLuid(luid, __uuidof(IDXGIAdapter3), reinterpret_cast<void **>(&a))) || !a)
            why = "DXGI has no IDXGIAdapter3 for the device's adapter";
        if (factory)
            factory->Release();
    }
    if (!a) {
        if (!g.adapter_told)
            swofty::log("[render] gate: the game's GPU is not known yet (%s); the record says 0 for its memory", why);
        g.adapter_told = true;
        return;
    }
    DXGI_ADAPTER_DESC1 d{};
    if (SUCCEEDED(a->GetDesc1(&d))) {
        g.vendor = d.VendorId;
        g.device = d.DeviceId;
    }
    g.adapter = a;
    swofty::log("[render] gate: the game's GPU is %04x:%04x", unsigned(g.vendor), unsigned(g.device));
}

uint64_t unix_ms()
{
    FILETIME ft{};
    GetSystemTimeAsFileTime(&ft);
    uint64_t t = uint64_t(ft.dwHighDateTime) << 32 | ft.dwLowDateTime;
    constexpr uint64_t EPOCH = 116444736000000000ull;
    return t >= EPOCH ? (t - EPOCH) / 10000 : 0;
}

void stop(Gate &g)
{
    g.writing = false;
    g.written = false;
    g.hold = Hold{};
    if (g.adapter)
        g.adapter->Release();
    g.adapter = nullptr;
    g.adapter_tried = false;
    swofty::log("[render] gate: stopped; no job of this game waits");
}

void tick()
{
    Gate &g = gate();
    const std::wstring &root = ::runtime::state_root();
    if (root.empty())
        return;
    uint64_t now = ::runtime::OffThread::now_ms();
    if (!g.writing || now - g.states_ms >= STATES_EVERY_MS) {
        g.waiting = refresh(root);
        g.states_ms = now;
    }
    if (!g.waiting) {
        if (g.writing)
            stop(g);
        return;
    }
    worker().want();
    std::wstring dir = root + L"render\\";
    if (!g.writing) {
        g.writing = true;
        swofty::log("[render] gate: writing %sgate while %zu job(s) of this game wait", ::runtime::narrow(dir).c_str(),
                    g.waiting);
    }
    find_adapter(g, now);
    namespace lh = swofty_core::live::hud;
    bool seen = frontend::view::flow_seen();
    uint32_t view = frontend::view::current().flags;
    lh::Shown h = lh::from_view(seen, view, frontend::view::pause_reasons());
    if (!g.room_read) {
        g.room = swofty_core::apply::moments::room_boot();
        g.room_read = true;
    }
    uint32_t flags = gate_flags(h.known, h.hidden_by, view, g.room || ::runtime::online_career_in_room());
    uint32_t held = g.hold.step(flags, now);
    if (!gate_due(flags, g.last_flags, g.written, now, g.last_ms))
        return;
    GateRecord rec{};
    rec.pid = GetCurrentProcessId();
    rec.seq = g.seq + 1;
    rec.unix_ms = unix_ms();
    rec.flags = flags;
    rec.held_ms = held;
    DXGI_QUERY_VIDEO_MEMORY_INFO m{};
    if (g.adapter && SUCCEEDED(g.adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &m))) {
        rec.gpu_budget = m.Budget;
        rec.gpu_usage = m.CurrentUsage;
    }
    rec.vendor = g.vendor;
    rec.device = g.device;
    uint8_t bytes[GATE_BYTES];
    encode_gate(rec, bytes);
    if (!g.dir_made) {
        make_dirs(dir);
        g.dir_made = true;
    }
    DWORD err = 0;
    g.written = true;
    g.last_ms = now;
    g.last_flags = flags;
    if (write_atomic(dir + L"gate", bytes, sizeof bytes, err)) {
        g.seq = rec.seq;
        g.write_error = 0;
        return;
    }
    g.dir_made = false;
    if (err != g.write_error) {
        g.write_error = err;
        swofty::log("[render] gate: could not write %sgate (error %lu); the launcher renders nothing until it can",
                    ::runtime::narrow(dir).c_str(), static_cast<unsigned long>(err));
    }
}

const SwoftyRender render_table = {sizeof(SwoftyRender), SWOFTY_RENDER_VERSION, rq_available, rq_request, rq_state, rq_cancel};

}

}

extern "C" __declspec(dllexport) const SwoftyRender *SwoftyCoreRender(void) { return &hud::render_jobs::render_table; }
