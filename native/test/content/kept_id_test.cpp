// Host unit test for the stat ids a database row holds: a kept id that a row of the loaded database holds moves to a
// free id (ids::Store::recheck_kept and settle_ids), the box world pools take the ids under the highest, and the
// pool scan names a stat id that two rows hold.
#include "core/apply/content/boot.hpp"
#include "core/apply/content/boot_ahead.hpp"
#include "core/apply/ids.hpp"

#include <cstdio>
#include <map>

using namespace swofty_core;
namespace content = apply::content;
namespace ids = apply::ids;
namespace bw = apply::content::box_world;

static int failures = 0;

static void check(bool ok, const std::string &what)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    failures += !ok;
}

static const char *DAY = "2026-12-09";

using Row = std::map<std::string, std::string>;

struct Db {
    std::map<std::string, std::string> keys;

    void rows(const std::string &table, const std::string &row, const std::vector<Row> &rows)
    {
        keys[table + "._" + row + "_instancecount_"] = std::to_string(rows.size());
        for (std::size_t i = 0; i < rows.size(); i++)
            for (auto &[f, v] : rows[i])
                keys[table + "." + row + "_" + std::to_string(i) + "." + f] = v;
    }

    std::map<std::string, content::PoolScan> scan() const
    {
        auto text = [this](const std::string &path) -> std::optional<std::string> {
            auto it = keys.find(path);
            return it == keys.end() ? std::nullopt : std::optional<std::string>(it->second);
        };
        std::map<std::string, content::PoolScan> out;
        for (auto &s : content::scan_pools(text))
            out[s.registry] = s;
        return out;
    }
};

static Row season(const char *label, int id) { return {{"_metadata_", label}, {"statId", std::to_string(id)}}; }

static Row layer(const char *label, int id, const char *modes, const char *seasons)
{
    return {{"_metadata_", label}, {"statId", std::to_string(id)}, {"game_setup_modes", modes}, {"seasons", seasons}};
}

static Db profile_db()
{
    Db d;
    d.rows("game_setup.seasons", "season",
           {season("season_2023", 5), season("season_2024", 6), season("season_2025", 7), season("season_2026", 8),
            season("sw_2011", 16), season("sw12", 15), season("sw_2010", 24), season("sw_2009", 25), season("sw_2008", 26)});
    d.rows("track_data.track_layers", "TrackLayer",
           {layer("f1", 0, "f1", "season_2025"), layer("f1_26", 11, "f1_26", "season_2026"),
            layer("myteam_26", 12, "", "season_2026"), layer("f2_26", 13, "f2", "season_2026"),
            layer("sw09_world", 25, "swofty_f1", "sw_2009"), layer("sw12_world", 15, "swofty_f1", "sw_2012"),
            layer("f1_swp", 15, "f1_swp", "sw_2012")});
    d.rows("game_setup.branding", "game_setup_branding",
           {{{"_metadata_", "f1"}, {"stat_id", "0"}},
            {{"_metadata_", "f1_26"}, {"stat_id", "10"}},
            {{"_metadata_", "f2_26"}, {"stat_id", "12"}}});
    return d;
}

static void pools_take_the_gaps()
{
    auto scans = profile_db().scan();
    auto &seasons = scans[bw::SEASON_IDS];
    check(content::pool_text(seasons).find("9-14, 17-23, 27-31") != std::string::npos,
          "the season pool holds the ids under the highest: " + content::pool_text(seasons));
    check(!seasons.holes.empty() && seasons.holes.front().first == bw::SEASON_POOL_FIRST,
          "and starts above the stock database's highest season");
    auto &layers = scans[bw::LAYER_IDS];
    check(!layers.holes.empty() && layers.holes.front().first == bw::LAYER_POOL_FIRST && layers.holes.front().second == 14,
          "the layer pool starts above stock layer 13 and leaves 15 and 25 out");
    check(layers.holes.back().second == bw::LAYER_ID_MAX, "and runs to the ceiling");
    auto &branding = scans[bw::BRANDING_IDS];
    check(!branding.holes.empty() && branding.holes.front().first == bw::BRANDING_POOL_FIRST,
          "the branding pool starts above stock branding 12");
}

