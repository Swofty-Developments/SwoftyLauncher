#pragma once
#include <cstddef>
#include <string>
#include <string_view>

// The words for a career that only lacks the addons owning its race dates: it loads, but the game drops those dates,
// and a save makes that permanent. In the game's language, English for every other one.

namespace career::dates_need {

struct Words {
    const char *languages, *lose, *one, *many, *again;
};

inline constexpr Words WORDS[] = {
    {"ger", "Ohne {addons} kann diese Karriere Renntermine verlieren, und beim Speichern bleibt das so.",
     "Schalte das Add-on ein, bevor du die Karriere lädst. Braucht sie es nicht mehr, endet damit diese Warnung.",
     "Schalte die Add-ons ein, bevor du die Karriere lädst. Braucht sie sie nicht mehr, endet damit diese Warnung.",
     "Drücke die Karriere erneut, um sie trotzdem zu laden, oder drücke Zurück."},
    {"spa mex", "Esta carrera puede perder fechas de carrera sin {addons}, y al guardar la pérdida es definitiva.",
     "Activa el complemento antes de cargar la carrera. Si ya no lo necesita, así dejará de salir este aviso.",
     "Activa los complementos antes de cargar la carrera. Si ya no los necesita, así dejará de salir este aviso.",
     "Pulsa la carrera otra vez para cargarla de todos modos, o pulsa Atrás."},
    {"bra", "Esta carreira pode perder datas de corrida sem {addons}, e salvar torna isso permanente.",
     "Ative o complemento antes de carregar a carreira. Se ela não precisar mais dele, este aviso deixa de aparecer.",
     "Ative os complementos antes de carregar a carreira. Se ela não precisar mais deles, este aviso deixa de aparecer.",
     "Pressione a carreira de novo para carregá-la mesmo assim, ou pressione Voltar."},
    {"kor", "{addons} 없이 불러오면 이 커리어의 레이스 날짜가 사라질 수 있으며, 저장하면 되돌릴 수 없습니다.",
     "커리어를 불러오기 전에 해당 애드온을 켜세요. 더 이상 필요하지 않다면 이 경고가 사라집니다.",
     "커리어를 불러오기 전에 해당 애드온들을 모두 켜세요. 더 이상 필요하지 않다면 이 경고가 사라집니다.",
     "그래도 불러오려면 커리어를 다시 선택하고, 아니면 뒤로를 누르세요."},
    {"rus", "Без {addons} эта карьера может потерять даты гонок, а после сохранения это уже не вернуть.",
     "Включите этот аддон до загрузки карьеры. Если он ей больше не нужен, это предупреждение исчезнет.",
     "Включите эти аддоны до загрузки карьеры. Если они ей больше не нужны, это предупреждение исчезнет.",
     "Нажмите на карьеру ещё раз, чтобы всё равно загрузить её, или нажмите «Назад»."},
    {"zhs", "没有 {addons}，此生涯可能丢失比赛日期，存档后将无法恢复。",
     "请在载入生涯前启用该插件。如果生涯已不再需要它，此警告随后会消失。",
     "请在载入生涯前启用这些插件。如果生涯已不再需要它们，此警告随后会消失。", "再次选择该生涯即可仍然载入，或按返回。"},
    {"", "This career may lose race dates without {addons}, and saving makes that permanent.",
     "Turn on the add-on before you load the career. If the career no longer needs it, that also ends this warning.",
     "Turn on the add-ons before you load the career. If the career no longer needs them, that also ends this warning.",
     "Press the career again to load it anyway, or press Back."},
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

// `count` is how many add-ons `addons` names.
inline std::string lose_text(const std::string &addons, size_t count, std::string_view language)
{
    const Words &t = words(language);
    std::string out = t.lose;
    if (size_t at = out.find("{addons}"); at != std::string::npos)
        out.replace(at, 8, addons);
    // Chinese and its full stop take no space between sentences.
    if (std::string_view(t.languages) != "zhs")
        out += " ";
    return out + (count == 1 ? t.one : t.many);
}

}
