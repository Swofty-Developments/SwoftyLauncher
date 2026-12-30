#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "core/runtime/json.hpp"

// The words for a career holding a sponsor an add-on adds that this profile's database lacks: the loading screen can get
// stuck, and the game drops the sponsor's record while it loads, so a save makes that permanent. In the game's language,
// English for every other one.

namespace career::sponsor_need {

struct Sponsor {
    std::string name, addon;
    // The add-on is on, so it is the sponsor that has to be added again.
    bool on = false;
};

inline std::vector<Sponsor> parse(const json::Value &list)
{
    std::vector<Sponsor> out;
    for (const json::Value &s : list.a) {
        if (s["name"].type != json::Value::Str || s["addon"].type != json::Value::Str)
            continue;
        out.push_back({s["name"].s, s["addon"].s, s["on"].type == json::Value::Bool && s["on"].b});
    }
    return out;
}

struct Words {
    const char *languages, *one, *many, *turn_on, *add_one, *add_many;
};

inline constexpr Words WORDS[] = {
    {"ger",
     "Diese Karriere hat den Sponsor {sponsors}, den dieses Profil nicht hat. Sie kann beim Laden hängen bleiben, und wenn "
     "du ohne ihn speicherst, verliert die Karriere diesen Sponsor.",
     "Diese Karriere hat Sponsoren, die dieses Profil nicht hat: {sponsors}. Sie kann beim Laden hängen bleiben, und wenn du "
     "ohne sie speicherst, verliert die Karriere diese Sponsoren.",
     "Schalte ein: {addons}.", "Füge ihn wieder hinzu in: {addons}.", "Füge sie wieder hinzu in: {addons}."},
    {"spa mex",
     "Esta carrera tiene el patrocinador {sponsors}, que este perfil no tiene. Puede quedarse atascada al cargar, y si "
     "guardas sin él, la carrera pierde este patrocinador.",
     "Esta carrera tiene patrocinadores que este perfil no tiene: {sponsors}. Puede quedarse atascada al cargar, y si "
     "guardas sin ellos, la carrera pierde estos patrocinadores.",
     "Activa: {addons}.", "Vuelve a añadirlo en: {addons}.", "Vuelve a añadirlos en: {addons}."},
    {"bra",
     "Esta carreira tem o patrocinador {sponsors}, que este perfil não tem. Ela pode travar no carregamento, e se você salvar "
     "sem ele, a carreira perde este patrocinador.",
     "Esta carreira tem patrocinadores que este perfil não tem: {sponsors}. Ela pode travar no carregamento, e se você salvar "
     "sem eles, a carreira perde estes patrocinadores.",
     "Ative: {addons}.", "Adicione-o novamente em: {addons}.", "Adicione-os novamente em: {addons}."},
    {"kor",
     "이 커리어에는 이 프로필에 없는 스폰서({sponsors})가 있습니다. 불러오는 중에 멈출 수 있으며, 이 상태로 저장하면 커리어에서 "
     "이 스폰서가 사라집니다.",
     "이 커리어에는 이 프로필에 없는 스폰서들({sponsors})이 있습니다. 불러오는 중에 멈출 수 있으며, 이 상태로 저장하면 "
     "커리어에서 "
     "이 스폰서들이 사라집니다.",
     "다음을 켜세요: {addons}.", "다음에서 다시 추가하세요: {addons}.", "다음에서 다시 추가하세요: {addons}."},
    {"rus",
     "В этой карьере есть спонсор {sponsors}, которого нет в этом профиле. Она может зависнуть на загрузке, а если сохранить "
     "без него, карьера потеряет этого спонсора.",
     "В этой карьере есть спонсоры, которых нет в этом профиле: {sponsors}. Она может зависнуть на загрузке, а если "
     "сохранить без них, карьера потеряет этих спонсоров.",
     "Включите: {addons}.", "Добавьте его снова в: {addons}.", "Добавьте их снова в: {addons}."},
    {"zhs", "此生涯包含本配置中没有的赞助商 {sponsors}。载入时可能会卡住；如果在缺少它的情况下存档，生涯将失去该赞助商。",
     "此生涯包含本配置中没有的赞助商 {sponsors}。载入时可能会卡住；如果在缺少它们的情况下存档，生涯将失去这些赞助商。",
     "请启用：{addons}。", "请在以下插件中重新添加：{addons}。", "请在以下插件中重新添加：{addons}。"},
    {"",
     "This career has the sponsor {sponsors}, which this profile does not have. It can get stuck loading, and if you save "
     "without it, the career loses this sponsor.",
     "This career has sponsors this profile does not have: {sponsors}. It can get stuck loading, and if you save without "
     "them, the career loses these sponsors.",
     "Turn on: {addons}.", "Add it again in: {addons}.", "Add them again in: {addons}."},
};

inline const Words &words(std::string_view language)
{
    constexpr size_t n = sizeof WORDS / sizeof *WORDS;
    for (size_t i = 0; i + 1 < n; ++i) {
        std::string_view codes = WORDS[i].languages;
        for (size_t at = 0; language.size() == 3 && at + 3 <= codes.size(); at += 4)
            if (codes.substr(at, 3) == language)
                return WORDS[i];
    }
    return WORDS[n - 1];
}

inline std::string text(const std::vector<Sponsor> &sponsors, std::string_view language)
{
    constexpr size_t MAX_NAMES = 4;
    const Words &t = words(language);
    const bool chinese = std::string_view(t.languages) == "zhs";
    const char *comma = chinese ? "、" : ", ";
    std::string names, off, on;
    size_t added_again = 0;
    for (size_t i = 0; i < sponsors.size(); ++i) {
        const Sponsor &s = sponsors[i];
        if (i < MAX_NAMES)
            names += (i ? comma : "") + s.name;
        std::string &addons = s.on ? on : off;
        added_again += s.on;
        if ((comma + addons + comma).find(comma + s.addon + comma) == std::string::npos)
            addons += (addons.empty() ? "" : comma) + s.addon;
    }
    if (sponsors.size() > MAX_NAMES)
        names += " +" + std::to_string(sponsors.size() - MAX_NAMES);
    auto with = [](std::string from, std::string_view key, const std::string &value) {
        if (size_t at = from.find(key); at != std::string::npos)
            from.replace(at, key.size(), value);
        return from;
    };
    // Chinese and its full stop take no space between sentences.
    const char *space = chinese ? "" : " ";
    std::string out = with(sponsors.size() == 1 ? t.one : t.many, "{sponsors}", names);
    if (!off.empty())
        out += space + with(t.turn_on, "{addons}", off);
    if (!on.empty())
        out += space + with(added_again == 1 ? t.add_one : t.add_many, "{addons}", on);
    return out;
}

}
