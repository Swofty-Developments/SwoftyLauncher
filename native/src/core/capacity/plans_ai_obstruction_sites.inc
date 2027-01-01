// Generated from the Steam 1.0.145 scan of the CollidedObstruction behaviour test's masks (the GT3 repo's
// build/scan/aiobstruction_sites.tsv, maskops3.py, tslot.py and widecheck.py; lanes/sixty-scan.md): every ordinary
// instruction that reads or writes +0x50 or +0x58 as a 32-bit mask, and the shifts that build the bits they take.

constexpr FnAt AI_OBSTRUCTION_0[] = {{Build::steam_1_0_145, 0x5f99cb, "41 83 7b 50 00"}};
constexpr FnAt AI_OBSTRUCTION_1[] = {{Build::steam_1_0_145, 0x61bd17, "83 7a 50 00"}};
constexpr FnAt AI_OBSTRUCTION_2[] = {{Build::steam_1_0_145, 0x61bd2e, "8b 42 58"}};
constexpr FnAt AI_OBSTRUCTION_3[] = {{Build::steam_1_0_145, 0x61bd31, "0b 42 50"}};
constexpr FnAt AI_OBSTRUCTION_4[] = {{Build::steam_1_0_145, 0x6479e2, "41 d3 e2"}};
constexpr FnAt AI_OBSTRUCTION_5[] = {{Build::steam_1_0_145, 0x6479e5, "44 09 56 50"}};
constexpr FnAt AI_OBSTRUCTION_6[] = {{Build::steam_1_0_145, 0x647af7, "41 d3 e2"}};
constexpr FnAt AI_OBSTRUCTION_7[] = {{Build::steam_1_0_145, 0x647afa, "44 09 56 58"}};
constexpr FnAt AI_OBSTRUCTION_8[] = {{Build::steam_1_0_145, 0x9bd885, "41 83 78 50 00"}};

constexpr Accessor AI_OBSTRUCTION_SITES[] = {
    {.site = "Ai_Eval_SlowStateFlag+0x9b", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_OBSTRUCTION_0}},
    {.site = "Ai_BehaviourRecovery_GetWeight+0x447", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_OBSTRUCTION_1}},
    {.site = "Ai_BehaviourRecovery_GetWeight+0x45e", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_OBSTRUCTION_2}},
    {.site = "Ai_BehaviourRecovery_GetWeight+0x461", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_OBSTRUCTION_3}},
    {.site = "Ai_BehaviourTestCollidedObstruction_Evaluate+0x112",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_OBSTRUCTION_4}},
    {.site = "Ai_BehaviourTestCollidedObstruction_Evaluate+0x115",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_OBSTRUCTION_5}},
    {.site = "Ai_BehaviourTestCollidedObstruction_Evaluate+0x227",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_OBSTRUCTION_6}},
    {.site = "Ai_BehaviourTestCollidedObstruction_Evaluate+0x22a",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_OBSTRUCTION_7}},
    {.site = "Ai_CannedEvents_Update+0x1175", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_OBSTRUCTION_8}},
};
