// Host unit test for the voice commands module (std lib voice): the game's phrase hash, the phrase match, the keyword
// lists and addon commands, what the core does with heard text (core/audio/voice_logic.hpp), and the helpers in
// swofty/systems/voice.hpp against a stand-in table.
#include "core/audio/voice_logic.hpp"

#include <swofty/systems/voice.hpp>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace vl = swofty_core::voice;
namespace vc = swofty::voice;

static int fails;

static void expect(bool ok, const std::string &what)
{
    printf("%s: %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}

static_assert(sizeof(SwoftyVoiceRecogniser) == 24 && offsetof(SwoftyVoiceRecogniser, listen) == 16);
static_assert(sizeof(SwoftyVoice) == 48 && offsetof(SwoftyVoice, state) == 40);
static_assert(sizeof(vc::events::Listen) == 12);
static_assert(offsetof(vc::events::Command, id) == 8 && offsetof(vc::events::Command, confidence) == 12 &&
              offsetof(vc::events::Command, addon) == 16 && offsetof(vc::events::Command, text) == 80 &&
              sizeof(vc::events::Command) == 336);

static void hash_and_key()
{
    expect(vl::phrase_hash("box this lap") == 0xd3782dd760720d0bull, "the game's hash of \"box this lap\"");
    expect(vl::phrase_hash("Box This LAP") == vl::phrase_hash("box this lap"), "the hash lowers A-Z");
    expect(vl::phrase_hash("Race") == 0x6de0021fd211f338ull, "the hash of the list name Race");
    expect(vl::phrase_hash("") == 0, "the empty phrase hashes to 0 (not recognised)");
    expect(vl::key("  Box, this LAP!  ") == "box this lap", "key lowers, drops punctuation and trims");
    expect(vl::key("what's   the gap") == "what's the gap", "key keeps apostrophes and folds spaces");
    expect(vl::key("?!").empty(), "key of punctuation only is empty");
}

static std::vector<const char *> race_list()
{
    std::vector<const char *> p(vl::LIST_PHRASES, nullptr);
    p[0] = "box this lap";
    p[1] = "weather forecast";
    p[3] = "fuel status";
    return p;
}

static void grammar()
{
    vl::Grammar g;
    auto list = race_list();
    g.add_list("Race", list.data());
    g.add_list(nullptr, list.data());
    expect(g.lists() == 1, "a list without a name is skipped");
    expect(!g.has_active(), "no active list before the game picks one");
    const char *enabled[] = {"box this lap", "weather forecast"};
    uint64_t race = vl::phrase_hash("Race");
    g.set_active(race, enabled, 2);
    expect(g.has_active() && g.active_size() == 2 && g.active_name() == "Race", "the active list and its phrases");
    expect(g.match(vl::key("Box this lap.")) && g.match(vl::key("Box this lap."))->text == "box this lap",
           "a game phrase matches whatever its case and punctuation");
    expect(!g.match(vl::key("fuel status")), "a phrase the game left out of the active list does not match");
    std::string all;
    g.append(all);
    expect(all == "box this lap\nweather forecast\n", "commands lists the active phrases");
    for (int i = 0; i < 6; i++)
        g.add_list("More", list.data());
    expect(g.lists() == vl::LISTS, "at most five lists, as the game holds");
}

static void commands()
{
    vl::Commands c;
    uint32_t id = 0;
    expect(c.add("a.addon", "Is there space to pit", id) == SWOFTY_VOICE_OK && id == (vc::ID_BIT | 1),
           "an addon command gets an id with the top bit set");
    uint32_t again = 0;
    expect(c.add("a.addon", "is there space to pit?", again) == SWOFTY_VOICE_OK && again == id,
           "adding the same phrase again gives the same id");
    uint32_t other = 0;
    expect(c.add("b.addon", "is there space to pit", other) == SWOFTY_VOICE_OK && other != id,
           "another addon's phrase is its own command");
    expect(c.add("a.addon", "", id) == SWOFTY_VOICE_BAD_TEXT && id == 0, "an empty phrase is refused");
    expect(c.add("a.addon", "?!", id) == SWOFTY_VOICE_BAD_TEXT, "a phrase without a word is refused");
    expect(c.add("a.addon", "line\nbreak", id) == SWOFTY_VOICE_BAD_TEXT, "a control character is refused");
    expect(c.add("a.addon", "\xff\xfe", id) == SWOFTY_VOICE_BAD_TEXT, "invalid UTF-8 is refused");
    std::string longest(vc::PHRASE_BYTES - 1, 'a');
    expect(c.add("a.addon", longest.c_str(), id) == SWOFTY_VOICE_OK, "a phrase of PHRASE_BYTES - 1 bytes fits");
    std::string too_long(vc::PHRASE_BYTES, 'b');
    expect(c.add("a.addon", too_long.c_str(), id) == SWOFTY_VOICE_BAD_TEXT, "a longer phrase is refused");
    for (uint32_t i = 0; i < vc::COMMANDS; i++)
        c.add("a.addon", ("command " + std::to_string(i)).c_str(), id);
    expect(c.add("a.addon", "one too many", id) == SWOFTY_VOICE_FULL && id == 0, "the list holds COMMANDS phrases");
    const vl::Command *m = c.match(vl::key("Is there space to pit"));
    expect(m && m->addon == "a.addon" && m->id == (vc::ID_BIT | 1), "heard text matches the first addon's command");
}

static void decisions()
{
    vl::Grammar g;
    auto list = race_list();
    g.add_list("Race", list.data());
    const char *enabled[] = {"box this lap"};
    g.set_active(vl::phrase_hash("Race"), enabled, 1);
    vl::Commands c;
    uint32_t id = 0;
    c.add("a.addon", "is there space to pit", id);

    vl::Decision game = vl::decide("Box this lap", g, c);
    expect(game.kind == vl::Decision::Kind::game && game.phrase == "box this lap", "a game phrase runs the game's command");
    vl::Action post = vl::action_for(game, false, 0.8f);
    expect(post.kind == vl::Action::Kind::post && post.phrase == "box this lap", "it posts the game's own phrase");
    vl::GameResult r = vl::game_result(post.phrase, 1.5f);
    expect(r.has_result == 1 && r.hash == 0xd3782dd760720d0bull && !strcmp(r.text, "box this lap") && r.confidence == 1.0f,
           "the game's result carries the phrase hash, its text and a confidence clamped to 1");

    vl::Decision ours = vl::decide("is there space to pit", g, c);
    expect(ours.kind == vl::Decision::Kind::other && ours.id == id && ours.addon == "a.addon",
           "an addon command goes to voice.command with its id");
    vc::events::Command p = vl::command_payload(ours, "is there space to pit", 0.7f);
    expect(p.id == id && vc::text(p) == "is there space to pit" && vc::addon(p) == "a.addon" && p.confidence == 0.7f,
           "the voice.command payload");
    expect(vl::action_for(ours, true, 0.7f).kind == vl::Action::Kind::recognised, "handled text shows as recognised");
    expect(vl::action_for(ours, false, 0.7f).kind == vl::Action::Kind::not_recognised, "unhandled text shows as not recognised");

    vl::Decision free = vl::decide("how far is the car in front", g, c);
    expect(free.kind == vl::Decision::Kind::other && free.id == 0 && free.addon.empty(), "free text has id 0");
    vl::Decision none = vl::decide("", g, c);
    vl::Action nothing = vl::action_for(none, true, 1.0f);
    expect(none.kind == vl::Decision::Kind::nothing && nothing.kind == vl::Action::Kind::not_recognised,
           "nothing heard is not recognised");
    expect(vl::game_result(nothing.phrase, nothing.confidence).hash == 0, "not recognised posts hash 0");

    std::string big(300, 'x');
    vc::events::Command clipped = vl::command_payload(free, big, 1.0f);
    expect(vc::text(clipped).size() == sizeof clipped.text - 1, "long text is cut to the payload");
}

struct FakeList {
    std::vector<uint8_t> bytes = std::vector<uint8_t>(vl::LIST_KEYWORDS + 36 * vl::KEYWORD_STRIDE);

    void kind(int32_t k) { memcpy(bytes.data(), &k, sizeof k); }

    void keyword(size_t i, const char *name, const char *display, uint32_t id, uint8_t flags)
    {
        uint8_t *k = bytes.data() + vl::LIST_KEYWORDS + i * vl::KEYWORD_STRIDE;
        memcpy(k, &name, sizeof name);
        memcpy(k + vl::KEYWORD_DISPLAY, &display, sizeof display);
        memcpy(k + vl::KEYWORD_ID, &id, sizeof id);
        k[vl::KEYWORD_FLAGS] = flags;
    }
};

static void panel()
{
    constexpr uint8_t on = vl::KEYWORD_ENABLED;
    FakeList l;
    l.keyword(0, "Default", "Default", 1, on | vl::KEYWORD_DEFAULT);
    l.keyword(1, "Box", "Box this lap", 2, on);
    l.keyword(2, "Weather", "Weather forecast", 3, on);
    l.keyword(3, "Fuel", "Fuel status", 4, 0);
    l.keyword(4, "Blank", "", 5, on);
    l.keyword(5, "Nameless", nullptr, 6, on);
    l.keyword(7, "After the end", "After the end", 8, on);
    expect(vl::panel_rows(l.bytes.data()) == 2,
           "the panel rows are the enabled keywords with a display name, less the default, up to the first empty slot");
    expect(vl::panel_rows(nullptr) == vl::NPOS, "no active list, no rows to add to");
    l.kind(vl::LIST_QUERY);
    expect(vl::panel_rows(l.bytes.data()) == vl::NPOS, "the engineer's question keeps its own rows");

    FakeList full;
    for (size_t i = 0; i < 36; i++)
        full.keyword(i, "k", "k", uint32_t(i), on);
    expect(vl::panel_rows(full.bytes.data()) == vl::LIST_KEYWORD_SLOTS, "the builder reads at most 35 keywords");

    expect(vl::panel_room(2) == 8 && vl::panel_room(10) == 0 && vl::panel_room(12) == 0 && vl::panel_room(vl::NPOS) == 0,
           "addon rows fill the panel up to ten rows");

    vl::Commands c;
    uint32_t id = 0;
    for (const char *p : {"is there space to pit", "can we undercut him", "copy"})
        c.add("a.addon", p, id);
    std::vector<vl::Command> rows = c.rows(2);
    expect(rows.size() == 2 && rows[0].phrase.text == "is there space to pit" && rows[1].id == (vc::ID_BIT | 2),
           "the first commands take the room, in the order they were added");
    expect(c.rows(0).empty() && c.rows(9).size() == 3, "rows never exceed the room or the commands");

    vl::Decision ours;
    ours.kind = vl::Decision::Kind::other;
    ours.id = vc::ID_BIT | 2;
    expect(vl::action_for(ours, true, 1.0f, true).row == (vc::ID_BIT | 2), "a command with a row selects it");
    expect(vl::action_for(ours, true, 1.0f, false).row == 0, "a command without a row shows as recognised, hidden");
}

static void states_and_copy()
{
    expect(vl::state(false, true, false, true, true) == SWOFTY_VOICE_STATE_OFF, "off when the module is off");
    expect(vl::state(true, false, false, false, false) == SWOFTY_VOICE_STATE_GAME, "the game's own without a recogniser");
    expect(vl::state(true, false, false, true, false) == SWOFTY_VOICE_STATE_WAITING, "waiting for the game's setup");
    expect(vl::state(true, false, true, true, false) == SWOFTY_VOICE_STATE_GAME, "the game kept its own recogniser");
    expect(vl::state(true, true, false, true, false) == SWOFTY_VOICE_STATE_IDLE, "installed and idle");
    expect(vl::state(true, true, false, true, true) == SWOFTY_VOICE_STATE_LISTENING, "installed and listening");

    char small[4];
    size_t len = 0;
    expect(vl::copy_out("abc\nde\n", small, sizeof small, &len) == SWOFTY_VOICE_TOO_SMALL && len == 7,
           "a short buffer gets the length it needs");
    char out[16];
    expect(vl::copy_out("abc\nde\n", out, sizeof out, &len) == SWOFTY_VOICE_OK && !strcmp(out, "abc\nde\n"),
           "commands copies the list");
    expect(vl::check_text("hello", 5) == SWOFTY_VOICE_OK && vl::check_text("hello!", 5) == SWOFTY_VOICE_BAD_TEXT,
           "text longer than its limit is refused");
}

namespace stand_in {

std::string heard_text, added;
float heard_confidence;
SwoftyVoiceRecogniser registered;
bool withdrawn;
std::string list = "box this lap\nweather forecast\nis there space to pit\n";

int recognise(const SwoftyVoiceRecogniser *r)
{
    registered = r ? *r : SwoftyVoiceRecogniser{};
    withdrawn = r == nullptr;
    return SWOFTY_VOICE_OK;
}

int heard(const char *text, float confidence)
{
    heard_text = text;
    heard_confidence = confidence;
    return SWOFTY_VOICE_OK;
}

int commands(char *out, size_t cap, size_t *len) { return vl::copy_out(list, out, cap, len); }

int add(const char *phrase, uint32_t *id)
{
    added = phrase;
    *id = vc::ID_BIT | 7;
    return SWOFTY_VOICE_OK;
}

int state() { return SWOFTY_VOICE_STATE_LISTENING; }

const SwoftyVoice table = {sizeof(SwoftyVoice), SWOFTY_VOICE_VERSION, recognise, heard, commands, add, state};

void listen(void *, int) {}

}

static void sdk_helpers()
{
    expect(!vc::available() && vc::recognise(stand_in::listen) == vc::Result::off && vc::state() == vc::State::off,
           "without the table every helper answers off");
    vc::detail::set_table(&stand_in::table);
    expect(vc::available(), "the stand-in table is found");
    int user = 0;
    expect(vc::recognise(stand_in::listen, &user) == vc::Result::ok && !stand_in::withdrawn &&
               stand_in::registered.size == sizeof(SwoftyVoiceRecogniser) && stand_in::registered.user == &user &&
               stand_in::registered.listen == stand_in::listen,
           "recognise passes its size, user and listen function");
    expect(vc::withdraw() == vc::Result::ok && stand_in::withdrawn, "withdraw passes no recogniser");
    expect(vc::heard("Box this lap", 0.9f) == vc::Result::ok && stand_in::heard_text == "Box this lap" &&
               stand_in::heard_confidence == 0.9f,
           "heard passes the text");
    auto list = vc::commands();
    expect(list.size() == 3 && list[2] == "is there space to pit", "commands splits the list");
    stand_in::list.assign(2000, 'y');
    stand_in::list += '\n';
    list = vc::commands();
    expect(list.size() == 1 && list[0].size() == 2000, "commands grows its buffer for a long list");
    vc::Added a = vc::add("is it clear behind");
    expect(a.ok() && a.id == (vc::ID_BIT | 7) && stand_in::added == "is it clear behind", "add returns the id");
    expect(vc::state() == vc::State::listening, "state");
    expect(!strcmp(vc::name(vc::Result::taken), "taken") && !strcmp(vc::name(vc::State::listening), "listening"), "names");
    vc::detail::set_table(nullptr);
}

int main()
{
    hash_and_key();
    grammar();
    commands();
    decisions();
    panel();
    states_and_copy();
    sdk_helpers();
    printf("%s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