static void duplicates_are_named()
{
    auto scans = profile_db().scan();
    auto &layers = scans[bw::LAYER_IDS];
    check(layers.duplicates.size() == 1 && layers.duplicates[0].id == 15, "the layer table holds stat id 15 twice");
    check(layers.duplicates[0].shared.empty(), "two modes that differ share nothing");
    std::string line = content::duplicate_line(layers, layers.duplicates[0]);
    check(line == "stat-id clash: table track_data.track_layers holds stat id 15 twice (rows sw12_world, f1_swp)",
          "the line names the table, the id and both rows: " + line);

    Db same = profile_db();
    same.rows("track_data.track_layers", "TrackLayer",
              {layer("a", 15, "swofty_f1,f1_26", "sw_2012,sw_2013"), layer("b", 15, "swofty_f1", "sw_2013")});
    auto again_scans = same.scan();
    auto &again = again_scans[bw::LAYER_IDS];
    check(again.duplicates.size() == 1 && again.duplicates[0].shared == "mode swofty_f1 in season sw_2013",
          "two rows that share a mode and a season are said to double a world");
    check(content::duplicate_line(again, again.duplicates[0]).find("that world is doubled") != std::string::npos,
          "and the line says so");
    check(scans[bw::SEASON_IDS].duplicates.empty(), "a table with no repeated id says nothing");
}

static ids::Store kept_store(const std::map<std::string, std::map<std::string, int64_t>> &kept)
{
    ids::Store s;
    std::string json = R"({"version":1,"ids":{)";
    bool first_reg = true;
    for (auto &[reg, recs] : kept) {
        json += std::string(first_reg ? "" : ",") + "\"" + reg + "\":{";
        first_reg = false;
        bool first = true;
        for (auto &[rec, id] : recs) {
            json +=
                std::string(first ? "" : ",") + "\"" + rec + "\":{\"id\":" + std::to_string(id) + ",\"since\":\"2026-12-06\"}";
            first = false;
        }
        json += "}";
    }
    json += "}}";
    s.load(json);
    return s;
}

static void define(ids::Store &s, const std::map<std::string, content::PoolScan> &scans)
{
    for (auto &[reg, scan] : scans) {
        ids::Pool pool;
        if (!scan.holes.empty())
            pool.ranges = scan.holes;
        else if (scan.lo <= scan.hi)
            pool.ranges.push_back({scan.lo, scan.hi});
        for (auto &spec : content::POOLS)
            if (reg == spec.registry)
                pool.cap = spec.cap;
        s.define_pool(reg, pool);
        s.hold(reg, scan.used);
    }
}

static void kept_ids_the_database_holds_move()
{
    auto scans = profile_db().scan();
    ids::Store s =
        kept_store({{bw::SEASON_IDS, {{"swofty.a/sw_2010_tt", 25}, {"swofty.a/sw_2011_tt", 26}, {"swofty.a/sw_2014", 17}}},
                    {bw::LAYER_IDS, {{"swofty.a/sw_2010_tt", 25}, {"swofty.a/sw_2011_tt", 27}}}});
    define(s, scans);
    auto lines = s.recheck_kept(bw::SEASON_IDS, "", DAY);
    check(lines.size() == 2, "two kept season ids are held by database rows");
    check(s.get(bw::SEASON_IDS, "swofty.a/sw_2010_tt").id == 9 && s.get(bw::SEASON_IDS, "swofty.a/sw_2011_tt").id == 10,
          "and move to the lowest free ids");
    check(s.get(bw::SEASON_IDS, "swofty.a/sw_2014").id == 17, "a kept id no row holds stays");
    bool named = false;
    for (auto &l : lines)
        named |= l.find("swofty.a/sw_2010_tt") != std::string::npos &&
                 l.find("stat id 25 is held by sw_2009") != std::string::npos && l.find("uses 9") != std::string::npos;
    check(named, "one line names the record, the old id, the holding row and the new id: " + lines.front());
    check(s.recheck_kept(bw::SEASON_IDS, "", DAY).empty(), "a second pass moves nothing");
    auto layer_lines = s.recheck_kept(bw::LAYER_IDS, "", DAY);
    check(layer_lines.size() == 1 && s.get(bw::LAYER_IDS, "swofty.a/sw_2010_tt").id == 14 &&
              s.get(bw::LAYER_IDS, "swofty.a/sw_2011_tt").id == 27,
          "the layer kept on 25 moves to 14 and 27 stays");
    check(s.dirty(), "the store is written back");
}

