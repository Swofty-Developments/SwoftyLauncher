#pragma once

#include <swofty/systems/voice.hpp>

#include "core/runtime/utf8.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

// The voice commands module's logic (core/audio/voice.cpp, docs/reference/std/voice.md, re/db/subsystems/voice.md):
// the game's keyword lists as the game hands them to its recogniser, the addons' commands, the match of what the
// recogniser heard, and the actions the core's recogniser runs on the game's speech update.

namespace swofty_core::voice {

namespace vc = swofty::voice;

// The game's speech module, read through the config pointer its recogniser factory gets (module + 0x30).
inline constexpr size_t CONFIG_STATUS = 0x8, CONFIG_ALLOCATOR = 0x138, CONFIG_ON_RESULT = 0x170;
inline constexpr size_t MODULE_CONFIG = 0x30, MODULE_ON_UI_ACTION = 0x86b20, MODULE_ON_UI_ACTION_CTX = 0x86b28;
inline constexpr int32_t STATUS_READY = 4;
inline constexpr uint32_t UI_RECOGNISED_HIDDEN = 2;
inline constexpr size_t LIST_PHRASES = 36, LISTS = 5, RESULT_TEXT = 0x40;
inline constexpr size_t NPOS = ~size_t(0);

// VoiceRecognitionResult (re/db/structs/VoiceRecognitionResult.h).
struct GameResult {
    uint8_t has_result;
    uint8_t consumed;
    uint8_t flag;
    uint8_t pad[5];
    uint64_t hash;
    void *text_vtable;
    uint64_t text_capacity;
    char *text_ptr;
    char text[RESULT_TEXT];
    float confidence;
    uint32_t pad2;
};
static_assert(sizeof(GameResult) == 0x70);
static_assert(offsetof(GameResult, hash) == 0x08);
static_assert(offsetof(GameResult, text) == 0x28);
static_assert(offsetof(GameResult, confidence) == 0x68);

inline bool fires(std::string_view point)
{
    return point == vc::events::Listen::point || point == vc::events::Command::point;
}

inline char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }

// The game's phrase hash: FNV-1a 64 over the bytes with A-Z lowered; the empty string is 0.
inline uint64_t phrase_hash(std::string_view s)
{
    if (s.empty())
        return 0;
    uint64_t h = 0xcbf29ce484222325ull;
    for (char c : s)
        h = (h ^ uint8_t(lower(c))) * 0x100000001b3ull;
    return h;
}

