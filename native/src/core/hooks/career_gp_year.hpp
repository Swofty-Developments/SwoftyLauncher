#pragma once
#include <string>
#include <string_view>

#include "core/hooks/dispatch.hpp"
#include <swofty/systems/ui.hpp>

namespace swofty_core::hooks::gp_year {

inline constexpr char OPTION[] = "career_gp_year";

// Only the two F1 title keys for the career's starting season. In particular, the 2026 data also
// points at the 2025 keys for last season's titles. Imola inherits its current title from 2025.
inline std::string_view source_year(std::string_view key, int base)
{
    constexpr std::string_view prefix = "lng_track_";
    if (!key.starts_with(prefix))
        return {};
    key.remove_prefix(prefix.size());
    if (key.size() < 3 || key.substr(0, 3).find_first_not_of("abcdefghijklmnopqrstuvwxyz") != std::string_view::npos)
        return {};
    auto code = key.substr(0, 3);
    key.remove_prefix(3);
    if (base == 2026 && (key == "_gp_title_26" || key == "_gp_title_multiline_26"))
        return "2026";
    if ((base == 2025 || code == "imo") && (key == "_gp_title" || key == "_gp_title_multiline"))
        return "2025";
    return {};
}

inline int title(void *, SwoftyHookCall *call)
{
    auto &e = *static_cast<swofty::ui::events::LangLookup *>(call->payload);
    const auto &facts = static_cast<const Context *>(call->context)->facts();
    if (!facts.session || !facts.career || facts.session->season_index <= 0 || setup_mode_of(facts).starts_with("f2"))
        return 0;
    int base = facts.career->data_group == "f1_career_2026" ? 2026 : 2025;
    auto year = source_year(e.key(), base);
    if (year.empty())
        return 0;

    // The year can precede the name. Leave undated, ambiguous and already retitled strings alone.
    auto text = e.text();
    auto at = text.find(year);
    if (at == text.npos)
        return 0;
    for (size_t i = 0; i + 4 <= text.size(); ++i)
        if (i != at && text.substr(i, 4).find_first_not_of("0123456789") == text.npos)
            return 0;
    std::string result(text);
    result.replace(at, year.size(), std::to_string(base + facts.session->season_index));
    e.set_text(result);
    return 0;
}

inline void attach(Table &t)
{
    // Run before normal addon handlers so they can still supply their own title.
    constexpr auto scope = R"([{"mode":["driver_career","my_team"],"session_type":"race",)"
                           R"("data_group":["f1_career_2025","f1_career_2026"]}])";
    t.attach("swofty.core", swofty::ui::events::LangLookup::point, SWOFTY_PHASE_BEFORE, 1000000, scope, title, nullptr, nullptr);
}

}