static void careers_keep_their_ids_off_the_free_list()
{
    auto scans = profile_db().scan();
    ids::Store s;
    s.load(R"({"version":1,"ids":{"content.package.season":{"a/box":{"id":25}}},
        "careers":{"c1":{"content.package.season":{"a/box":25,"other/x":9,"other/y":10}}}})");
    define(s, scans);
    auto lines = s.recheck_kept(bw::SEASON_IDS, "", DAY);
    check(lines.size() == 1 && s.get(bw::SEASON_IDS, "a/box").id == 11, "a career's ids are not handed to the moved record");
}

static void no_free_id_keeps_the_id_and_says_so()
{
    Db d = profile_db();
    std::vector<Row> many;
    for (int i = 0; i <= 31; i++)
        if (i != 25)
            many.push_back(season(("s" + std::to_string(i)).c_str(), i));
    d.rows("game_setup.seasons", "season", many);
    auto scans = d.scan();
    ids::Store s = kept_store({{bw::SEASON_IDS, {{"a/box", 25}}}});
    define(s, scans);
    d.rows("game_setup.seasons", "season", {season("sw_2009", 25)});
    s.hold(bw::SEASON_IDS, {{25, "sw_2009"}});
    auto lines = s.recheck_kept(bw::SEASON_IDS, "", DAY);
    check(lines.size() == 1 && lines[0].find("no free id") != std::string::npos && s.get(bw::SEASON_IDS, "a/box").id == 25,
          "with no free id the record keeps its id and the line says so: " + (lines.empty() ? std::string() : lines[0]));
}

static void host_list_and_other_records_only()
{
    auto scans = profile_db().scan();
    ids::Store s = kept_store({{"content.package", {{"swofty.core/swofty_virtual_list", 40}, {"swofty.a/sw_2009", 41}}}});
    define(s, scans);
    s.hold("content.package", {{40, "some_list"}});
    auto lines = s.recheck_kept("content.package", "swofty.core/", DAY);
    check(lines.size() == 1 && s.get("content.package", "swofty.a/sw_2009").id == 41,
          "only the host list moves among the content.package ids; the others are rechecked by label");
}

static void settle_ids_runs_the_recheck()
{
    registry::Store st;
    auto scans = profile_db().scan();
    ids::Store s = kept_store({{bw::LAYER_IDS, {{"swofty.a/sw_2010_tt", 25}}}});
    define(s, scans);
    auto lines = content::settle_ids(s, st, scans, DAY);
    bool moved = false;
    for (auto &l : lines)
        moved |= l.find("swofty.a/sw_2010_tt") != std::string::npos;
    check(moved && s.get(bw::LAYER_IDS, "swofty.a/sw_2010_tt").id == 14, "settle_ids moves a kept box layer off a held id");
}

int main()
{
    pools_take_the_gaps();
    duplicates_are_named();
    kept_ids_the_database_holds_move();
    careers_keep_their_ids_off_the_free_list();
    no_free_id_keeps_the_id_and_says_so();
    host_list_and_other_records_only();
    settle_ids_runs_the_recheck();
    std::printf("%s\n", failures ? "FAILED" : "all kept id checks passed");
    return failures ? 1 : 0;
}
