#pragma once
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "platform.hpp"

// What string.guard logs of a string it would not copy (report 11679: the same junk length before each crash at one
// track): who asked for the copy, the FString itself and the memory around it, which holds the record it is a member of.
// Every read goes through Platform::read.
namespace f1m {

struct StringSource {
    // The FString the variant was to be built from.
    uintptr_t at = 0;
    // Return addresses, innermost first, and the exe they are looked up in.
    std::vector<uintptr_t> frames;
    uintptr_t exe = 0;
    size_t exe_size = 0;
};

namespace string_report {
inline constexpr uintptr_t BEFORE = 0x100, AFTER = 0x40;
inline constexpr int WORDS_PER_LINE = 8, CALLERS = 8;

inline std::vector<std::string> lines(Platform &p, const StringSource &from)
{
    char text[96];
    uintptr_t data = 0;
    int32_t num = 0, max = 0;
    std::string head = "string.guard: source ";
    std::snprintf(text, sizeof text, "0x%" PRIx64, static_cast<uint64_t>(from.at));
    head += text;
    if (p.get(from.at, &data) && p.get(from.at + 8, &num) && p.get(from.at + 12, &max)) {
        std::snprintf(text, sizeof text, ", data 0x%" PRIx64 " num %d max %d", static_cast<uint64_t>(data), num, max);
        head += text;
    } else {
        head += ", which does not read";
    }
    head += ", called from";
    int callers = 0;
    for (uintptr_t frame : from.frames) {
        if (frame < from.exe || frame - from.exe >= from.exe_size || callers == CALLERS)
            continue;
        std::snprintf(text, sizeof text, " exe+0x%" PRIx64, static_cast<uint64_t>(frame - from.exe));
        head += text;
        callers++;
    }
    if (!callers)
        head += " nowhere in the exe";
    std::vector<std::string> out{head};
    const uintptr_t first = from.at - BEFORE;
    for (uintptr_t at = first; at < from.at + AFTER; at += WORDS_PER_LINE * 8) {
        const bool below = at < from.at;
        std::snprintf(text, sizeof text, "string.guard: source%c0x%03" PRIx64 ":", below ? '-' : '+',
                      static_cast<uint64_t>(below ? from.at - at : at - from.at));
        std::string line = text;
        for (int i = 0; i < WORDS_PER_LINE; i++) {
            uint64_t word = 0;
            if (p.get(at + i * 8, &word)) {
                std::snprintf(text, sizeof text, " %016" PRIx64, word);
                line += text;
            } else {
                line += " ????????????????";
            }
        }
        out.push_back(line);
    }
    return out;
}
} // namespace string_report

} // namespace f1m
