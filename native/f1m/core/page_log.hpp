#pragma once
#include <algorithm>
#include <chrono>
#include <mutex>
#include <string>
#include <string_view>

// The lines the game's UI sends for native.log. They carry text from addons: each is marked "ui" and nothing parses them.
namespace f1m {

class PageLog {
public:
    static constexpr size_t MAX_SOURCE = 64;
    static constexpr size_t MAX_TEXT = 400;
    static constexpr int BURST = 100;
    static constexpr int PER_SECOND = 5;
    static constexpr int SESSION_CAP = 2000;

    // One line of at most `max` bytes: control characters and line breaks become spaces, a UTF-8 character stays whole.
    static std::string clean(std::string_view s, size_t max)
    {
        std::string out;
        for (size_t i = 0; i < s.size();) {
            const auto c = static_cast<unsigned char>(s[i]);
            size_t n = c < 0xc0 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
            n = std::min(n, s.size() - i);
            const auto at = [&](size_t k) { return k < n ? static_cast<unsigned char>(s[i + k]) : 0; };
            const bool control = c < 0x20 || c == 0x7f || (c == 0xc2 && at(1) < 0xa0) ||
                                 (c == 0xe2 && at(1) == 0x80 && (at(2) == 0xa8 || at(2) == 0xa9));
            if (out.size() + (control ? 1 : n) > max)
                break;
            if (control)
                out += ' ';
            else
                out.append(s.substr(i, n));
            i += n;
        }
        return out;
    }

    // Hands `write` what goes into the log for this line: nothing while lines come too fast or after the session's cap.
    template <class Write>
    void take(std::string_view level, std::string_view source, std::string_view text, std::chrono::steady_clock::time_point now,
              Write write)
    {
        std::lock_guard<std::mutex> lock(m_);
        if (written_ >= SESSION_CAP) {
            if (!capped_)
                write("ui: suppressed: the session's " + std::to_string(SESSION_CAP) + " lines are used up");
            capped_ = true;
            return;
        }
        if (started_)
            tokens_ = std::min<double>(BURST, tokens_ + std::chrono::duration<double>(now - last_).count() * PER_SECOND);
        started_ = true;
        last_ = now;
        if (tokens_ < 1) {
            ++dropped_;
            return;
        }
        if (dropped_) {
            write("ui: suppressed " + std::to_string(dropped_) + " lines that came too fast");
            dropped_ = 0;
            ++written_;
        }
        tokens_ -= 1;
        ++written_;
        write("ui " + std::string(level) + " " + clean(source, MAX_SOURCE) + ": " + clean(text, MAX_TEXT));
    }

private:
    std::mutex m_;
    std::chrono::steady_clock::time_point last_{};
    double tokens_ = BURST;
    int written_ = 0;
    int dropped_ = 0;
    bool started_ = false;
    bool capped_ = false;
};

} // namespace f1m
