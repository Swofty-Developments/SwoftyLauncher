#pragma once

#include <cstdint>
#include <cstring>

namespace runtime::empty_stints {

constexpr uint64_t WORKING_BEGIN = 0xd0;
constexpr uint64_t WORKING_END = 0xd8;
constexpr uint64_t CAR_INDEX = 0xc4;

inline bool no_stints(const void *strategy)
{
    if (!strategy)
        return false;
    const auto *at = static_cast<const uint8_t *>(strategy);
    uint64_t begin = 0, end = 0;
    std::memcpy(&begin, at + WORKING_BEGIN, sizeof begin);
    std::memcpy(&end, at + WORKING_END, sizeof end);
    return begin == end;
}

inline uint8_t car_of(const void *strategy) { return static_cast<const uint8_t *>(strategy)[CAR_INDEX]; }

inline uintptr_t skip_to(const void *strategy, uintptr_t load, uintptr_t none) { return no_stints(strategy) ? load + none : 0; }

constexpr const char *WHEEL_DISPLAY =
    "48 8B 81 D0 00 00 00 48 8B 89 D8 00 00 00 EB 04 48 83 C0 38 48 39 C8 74 0E 83 78 14 FF 74 F1 83 78 08 FF 75 EB EB 07 "
    "48 83 C1 C8 48 89 C8 8B 40 1C 83 F8 FF 74 1B 48 8B 8E 70 0A 00 00 0F B7 51 08 66 33 51 10 0F BF CA BD 02 00 00 00 39 "
    "C8 7E 05 BD 01 00 00 00";
constexpr uintptr_t WHEEL_DISPLAY_NONE = 0x51;

constexpr const char *TYRE_ROW =
    "48 8B 81 D0 00 00 00 48 8B 89 D8 00 00 00 EB 04 48 83 C0 38 48 39 C8 74 0E 83 78 14 FF 74 F1 83 78 08 FF 75 EB EB 07 "
    "48 83 C1 C8 48 89 C8 8B 40 0C 89 44 24 30 48 8B 5E 50 48 85 DB 74 59 48 3B 1D ?? ?? ?? ?? 74 50 F6 43 26 01 75 4A 48 "
    "8B 03 48 89 D9 FF 50 20 84 C0 74 3D 48 8B 4B 58 48 8B 01 FF 50 08 48 8B 10 48 89 C1 FF 52 10 89 C5 48 8B 05 ?? ?? ?? "
    "?? 48 8D 0D ?? ?? ?? ?? FF 50 10 39 C5 75 13 48 8D 54 24 30 48 89 D9 45 31 C0 45 31 C9 E8 ?? ?? ?? ?? 48 8B 87 88 02 "
    "00 00";
constexpr uintptr_t TYRE_ROW_NONE = 0x97;

constexpr const char *RACING_LINE =
    "49 8B 8D D0 00 00 00 49 8B 95 D8 00 00 00 EB 04 48 83 C1 38 48 39 D1 74 13 83 79 14 FF 74 F1 83 79 08 FF 75 EB EB 0C "
    "45 31 C9 EB 19 48 83 C2 C8 48 89 D1";
constexpr uintptr_t RACING_LINE_NONE = 0x27;

constexpr const char *FINAL_LAP =
    "48 8B 8F D0 00 00 00 48 8B 97 D8 00 00 00 EB 12 66 66 66 66 66 2E 0F 1F 84 00 00 00 00 00 48 83 C1 38 48 39 D1 74 17 "
    "83 79 14 FF 74 F1 83 79 08 FF 75 EB 3B 41 20 74 12 C5 C8 57 F6 EB 14 48 83 C2 C8 48 89 D1 3B 41 20 75 EE";
constexpr uintptr_t FINAL_LAP_NONE = 0x38;

constexpr const char *PIT_LAP_VALUE =
    "48 8B 88 D0 00 00 00 48 8B 80 D8 00 00 00 EB 11 66 66 66 66 2E 0F 1F 84 00 00 00 00 00 48 83 C1 38 48 39 C1 74 0E 83 "
    "79 14 FF 74 F1 83 79 08 FF 75 EB EB 07 48 83 C0 C8 48 89 C1 C5 FA 2A 71 1C C5 F8 28 C6";
constexpr uintptr_t PIT_LAP_VALUE_NONE = 0x40;

}