// The form two phrases are compared in: letters lowered, ASCII punctuation and spaces as one space, trimmed.
inline std::string key(std::string_view s)
{
    std::string out;
    bool gap = false;
    for (char c : s) {
        unsigned char u = uint8_t(c);
        bool word = u >= 0x80 || (u >= '0' && u <= '9') || (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || u == '\'';
        if (!word) {
            gap = !out.empty();
            continue;
        }
        if (gap)
            out += ' ';
        gap = false;
        out += lower(c);
    }
    return out;
}

// UTF-8 of 1 .. max bytes with no control character.
inline int check_text(const char *s, size_t max)
{
    if (!s || !*s)
        return SWOFTY_VOICE_BAD_TEXT;
    size_t n = strnlen(s, max + 1);
    if (n > max || utf8_prefix(s, n, max) != n)
        return SWOFTY_VOICE_BAD_TEXT;
    return SWOFTY_VOICE_OK;
}

struct Phrase {
    std::string text, key;
};

inline Phrase phrase(const char *text) { return {text ? text : "", key(text ? text : "")}; }

// The game's keyword lists, as its setup hands them to the recogniser, and the active list's enabled phrases.
class Grammar {
public:
    void add_list(const char *name, const char *const *phrases)
    {
        if (lists_.size() >= LISTS || !name)
            return;
        List l{name, phrase_hash(name), {}};
        for (size_t i = 0; phrases && i < LIST_PHRASES; i++)
            if (phrases[i] && *phrases[i])
                l.phrases.push_back(phrase(phrases[i]));
        lists_.push_back(std::move(l));
    }

    void set_active(uint64_t hash, const char *const *phrases, int count)
    {
        active_hash_ = hash;
        active_.clear();
        for (int i = 0; phrases && i < count && i < int(LIST_PHRASES); i++)
            if (phrases[i] && *phrases[i])
                active_.push_back(phrase(phrases[i]));
    }

    bool has_active() const { return active_hash_ != 0; }
    size_t lists() const { return lists_.size(); }
    size_t active_size() const { return active_.size(); }

    std::string active_name() const
    {
        for (const List &l : lists_)
            if (l.hash == active_hash_)
                return l.name;
        return {};
    }

    const Phrase *match(std::string_view text_key) const
    {
        for (const Phrase &p : active_)
            if (!text_key.empty() && p.key == text_key)
                return &p;
        return nullptr;
    }

    void append(std::string &out) const
    {
        for (const Phrase &p : active_)
            out += p.text + '\n';
    }

private:
    struct List {
        std::string name;
        uint64_t hash;
        std::vector<Phrase> phrases;
    };
    std::vector<List> lists_;
    std::vector<Phrase> active_;
    uint64_t active_hash_ = 0;
};

struct Command {
    uint32_t id;
    std::string addon;
    Phrase phrase;
};

// The addons' own commands.
class Commands {
public:
    int add(const std::string &addon, const char *text, uint32_t &id)
    {
        id = 0;
        if (int r = check_text(text, vc::PHRASE_BYTES - 1); r != SWOFTY_VOICE_OK)
            return r;
        Phrase p = phrase(text);
        if (p.key.empty())
            return SWOFTY_VOICE_BAD_TEXT;
        for (const Command &c : list_)
            if (c.addon == addon && c.phrase.key == p.key) {
                id = c.id;
                return SWOFTY_VOICE_OK;
            }
        if (list_.size() >= vc::COMMANDS)
            return SWOFTY_VOICE_FULL;
        id = vc::ID_BIT | uint32_t(list_.size() + 1);
        list_.push_back({id, addon, std::move(p)});
        return SWOFTY_VOICE_OK;
    }

    const Command *match(std::string_view text_key) const
    {
        for (const Command &c : list_)
            if (!text_key.empty() && c.phrase.key == text_key)
                return &c;
        return nullptr;
    }

    void append(std::string &out) const
    {
        for (const Command &c : list_)
            out += c.phrase.text + '\n';
    }

private:
    std::vector<Command> list_;
};

// What the core does with what the recogniser heard: run the game's command (game), hand it to the addons (other),
// or tell the game it was not recognised (nothing: empty text).
struct Decision {
    enum class Kind : uint8_t { game, other, nothing } kind = Kind::nothing;
    std::string phrase;
    uint32_t id = 0;
    std::string addon;
};

inline Decision decide(std::string_view text, const Grammar &g, const Commands &c)
{
    Decision d;
    std::string k = key(text);
    if (k.empty())
        return d;
    if (const Phrase *p = g.match(k)) {
        d.kind = Decision::Kind::game;
        d.phrase = p->text;
        return d;
    }
    d.kind = Decision::Kind::other;
    if (const Command *cmd = c.match(k)) {
        d.id = cmd->id;
        d.addon = cmd->addon;
    }
    return d;
}

inline vc::events::Command command_payload(const Decision &d, std::string_view text, float confidence)
{
    vc::events::Command p{};
    p.id = d.id;
    p.confidence = confidence;
    memcpy(p.addon, d.addon.data(), std::min(d.addon.size(), sizeof p.addon - 1));
    memcpy(p.text, text.data(), std::min(text.size(), sizeof p.text - 1));
    return p;
}

// The game's result for a phrase of its active list (hash 0, no text: not recognised).
inline GameResult game_result(std::string_view text, float confidence)
{
    GameResult r{};
    r.has_result = 1;
    r.hash = phrase_hash(text);
    r.text_capacity = RESULT_TEXT;
    size_t n = std::min(text.size(), RESULT_TEXT - 1);
    memcpy(r.text, text.data(), n);
    r.confidence = confidence < 0.0f ? 0.0f : confidence > 1.0f ? 1.0f : confidence;
    return r;
}

// What the core's recogniser does on the game's next speech update.
struct Action {
    enum class Kind : uint8_t { post, recognised, not_recognised } kind;
    std::string phrase;
    float confidence = 1.0f;
};

inline Action action_for(const Decision &d, bool handled, float confidence)
{
    if (d.kind == Decision::Kind::game)
        return {Action::Kind::post, d.phrase, confidence};
    if (d.kind == Decision::Kind::other && handled)
        return {Action::Kind::recognised, {}, confidence};
    return {Action::Kind::not_recognised, {}, 0.0f};
}

inline int state(bool on, bool installed, bool game_kept, bool has_recogniser, bool listening)
{
    if (!on)
        return SWOFTY_VOICE_STATE_OFF;
    if (installed)
        return listening ? SWOFTY_VOICE_STATE_LISTENING : SWOFTY_VOICE_STATE_IDLE;
    if (game_kept || !has_recogniser)
        return SWOFTY_VOICE_STATE_GAME;
    return SWOFTY_VOICE_STATE_WAITING;
}

// commands(): the active list, then the addons' commands, '\n' after each.
inline int copy_out(const std::string &all, char *out, size_t cap, size_t *len)
{
    if (len)
        *len = all.size();
    if (!out || cap < all.size() + 1)
        return SWOFTY_VOICE_TOO_SMALL;
    memcpy(out, all.data(), all.size());
    out[all.size()] = '\0';
    return SWOFTY_VOICE_OK;
}

}
