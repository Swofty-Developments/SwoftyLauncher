#include "core/runtime/runtime.hpp"
#include "core/runtime/settings.hpp"

#include <swofty/mixin.hpp>

#include "loader/data_folder.h"
#include "core/diagnostics/perf.hpp"
#include "core/runtime/storage_logic.hpp"
#include "core/runtime/write_behind.hpp"

#include <cstdio>
#include <unordered_map>

namespace {

namespace sl = runtime::storage_logic;
namespace wq = runtime::write_queue;

wq::Queue &writes() { return runtime::write_behind::queue(); }

const char *const RESULTS[] = {"ok", "late", "unavailable", "invalid"};

struct Caller {
    std::string id, dll;
};

Caller caller(const void *from)
{
    Caller c;
    c.id = settings_addon(from, c.dll);
    return c;
}

constexpr uint32_t QUIET_AFTER = 3;
SRWLOCK seen_lock = SRWLOCK_INIT;
std::unordered_map<std::string, uint32_t> seen;

bool log_every_call()
{
    static const bool all = [] {
        char v[8] = {};
        DWORD n = GetEnvironmentVariableA("SWOFTY_STORAGE_LOG", v, sizeof v);
        return n && n < sizeof v && !_stricmp(v, "all");
    }();
    return all;
}

int done(const Caller &c, const std::string &call, int r, const std::string &why = {})
{
    const char *id = c.id.empty() ? "no addon" : c.id.c_str();
    if (r == SWOFTY_ASSET_OK && !log_every_call()) {
        std::string key = std::string(id) + '\n' + call.substr(0, call.find(" ("));
        AcquireSRWLockExclusive(&seen_lock);
        uint32_t n = ++seen[key];
        ReleaseSRWLockExclusive(&seen_lock);
        if (n > QUIET_AFTER) {
            if (n == QUIET_AFTER + 1)
                swofty::log("[storage] api: %s (%s) %s -> ok; further successful calls like this are not logged "
                            "(failures still are; SWOFTY_STORAGE_LOG=all logs every call)",
                            id, c.dll.c_str(), call.c_str());
            return r;
        }
    }
    swofty::log("[storage] api: %s (%s) %s -> %s%s%s", id, c.dll.c_str(), call.c_str(), RESULTS[r], why.empty() ? "" : ": ",
                why.c_str());
    return r;
}

uint32_t probe(const Caller &c, const char *op)
{
    return perf::live() ? perf::probe(c.id.empty() ? c.dll : c.id, std::string("api storage ") + op) : 0;
}

std::string bytes(size_t n)
{
    char b[48];
    snprintf(b, sizeof b, " (%zu byte(s))", n);
    return b;
}

struct Root {
    std::wstring game, data;
};

SRWLOCK roots_lock = SRWLOCK_INIT;
std::unordered_map<std::string, Root> roots;

void make_dirs(const std::wstring &full, size_t from)
{
    for (size_t i = full.find_first_of(L"\\/", from); i != std::wstring::npos; i = full.find_first_of(L"\\/", i + 1))
        CreateDirectoryW(full.substr(0, i).c_str(), nullptr);
}

std::wstring data_folder()
{
    wchar_t buf[MAX_PATH * 2];
    DWORD n = swofty_data_folder(buf, MAX_PATH * 2);
    return std::wstring(buf, n);
}

std::string where(const std::string &id, const std::string &rel)
{
    return "swofty/addons/" + id + (rel.empty() ? "" : "/" + rel);
}

const Root &root_of(const std::string &id)
{
    AcquireSRWLockExclusive(&roots_lock);
    auto it = roots.find(id);
    if (it == roots.end()) {
        Root r;
        r.game = runtime::swofty_root() + L"addons\\" + runtime::wide(id) + L"\\";
        std::string shown = where(id, "") + "/";
        DWORD e = runtime::write_refusal(r.game);
        if (!e) {
            swofty::log("[storage] %s: files in %s", id.c_str(), shown.c_str());
        } else if (std::wstring folder = data_folder(); folder.empty()) {
            swofty::log("[storage] %s: the game can't create files in %s (error %lu) and LOCALAPPDATA is not set, so "
                        "writes fail",
                        id.c_str(), shown.c_str(), e);
        } else {
            r.data = sl::data_root(folder, runtime::wide(id));
            char why[256];
            snprintf(why, sizeof why,
                     "The game can't create files in %s (error %lu), so the core keeps %s's files here this session.\r\n",
                     shown.c_str(), e, id.c_str());
            make_dirs(r.data, folder.size());
            runtime::write_behind::write_later(r.data + runtime::wide(sl::MARK), "the data folder note", why);
            swofty::log("[storage] %s: the game can't create files in %s (error %lu), so this session its files are in "
                        "%s, and a file not there is read from %s",
                        id.c_str(), shown.c_str(), e, runtime::narrow(r.data).c_str(), shown.c_str());
        }
        it = roots.emplace(id, std::move(r)).first;
    }
    const Root &r = it->second;
    ReleaseSRWLockExclusive(&roots_lock);
    return r;
}

bool resolve(const Caller &c, const char *path, bool allow_root, const Root *&r, std::string &rel, std::string &why)
{
    if (c.id.empty())
        return why = "no addon in settings.json lists " + c.dll + ", so it has no folder", false;
    if (!sl::inside(path, allow_root, rel))
        return why = "'" + rel + "' is not a relative path inside swofty/addons/" + c.id + "/", false;
    r = &root_of(c.id);
    return true;
}

std::wstring game_at(const Root &r, const std::string &rel) { return sl::join(r.game, runtime::wide(rel)); }

std::wstring data_at(const Root &r, const std::string &rel) { return sl::join(r.data, runtime::wide(rel)); }

std::wstring write_at(const Root &r, const std::string &rel) { return r.data.empty() ? game_at(r, rel) : data_at(r, rel); }

std::string missing(const Caller &c, const Root &r, const std::string &rel)
{
    if (r.data.empty())
        return where(c.id, rel) + " is missing";
    return rel + " is in neither " + runtime::narrow(r.data) + " nor " + where(c.id, "") + "/";
}

bool size_of(const std::wstring &full, uint64_t &n)
{
    auto v = writes().look(full);
    if (!v)
        return runtime::file_size(full, &n);
    if (v->gone)
        return false;
    n = v->base.value_or(0) + v->tail.size();
    return true;
}

bool locate(const Root &r, const std::string &rel, std::wstring &full, uint64_t &n)
{
    if (!r.data.empty() && size_of(full = data_at(r, rel), n))
        return true;
    return size_of(full = game_at(r, rel), n);
}

std::string first_bytes(const std::wstring &full, size_t n)
{
    std::string out(n, '\0');
    HANDLE f = CreateFileW(full.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return {};
    size_t have = 0;
    for (DWORD got = 1; got && have < n; have += got)
        if (!ReadFile(f, out.data() + have, DWORD(std::min<size_t>(n - have, 1u << 30)), &got, nullptr))
            got = 0;
    CloseHandle(f);
    out.resize(have);
    return out;
}

std::string contents(const std::wstring &full, size_t n)
{
    auto v = writes().look(full);
    if (!v)
        return first_bytes(full, n);
    std::string out = v->base ? first_bytes(full, size_t(*v->base)) + v->tail : std::move(v->tail);
    out.resize(std::min(out.size(), n));
    return out;
}

size_t floor_of(const Root &r) { return (r.data.empty() ? r.game : r.data).size(); }

int queued(const Caller &c, const std::string &call, bool taken)
{
    if (taken)
        return done(c, call, SWOFTY_ASSET_OK);
    return done(c, call, SWOFTY_ASSET_UNAVAILABLE, "too much is still waiting to be written");
}

bool listing(const std::wstring &dir, std::string &out)
{
    std::wstring folder = dir + (!dir.empty() && dir.back() == L'\\' ? L"" : L"\\");
    std::vector<wq::Child> pending = writes().under(folder);
    std::vector<std::pair<std::wstring, bool>> names;
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((folder + L"*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            std::wstring n = fd.cFileName;
            if (n != L"." && n != L"..")
                names.emplace_back(n, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    sl::with_pending(names, pending);
    for (auto &[n, is_folder] : names)
        out += runtime::narrow(n) + (is_folder ? "/\n" : "\n");
    return h != INVALID_HANDLE_VALUE || !names.empty();
}

int st_available() { return runtime::enabled("storage", nullptr) ? 1 : 0; }

int st_read(const char *path, void *buf, size_t cap, size_t *len)
{
    Caller c = caller(__builtin_return_address(0));
    perf::Scope p(probe(c, "read"));
    std::string call = std::string("read ") + (path ? path : "(null)");
    const Root *r = nullptr;
    std::string rel, why;
    if (!resolve(c, path, false, r, rel, why))
        return done(c, call, SWOFTY_ASSET_INVALID, why);
    std::wstring full;
    uint64_t n = 0;
    if (!locate(*r, rel, full, n))
        return done(c, call, SWOFTY_ASSET_INVALID, missing(c, *r, rel));
    if (len)
        *len = size_t(n);
    if (n > cap)
        return done(c, call, SWOFTY_ASSET_INVALID, "the file is larger than the buffer");
    if (n && !buf)
        return done(c, call, SWOFTY_ASSET_INVALID, "no buffer");
    std::string data = contents(full, size_t(n));
    if (data.size() != n)
        return done(c, call, SWOFTY_ASSET_INVALID, "the file could not be read");
    if (n)
        memcpy(buf, data.data(), size_t(n));
    return done(c, call + bytes(size_t(n)), SWOFTY_ASSET_OK);
}

int st_write(const char *path, const void *data, size_t len)
{
    Caller c = caller(__builtin_return_address(0));
    perf::Scope p(probe(c, "write"));
    std::string call = std::string("write ") + (path ? path : "(null)") + bytes(len);
    if (len && !data)
        return done(c, call, SWOFTY_ASSET_INVALID, "no data");
    const Root *r = nullptr;
    std::string rel, why;
    if (!resolve(c, path, false, r, rel, why))
        return done(c, call, SWOFTY_ASSET_INVALID, why);
    return queued(c, call,
                  writes().replace(write_at(*r, rel), c.id,
                                   len ? std::string(static_cast<const char *>(data), len) : std::string(), floor_of(*r)));
}

int st_append(const char *path, const void *data, size_t len)
{
    Caller c = caller(__builtin_return_address(0));
    perf::Scope p(probe(c, "append"));
    std::string call = std::string("append ") + (path ? path : "(null)") + bytes(len);
    if (len && !data)
        return done(c, call, SWOFTY_ASSET_INVALID, "no data");
    const Root *r = nullptr;
    std::string rel, why;
    if (!resolve(c, path, false, r, rel, why))
        return done(c, call, SWOFTY_ASSET_INVALID, why);
    std::wstring full = write_at(*r, rel);
    std::string more = len ? std::string(static_cast<const char *>(data), len) : std::string();
    uint64_t n = 0;
    if (!r->data.empty() && !size_of(full, n) && size_of(game_at(*r, rel), n)) {
        std::string body = contents(game_at(*r, rel), size_t(n));
        if (body.size() != n)
            return done(c, call, SWOFTY_ASSET_INVALID,
                        where(c.id, rel) + " could not be copied to " + runtime::narrow(r->data) + " to append to it");
        return queued(c, call, writes().replace(full, c.id, body + more, floor_of(*r)));
    }
    if (writes().look(full) || !runtime::file_size(full, &n))
        n = 0;
    return queued(c, call, writes().append(full, c.id, std::move(more), n, floor_of(*r)));
}

int st_remove(const char *path)
{
    Caller c = caller(__builtin_return_address(0));
    perf::Scope p(probe(c, "remove"));
    std::string call = std::string("remove ") + (path ? path : "(null)");
    const Root *r = nullptr;
    std::string rel, why;
    if (!resolve(c, path, false, r, rel, why))
        return done(c, call, SWOFTY_ASSET_INVALID, why);
    uint64_t n = 0;
    std::wstring game = game_at(*r, rel);
    bool in_game = size_of(game, n);
    if (!r->data.empty() && in_game)
        return done(c, call, SWOFTY_ASSET_INVALID, where(c.id, rel) + " stays: the game can't remove files there");
    bool in_data = !r->data.empty() && size_of(data_at(*r, rel), n);
    if (!in_game && !in_data)
        return done(c, call, SWOFTY_ASSET_INVALID, missing(c, *r, rel));
    writes().remove(write_at(*r, rel), c.id, floor_of(*r));
    return done(c, call, SWOFTY_ASSET_OK);
}

int st_size(const char *path, uint64_t *out)
{
    Caller c = caller(__builtin_return_address(0));
    perf::Scope p(probe(c, "size"));
    std::string call = std::string("size ") + (path ? path : "(null)");
    const Root *r = nullptr;
    std::string rel, why;
    if (!resolve(c, path, false, r, rel, why))
        return done(c, call, SWOFTY_ASSET_INVALID, why);
    std::wstring full;
    uint64_t n = 0;
    if (!locate(*r, rel, full, n))
        return done(c, call, SWOFTY_ASSET_INVALID, missing(c, *r, rel));
    if (out)
        *out = n;
    return done(c, call, SWOFTY_ASSET_OK);
}

int st_list(const char *dir, char *buf, size_t cap, size_t *len)
{
    Caller c = caller(__builtin_return_address(0));
    perf::Scope p(probe(c, "list"));
    std::string call = std::string("list ") + (dir && *dir ? dir : ".");
    const Root *r = nullptr;
    std::string rel, why;
    if (!resolve(c, dir, true, r, rel, why))
        return done(c, call, SWOFTY_ASSET_INVALID, why);
    std::string out, theirs;
    if (r->data.empty()) {
        if (!listing(game_at(*r, rel), theirs))
            return done(c, call, SWOFTY_ASSET_INVALID, where(c.id, rel) + " is not a folder");
        out = sl::without_reserved(theirs);
    } else {
        bool mine = listing(data_at(*r, rel), out), game = listing(game_at(*r, rel), theirs);
        if (!mine && !game)
            return done(c, call, SWOFTY_ASSET_INVALID,
                        (rel.empty() ? "." : rel) + " is a folder in neither " + runtime::narrow(r->data) + " nor " +
                            where(c.id, "") + "/");
        out = sl::merge_listing(out, theirs);
    }
    if (len)
        *len = out.size();
    if (out.size() > cap)
        return done(c, call, SWOFTY_ASSET_INVALID, "the listing is larger than the buffer");
    if (!out.empty() && buf)
        memcpy(buf, out.data(), out.size());
    return done(c, call, SWOFTY_ASSET_OK);
}

const SwoftyStorage table = {st_available, st_read, st_write, st_append, st_remove, st_size, st_list};

}

namespace runtime {

const SwoftyStorage *storage_table() { return &table; }

std::wstring storage_file(const std::string &id, const std::string &path, uint64_t *size)
{
    std::string rel;
    if (id.empty() || !sl::inside(path.c_str(), false, rel))
        return {};
    const Root &r = root_of(id);
    for (const std::wstring &full : {r.data.empty() ? std::wstring() : data_at(r, rel), game_at(r, rel)}) {
        if (full.empty())
            continue;
        auto v = writes().look(full);
        uint64_t n = 0;
        if ((v && v->gone) || !runtime::file_size(full, &n))
            continue;
        if (size)
            *size = n;
        return full;
    }
    return {};
}

bool storage_head(const std::string &id, const std::string &path, size_t want, std::string &head, uint64_t &size)
{
    std::string rel;
    std::wstring full;
    if (id.empty() || !sl::inside(path.c_str(), false, rel) || !locate(root_of(id), rel, full, size))
        return false;
    head = contents(full, size_t(std::min<uint64_t>(size, want)));
    return true;
}

std::wstring storage_write_path(const std::string &id, const std::string &path)
{
    std::string rel;
    if (id.empty() || !sl::inside(path.c_str(), false, rel))
        return {};
    const Root &r = root_of(id);
    std::wstring full = write_at(r, rel);
    make_dirs(full, (r.data.empty() ? r.game : r.data).size());
    return full;
}

}
