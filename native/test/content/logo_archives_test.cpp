#include "core/apply/content/logo_archives.hpp"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

namespace la = swofty_core::apply::content::logo_archives;
namespace erp = swofty_core::apply::content::erpfile;
namespace fs = std::filesystem;

static int failures = 0;

static void check(bool ok, const std::string &what)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    failures += !ok;
}

static std::string archive(int resources)
{
    const std::string data = "fragment bytes";
    erp::Archive a;
    a.header.assign(0x30, '\0');
    uint32_t magic = 0x4b505245, version = 4;
    std::memcpy(a.header.data(), &magic, 4);
    std::memcpy(a.header.data() + 4, &version, 4);
    a.version = version;
    for (int i = 0; i < resources; i++) {
        erp::Entry e;
        e.name = "eaid://ui/" + std::to_string(i);
        e.mid.assign(22, '\0');
        erp::Frag f;
        std::memcpy(f.name, "temp", 4);
        f.size = f.packed = data.size();
        e.frags.push_back(f);
        a.entries.push_back(e);
    }
    erp::Source src;
    src.size = data.size() * size_t(resources);
    src.read = [&data](uint64_t, size_t n, char *out) {
        std::memcpy(out, data.data(), n);
        return true;
    };
    std::string bytes, why;
    check(erp::rewrite(
              src, a, {}, [&](const char *p, size_t n) { return bytes.append(p, n), true; }, why),
          "an archive of " + std::to_string(resources) + " resource(s) is written " + why);
    return bytes;
}

int main()
{
    fs::path dir = fs::temp_directory_path() / "swofty_logo_archives_test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const std::string file = "logos_0_flow_boot.erp", good = archive(3);
    auto put = [&](const std::string &bytes) { std::ofstream(dir / file, std::ios::binary | std::ios::trunc) << bytes; };
    auto refused = [&](const std::string &bytes, const la::Records &records, const std::string &reason) {
        put(bytes);
        std::string line;
        bool used = la::reusable(dir, file, records, line);
        check(!used && !fs::exists(dir / file) && line.find(reason) != std::string::npos, reason + ": " + line);
    };

    put(good);
    la::Written written;
    check(la::fault(dir / file, nullptr, &written).empty() && written.size == good.size() && written.count == 3,
          "a written archive gives its size and count");
    la::Records records = {{file, written}};
    std::string line;
    check(la::reusable(dir, file, records, line) && line.empty() && fs::exists(dir / file), "a good file is reused");
    check(la::reusable(dir, file, {}, line) && line.empty(), "a good file with no recorded size is reused");

    refused(archive(0), {}, "it holds 0 resources");
    std::string zeroed = good;
    std::memset(zeroed.data() + 0x30, 0, 4);
    refused(zeroed, records, "it holds 0 resources and 3 were written");
    refused(good.substr(0, 0x30), {}, "unsupported ERP header");
    refused(good.substr(0, good.size() - 1), {}, "a fragment lies past the end of the file");
    refused(std::string(good.size(), '\0'), {}, "not an ERP archive");
    refused(good + "x", records, "bytes and " + std::to_string(good.size()) + " were written");
    refused(archive(2), {{file, {archive(2).size(), 3}}}, "it holds 2 resources and 3 were written");

    line.clear();
    check(!la::reusable(dir, file, records, line) && line.empty(), "a missing file is built without a line");

    check(la::records_parse(la::records_text(records))[file].size == good.size() &&
              la::records_parse(la::records_text(records))[file].count == 3,
          "the records read back");
    check(la::records_parse("").empty() && la::records_parse(std::string(la::RECORDS_FORMAT) + "\na.erp\t1").empty(),
          "a cut records file records nothing");

    fs::remove_all(dir);
    std::printf("%s\n", failures ? "FAILED" : "all logo archive checks passed");
    return failures ? 1 : 0;
}
