#pragma once

#include <string>

namespace era_picker::career_rebuild {

enum class Step { apply, keep, not_career, off, unknown_season, busy };

struct Facts {
    bool career = false, off = false, season_known = false, applied = false, lock_free = true;
};

inline Step step(const Facts &f)
{
    if (!f.career)
        return Step::not_career;
    if (f.off)
        return Step::off;
    if (!f.lock_free)
        return Step::busy;
    if (!f.season_known)
        return Step::unknown_season;
    return f.applied ? Step::keep : Step::apply;
}

inline bool runs(Step s) { return s == Step::apply; }

inline std::string line(Step s, const std::string &what)
{
    switch (s) {
    case Step::apply:
        return what + ": the career season's rules go in before the game builds the standings";
    case Step::keep:
        return what + ": the career season's rules are already in";
    case Step::unknown_season:
        return what + ": the career's season is not known yet; the standings build under the game's own rules";
    case Step::busy:
        return what + ": a session load holds the rules; the standings build with what it put in";
    case Step::off:
    case Step::not_career:
        break;
    }
    return std::string();
}

}
