// Generated from the Steam 1.0.145 scan of the SafeToPullAcross behaviour test's masks (the GT3 repo's
// build/scan/safe_rows.tsv, spillread.py, divebombinc.py and widecheck2.py; lanes/sixty-scan.md): every ordinary
// instruction that builds, reads or writes +0x50 or +0x58 as a 32-bit mask.

constexpr FnAt AI_SAFE_TO_PULL_0[] = {{Build::steam_1_0_145, 0x655464, "ba ff ff ff ff"}};
constexpr FnAt AI_SAFE_TO_PULL_1[] = {{Build::steam_1_0_145, 0x655469, "41 b9 ff ff ff ff"}};
constexpr FnAt AI_SAFE_TO_PULL_2[] = {{Build::steam_1_0_145, 0x65547f, "41 b9 ff ff ff ff"}};
constexpr FnAt AI_SAFE_TO_PULL_3[] = {{Build::steam_1_0_145, 0x6554a5, "41 0f b3 f9"}};
constexpr FnAt AI_SAFE_TO_PULL_4[] = {{Build::steam_1_0_145, 0x6554b8, "ba ff ff ff ff"}};
constexpr FnAt AI_SAFE_TO_PULL_5[] = {{Build::steam_1_0_145, 0x65551c, "0f b3 f2"}};
constexpr FnAt AI_SAFE_TO_PULL_6[] = {{Build::steam_1_0_145, 0x655521, "44 89 c8"}};
constexpr FnAt AI_SAFE_TO_PULL_7[] = {{Build::steam_1_0_145, 0x655524, "49 b8 00 00 00 00 20 00 00 00"}};
constexpr FnAt AI_SAFE_TO_PULL_8[] = {{Build::steam_1_0_145, 0x655535, "89 d0"}};
constexpr FnAt AI_SAFE_TO_PULL_9[] = {{Build::steam_1_0_145, 0x66535f, "41 85 50 50"}};
constexpr FnAt AI_SAFE_TO_PULL_10[] = {{Build::steam_1_0_145, 0x665369, "41 85 50 58"}};

constexpr Accessor AI_SAFE_TO_PULL_SITES[] = {
    {.site = "Ai_BehaviourTestSafeToPullAcross_Evaluate+0x24",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_SAFE_TO_PULL_0}},
    {.site = "Ai_BehaviourTestSafeToPullAcross_Evaluate+0x29",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_SAFE_TO_PULL_1}},
    {.site = "Ai_BehaviourTestSafeToPullAcross_Evaluate+0x3f",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_SAFE_TO_PULL_2}},
    {.site = "Ai_BehaviourTestSafeToPullAcross_Evaluate+0x65",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_SAFE_TO_PULL_3}},
    {.site = "Ai_BehaviourTestSafeToPullAcross_Evaluate+0x78",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_SAFE_TO_PULL_4}},
    {.site = "Ai_BehaviourTestSafeToPullAcross_Evaluate+0xdc",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_SAFE_TO_PULL_5}},
    {.site = "Ai_BehaviourTestSafeToPullAcross_Evaluate+0xe1",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_SAFE_TO_PULL_6}},
    {.site = "Ai_BehaviourTestSafeToPullAcross_Evaluate+0xe4",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_SAFE_TO_PULL_7}},
    {.site = "Ai_BehaviourTestSafeToPullAcross_Evaluate+0xf5",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_SAFE_TO_PULL_8}},
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0x2af",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_SAFE_TO_PULL_9}},
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0x2b9",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_SAFE_TO_PULL_10}},
};
