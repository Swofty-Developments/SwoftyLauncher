#pragma once

#include "core/apply/content/erp_file.hpp"
#include "core/apply/content/logo_cache.hpp"

#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <system_error>

// Whether a cached logo archive is still the file that was written. A damaged one mounted in place of a stock archive
// can stop the game at every start, so it is looked at before each reuse and after each write: its header, its index
// and where the index says the fragments lie, never the data. The records file next to the archives keeps the size and
// resource count each was written with; an archive with no record is judged by its header and index alone.

namespace swofty_core::apply::content::logo_archives {

inline constexpr const char *RECORDS = "written.idx";
inline constexpr const char *RECORDS_FORMAT = "#format\t1";

struct Written {
    uint64_t size = 0, count = 0;
};

using Records = std::map<std::string, Written>;

inline std::string records_text(const Records &records)
{
    std::string out = std::string(RECORDS_FORMAT) + "\n";
    for (auto &[file, w] : records)
        out += file + "\t" + std::to_string(w.size) + "\t" + std::to_string(w.count) + "\n";
    return out;
}

inline Records records_parse(const std::string &text)
{
    Records out;
    size_t at = text.find('\n');
    if (at == std::string::npos || text.compare(0, at, RECORDS_FORMAT))
        return out;
    for (at++; at < text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos)
            break;
        std::string line = text.substr(at, end - at);
        at = end + 1;
        size_t a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
        Written w;
        if (a && b != std::string::npos && logo_cache::number(line.substr(a + 1, b - a - 1), w.size) &&
            logo_cache::number(line.substr(b + 1), w.count))
            out[line.substr(0, a)] = w;
    }
    return out;
}

// Why the archive at `path` must not be mounted, or nothing when it may be; `found` then holds its size and count.
inline std::string fault(const std::filesystem::path &path, const Written *was, Written *found = nullptr)
{
    std::error_code ec;
    uint64_t size = std::filesystem::file_size(path, ec);
    std::ifstream in(path, std::ios::binary);
    if (ec || !in)
        return "it could not be read";
    if (was && size != was->size)
        return "it is " + std::to_string(size) + " bytes and " + std::to_string(was->size) + " were written";
    erpfile::Source src;
    src.size = size;
    src.read = [&in](uint64_t off, size_t n, char *out) {
        in.seekg(std::streamoff(off));
        in.read(out, std::streamsize(n));
        return bool(in);
    };
    erpfile::Archive arc;
    std::string why;
    if (!erpfile::open(src, arc, why))
        return why + " (" + std::to_string(size) + " bytes)";
    uint64_t count = arc.entries.size();
    if (!count || (was && count != was->count))
        return "it holds " + std::to_string(count) + " resources" +
               (was ? " and " + std::to_string(was->count) + " were written" : std::string());
    if (found)
        *found = {size, count};
    return {};
}

// Whether the cached `file` in `dir` may be mounted. A bad one is deleted, so the build makes it again, and `line` says
// why; a missing one is left without a line.
inline bool reusable(const std::filesystem::path &dir, const std::string &file, const Records &records, std::string &line)
{
    std::filesystem::path path = dir / file;
    std::error_code ec;
    if (!std::filesystem::exists(path, ec))
        return false;
    auto was = records.find(file);
    std::string why = fault(path, was == records.end() ? nullptr : &was->second);
    if (why.empty())
        return true;
    std::filesystem::remove(path, ec);
    line = "team.logo: the cached " + file + " is damaged and is not used: " + why;
    return false;
}

}
