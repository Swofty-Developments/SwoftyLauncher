// Generated from the Steam 1.0.145 scan of the Alongside behaviour test's neighbour masks (the GT3 repo's
// build/scan/aineighbour_sites.tsv, maskops3.py, masktrace.py and widecheck.py; lanes/sixty-scan.md): every ordinary
// instruction that reads or writes +0x50, +0x58 or +0x90 as a 32-bit mask, the shifts that build the bits they take,
// and two moves (Evaluate's mov r15d, 1 and mov ecx, r14d) that start the run reaching a load no hook can cover alone.
// AI_NEIGHBOUR_144, added by hand, is the `bt r8d, ecx` on the HumanAttemptingDivebomb test's mask that the run of
// AI_NEIGHBOUR_111's shl covers, so the run widens it with the shl (plans_ai_divebomb.cpp widens the load before it).

constexpr FnAt AI_NEIGHBOUR_0[] = {{Build::steam_1_0_145, 0x6169f0, "44 8b 42 50"}};
constexpr FnAt AI_NEIGHBOUR_1[] = {{Build::steam_1_0_145, 0x6169f4, "44 0b 42 58"}};
constexpr FnAt AI_NEIGHBOUR_2[] = {{Build::steam_1_0_145, 0x621c5a, "c7 41 50 00 00 00 00"}};
constexpr FnAt AI_NEIGHBOUR_3[] = {{Build::steam_1_0_145, 0x621c6a, "c7 41 58 00 00 00 00"}};
constexpr FnAt AI_NEIGHBOUR_4[] = {{Build::steam_1_0_145, 0x621cf6, "d3 e2"}};
constexpr FnAt AI_NEIGHBOUR_5[] = {{Build::steam_1_0_145, 0x621cf8, "09 10"}};
constexpr FnAt AI_NEIGHBOUR_6[] = {{Build::steam_1_0_145, 0x621df5, "44 8b bf 90 00 00 00"}};
constexpr FnAt AI_NEIGHBOUR_7[] = {{Build::steam_1_0_145, 0x621dfc, "45 0f b3 f7"}};
constexpr FnAt AI_NEIGHBOUR_8[] = {{Build::steam_1_0_145, 0x621e00, "44 89 bf 90 00 00 00"}};
constexpr FnAt AI_NEIGHBOUR_9[] = {{Build::steam_1_0_145, 0x621e6a, "41 d3 e7"}};
constexpr FnAt AI_NEIGHBOUR_10[] = {{Build::steam_1_0_145, 0x621e72, "8b 01"}};
constexpr FnAt AI_NEIGHBOUR_11[] = {{Build::steam_1_0_145, 0x621e74, "44 0f ab f0"}};
constexpr FnAt AI_NEIGHBOUR_12[] = {{Build::steam_1_0_145, 0x621e78, "89 01"}};
constexpr FnAt AI_NEIGHBOUR_13[] = {{Build::steam_1_0_145, 0x621e98, "41 bf 01 00 00 00"}};
constexpr FnAt AI_NEIGHBOUR_14[] = {{Build::steam_1_0_145, 0x621e9e, "44 89 f1"}};
constexpr FnAt AI_NEIGHBOUR_15[] = {{Build::steam_1_0_145, 0x621ea1, "41 d3 e7"}};
constexpr FnAt AI_NEIGHBOUR_16[] = {{Build::steam_1_0_145, 0x621ea4, "44 09 7f 58"}};
constexpr FnAt AI_NEIGHBOUR_17[] = {{Build::steam_1_0_145, 0x621ea8, "8b 47 50"}};
constexpr FnAt AI_NEIGHBOUR_18[] = {{Build::steam_1_0_145, 0x621ec1, "44 85 f8"}};
constexpr FnAt AI_NEIGHBOUR_19[] = {{Build::steam_1_0_145, 0x621edb, "44 85 38"}};
constexpr FnAt AI_NEIGHBOUR_20[] = {{Build::steam_1_0_145, 0x621ef0, "44 85 bf 90 00 00 00"}};
constexpr FnAt AI_NEIGHBOUR_21[] = {{Build::steam_1_0_145, 0x621efd, "44 89 f8"}};
constexpr FnAt AI_NEIGHBOUR_22[] = {{Build::steam_1_0_145, 0x621f00, "f7 d0"}};
constexpr FnAt AI_NEIGHBOUR_23[] = {{Build::steam_1_0_145, 0x621f02, "21 87 90 00 00 00"}};
constexpr FnAt AI_NEIGHBOUR_24[] = {{Build::steam_1_0_145, 0x622536, "44 0b bf 90 00 00 00"}};
constexpr FnAt AI_NEIGHBOUR_25[] = {{Build::steam_1_0_145, 0x622574, "45 8b 4a 50"}};
constexpr FnAt AI_NEIGHBOUR_26[] = {{Build::steam_1_0_145, 0x622578, "45 0b 4a 58"}};
constexpr FnAt AI_NEIGHBOUR_27[] = {{Build::steam_1_0_145, 0x622587, "41 0f a3 c9"}};
constexpr FnAt AI_NEIGHBOUR_28[] = {{Build::steam_1_0_145, 0x622dd7, "41 8b 47 50"}};
constexpr FnAt AI_NEIGHBOUR_29[] = {{Build::steam_1_0_145, 0x622ddb, "41 0b 47 58"}};
constexpr FnAt AI_NEIGHBOUR_30[] = {{Build::steam_1_0_145, 0x622e30, "41 8b 57 50"}};
constexpr FnAt AI_NEIGHBOUR_31[] = {{Build::steam_1_0_145, 0x622e34, "0f a3 ca"}};
constexpr FnAt AI_NEIGHBOUR_32[] = {{Build::steam_1_0_145, 0x622ece, "d3 e2"}};
constexpr FnAt AI_NEIGHBOUR_33[] = {{Build::steam_1_0_145, 0x622ed5, "41 85 57 58"}};
constexpr FnAt AI_NEIGHBOUR_34[] = {{Build::steam_1_0_145, 0x622ef0, "45 8b 47 50"}};
constexpr FnAt AI_NEIGHBOUR_35[] = {{Build::steam_1_0_145, 0x622ef4, "45 0b 47 58"}};
constexpr FnAt AI_NEIGHBOUR_36[] = {{Build::steam_1_0_145, 0x622ef8, "41 85 d0"}};
constexpr FnAt AI_NEIGHBOUR_37[] = {{Build::steam_1_0_145, 0x6257ce, "44 8b 52 58"}};
constexpr FnAt AI_NEIGHBOUR_38[] = {{Build::steam_1_0_145, 0x6257d2, "45 0f a3 c2"}};
constexpr FnAt AI_NEIGHBOUR_39[] = {{Build::steam_1_0_145, 0x625825, "44 8b 52 50"}};
constexpr FnAt AI_NEIGHBOUR_40[] = {{Build::steam_1_0_145, 0x62582c, "45 0f a3 da"}};
constexpr FnAt AI_NEIGHBOUR_41[] = {{Build::steam_1_0_145, 0x6259f4, "8b 48 50"}};
constexpr FnAt AI_NEIGHBOUR_42[] = {{Build::steam_1_0_145, 0x6259f7, "0b 48 58"}};
constexpr FnAt AI_NEIGHBOUR_43[] = {{Build::steam_1_0_145, 0x625a0a, "83 78 50 00"}};
constexpr FnAt AI_NEIGHBOUR_44[] = {{Build::steam_1_0_145, 0x6269b3, "41 8b 5b 50"}};
constexpr FnAt AI_NEIGHBOUR_45[] = {{Build::steam_1_0_145, 0x6269c0, "0f a3 cb"}};
constexpr FnAt AI_NEIGHBOUR_46[] = {{Build::steam_1_0_145, 0x647fb7, "41 d3 e2"}};
constexpr FnAt AI_NEIGHBOUR_47[] = {{Build::steam_1_0_145, 0x64803f, "44 8b 62 50"}};
constexpr FnAt AI_NEIGHBOUR_48[] = {{Build::steam_1_0_145, 0x648043, "44 0b 62 58"}};
constexpr FnAt AI_NEIGHBOUR_49[] = {{Build::steam_1_0_145, 0x64804b, "45 85 d4"}};
constexpr FnAt AI_NEIGHBOUR_50[] = {{Build::steam_1_0_145, 0x64d948, "41 d3 e6"}};
constexpr FnAt AI_NEIGHBOUR_51[] = {{Build::steam_1_0_145, 0x64e908, "41 8b 50 50"}};
constexpr FnAt AI_NEIGHBOUR_52[] = {{Build::steam_1_0_145, 0x64e90c, "41 0b 50 58"}};
constexpr FnAt AI_NEIGHBOUR_53[] = {{Build::steam_1_0_145, 0x64e910, "44 85 f2"}};
constexpr FnAt AI_NEIGHBOUR_54[] = {{Build::steam_1_0_145, 0x64f054, "45 8b 48 50"}};
constexpr FnAt AI_NEIGHBOUR_55[] = {{Build::steam_1_0_145, 0x64f058, "45 8b 40 58"}};
constexpr FnAt AI_NEIGHBOUR_56[] = {{Build::steam_1_0_145, 0x64f05c, "44 0b 4a 50"}};
constexpr FnAt AI_NEIGHBOUR_57[] = {{Build::steam_1_0_145, 0x64f060, "44 0b 42 58"}};
constexpr FnAt AI_NEIGHBOUR_58[] = {{Build::steam_1_0_145, 0x64f069, "45 85 c9"}};
constexpr FnAt AI_NEIGHBOUR_59[] = {{Build::steam_1_0_145, 0x64f06e, "45 85 c0"}};
constexpr FnAt AI_NEIGHBOUR_60[] = {{Build::steam_1_0_145, 0x64f077, "45 85 c9"}};
constexpr FnAt AI_NEIGHBOUR_61[] = {{Build::steam_1_0_145, 0x64f07c, "45 85 c0"}};
constexpr FnAt AI_NEIGHBOUR_62[] = {{Build::steam_1_0_145, 0x652642, "83 79 50 00"}};
constexpr FnAt AI_NEIGHBOUR_63[] = {{Build::steam_1_0_145, 0x652678, "8b 41 50"}};
constexpr FnAt AI_NEIGHBOUR_64[] = {{Build::steam_1_0_145, 0x65267b, "0f a3 f0"}};
constexpr FnAt AI_NEIGHBOUR_65[] = {{Build::steam_1_0_145, 0x6526f9, "83 79 58 00"}};
constexpr FnAt AI_NEIGHBOUR_66[] = {{Build::steam_1_0_145, 0x652738, "8b 41 58"}};
constexpr FnAt AI_NEIGHBOUR_67[] = {{Build::steam_1_0_145, 0x65273b, "0f a3 f0"}};
constexpr FnAt AI_NEIGHBOUR_68[] = {{Build::steam_1_0_145, 0x6557a8, "41 8b 6a 50"}};
constexpr FnAt AI_NEIGHBOUR_69[] = {{Build::steam_1_0_145, 0x6557ac, "45 8b 42 58"}};
constexpr FnAt AI_NEIGHBOUR_70[] = {{Build::steam_1_0_145, 0x655859, "41 d3 e4"}};
constexpr FnAt AI_NEIGHBOUR_71[] = {{Build::steam_1_0_145, 0x65585c, "45 89 c6"}};
constexpr FnAt AI_NEIGHBOUR_72[] = {{Build::steam_1_0_145, 0x65585f, "45 21 e6"}};
constexpr FnAt AI_NEIGHBOUR_73[] = {{Build::steam_1_0_145, 0x655862, "41 21 ec"}};
constexpr FnAt AI_NEIGHBOUR_74[] = {{Build::steam_1_0_145, 0x655865, "45 09 f4"}};
constexpr FnAt AI_NEIGHBOUR_75[] = {{Build::steam_1_0_145, 0x655a4c, "41 8b 53 58"}};
constexpr FnAt AI_NEIGHBOUR_76[] = {{Build::steam_1_0_145, 0x655a50, "41 0b 53 50"}};
constexpr FnAt AI_NEIGHBOUR_77[] = {{Build::steam_1_0_145, 0x655a64, "44 0f a3 d2"}};
constexpr FnAt AI_NEIGHBOUR_78[] = {{Build::steam_1_0_145, 0x655b32, "8b 69 58"}};
constexpr FnAt AI_NEIGHBOUR_79[] = {{Build::steam_1_0_145, 0x655b35, "85 ed"}};
constexpr FnAt AI_NEIGHBOUR_80[] = {{Build::steam_1_0_145, 0x655b7c, "44 0f a3 ed"}};
constexpr FnAt AI_NEIGHBOUR_81[] = {{Build::steam_1_0_145, 0x655c2a, "44 8b 58 50"}};
constexpr FnAt AI_NEIGHBOUR_82[] = {{Build::steam_1_0_145, 0x655c2e, "45 85 db"}};
constexpr FnAt AI_NEIGHBOUR_83[] = {{Build::steam_1_0_145, 0x655c7c, "45 0f a3 e3"}};
constexpr FnAt AI_NEIGHBOUR_84[] = {{Build::steam_1_0_145, 0x655d3a, "85 ed"}};
constexpr FnAt AI_NEIGHBOUR_85[] = {{Build::steam_1_0_145, 0x655d5c, "44 0f a3 e5"}};
constexpr FnAt AI_NEIGHBOUR_86[] = {{Build::steam_1_0_145, 0x655ffd, "44 8b 48 50"}};
constexpr FnAt AI_NEIGHBOUR_87[] = {{Build::steam_1_0_145, 0x656001, "8b 68 58"}};
constexpr FnAt AI_NEIGHBOUR_88[] = {{Build::steam_1_0_145, 0x656021, "d3 e0"}};
constexpr FnAt AI_NEIGHBOUR_89[] = {{Build::steam_1_0_145, 0x656023, "89 e9"}};
constexpr FnAt AI_NEIGHBOUR_90[] = {{Build::steam_1_0_145, 0x656025, "21 c1"}};
constexpr FnAt AI_NEIGHBOUR_91[] = {{Build::steam_1_0_145, 0x656027, "44 21 c8"}};
constexpr FnAt AI_NEIGHBOUR_92[] = {{Build::steam_1_0_145, 0x65602a, "09 c8"}};
constexpr FnAt AI_NEIGHBOUR_93[] = {{Build::steam_1_0_145, 0x65612e, "41 83 7f 58 00"}};
constexpr FnAt AI_NEIGHBOUR_94[] = {{Build::steam_1_0_145, 0x65615c, "41 83 7f 50 00"}};
constexpr FnAt AI_NEIGHBOUR_95[] = {{Build::steam_1_0_145, 0x656182, "41 83 7f 58 00"}};
constexpr FnAt AI_NEIGHBOUR_96[] = {{Build::steam_1_0_145, 0x6561d3, "41 83 7f 50 00"}};
constexpr FnAt AI_NEIGHBOUR_97[] = {{Build::steam_1_0_145, 0x65754f, "45 8b 40 58"}};
constexpr FnAt AI_NEIGHBOUR_98[] = {{Build::steam_1_0_145, 0x65757c, "45 0f a3 d0"}};
constexpr FnAt AI_NEIGHBOUR_99[] = {{Build::steam_1_0_145, 0x6577c0, "45 8b 40 50"}};
constexpr FnAt AI_NEIGHBOUR_100[] = {{Build::steam_1_0_145, 0x6577f0, "45 0f a3 d0"}};
constexpr FnAt AI_NEIGHBOUR_101[] = {{Build::steam_1_0_145, 0x658148, "8b 40 58"}};
constexpr FnAt AI_NEIGHBOUR_102[] = {{Build::steam_1_0_145, 0x658167, "44 0f a3 d0"}};
constexpr FnAt AI_NEIGHBOUR_103[] = {{Build::steam_1_0_145, 0x658505, "d3 e2"}};
constexpr FnAt AI_NEIGHBOUR_104[] = {{Build::steam_1_0_145, 0x658523, "44 8b 41 50"}};
constexpr FnAt AI_NEIGHBOUR_105[] = {{Build::steam_1_0_145, 0x658527, "41 21 d0"}};
constexpr FnAt AI_NEIGHBOUR_106[] = {{Build::steam_1_0_145, 0x65852c, "23 51 58"}};
constexpr FnAt AI_NEIGHBOUR_107[] = {{Build::steam_1_0_145, 0x65f2e8, "d3 e2"}};
constexpr FnAt AI_NEIGHBOUR_108[] = {{Build::steam_1_0_145, 0x65f2f9, "45 8b 4e 50"}};
constexpr FnAt AI_NEIGHBOUR_109[] = {{Build::steam_1_0_145, 0x65f2fd, "45 0b 4e 58"}};
constexpr FnAt AI_NEIGHBOUR_110[] = {{Build::steam_1_0_145, 0x65f305, "41 85 d1"}};
constexpr FnAt AI_NEIGHBOUR_111[] = {{Build::steam_1_0_145, 0x6651cd, "d3 e2"}};
constexpr FnAt AI_NEIGHBOUR_112[] = {{Build::steam_1_0_145, 0x6651d5, "45 8b 42 50"}};
constexpr FnAt AI_NEIGHBOUR_113[] = {{Build::steam_1_0_145, 0x6651d9, "45 0b 42 58"}};
constexpr FnAt AI_NEIGHBOUR_114[] = {{Build::steam_1_0_145, 0x6651e3, "41 85 d0"}};
constexpr FnAt AI_NEIGHBOUR_115[] = {{Build::steam_1_0_145, 0x665673, "45 8b 56 50"}};
constexpr FnAt AI_NEIGHBOUR_116[] = {{Build::steam_1_0_145, 0x665677, "45 8b 5e 58"}};
constexpr FnAt AI_NEIGHBOUR_117[] = {{Build::steam_1_0_145, 0x6656ac, "d3 e5"}};
constexpr FnAt AI_NEIGHBOUR_118[] = {{Build::steam_1_0_145, 0x6656ae, "41 0f a3 ca"}};
constexpr FnAt AI_NEIGHBOUR_119[] = {{Build::steam_1_0_145, 0x6656b4, "41 83 7e 50 00"}};
constexpr FnAt AI_NEIGHBOUR_120[] = {{Build::steam_1_0_145, 0x6656e0, "44 85 dd"}};
constexpr FnAt AI_NEIGHBOUR_121[] = {{Build::steam_1_0_145, 0x6656e5, "41 83 7e 58 00"}};
constexpr FnAt AI_NEIGHBOUR_122[] = {{Build::steam_1_0_145, 0x665a4f, "8b 80 90 00 00 00"}};
constexpr FnAt AI_NEIGHBOUR_123[] = {{Build::steam_1_0_145, 0x665a5c, "0f a3 c8"}};
constexpr FnAt AI_NEIGHBOUR_124[] = {{Build::steam_1_0_145, 0x66600b, "d3 e0"}};
constexpr FnAt AI_NEIGHBOUR_125[] = {{Build::steam_1_0_145, 0x66601c, "41 8b 50 50"}};
constexpr FnAt AI_NEIGHBOUR_126[] = {{Build::steam_1_0_145, 0x666020, "41 0b 50 58"}};
constexpr FnAt AI_NEIGHBOUR_127[] = {{Build::steam_1_0_145, 0x666024, "85 c2"}};
constexpr FnAt AI_NEIGHBOUR_128[] = {{Build::steam_1_0_145, 0x66812a, "8b 6e 58"}};
constexpr FnAt AI_NEIGHBOUR_129[] = {{Build::steam_1_0_145, 0x668164, "0b 6e 50"}};
constexpr FnAt AI_NEIGHBOUR_130[] = {{Build::steam_1_0_145, 0x668181, "0f a3 cd"}};
constexpr FnAt AI_NEIGHBOUR_131[] = {{Build::steam_1_0_145, 0x6695a6, "d3 e6"}};
constexpr FnAt AI_NEIGHBOUR_132[] = {{Build::steam_1_0_145, 0x6695a8, "41 8b 7a 50"}};
constexpr FnAt AI_NEIGHBOUR_133[] = {{Build::steam_1_0_145, 0x6695ac, "21 f7"}};
constexpr FnAt AI_NEIGHBOUR_134[] = {{Build::steam_1_0_145, 0x6695ae, "41 23 72 58"}};
constexpr FnAt AI_NEIGHBOUR_135[] = {{Build::steam_1_0_145, 0x6695b2, "09 fe"}};
constexpr FnAt AI_NEIGHBOUR_136[] = {{Build::steam_1_0_145, 0x66a694, "d3 e5"}};
constexpr FnAt AI_NEIGHBOUR_137[] = {{Build::steam_1_0_145, 0x66a69b, "44 8b 6f 50"}};
constexpr FnAt AI_NEIGHBOUR_138[] = {{Build::steam_1_0_145, 0x66a69f, "41 21 ed"}};
constexpr FnAt AI_NEIGHBOUR_139[] = {{Build::steam_1_0_145, 0x66a6ae, "23 6f 58"}};
constexpr FnAt AI_NEIGHBOUR_140[] = {{Build::steam_1_0_145, 0x9bea5f, "8b 44 c5 50"}};
constexpr FnAt AI_NEIGHBOUR_141[] = {{Build::steam_1_0_145, 0x9bea70, "8b 45 50"}};
constexpr FnAt AI_NEIGHBOUR_142[] = {{Build::steam_1_0_145, 0x9bea73, "0b 45 58"}};
constexpr FnAt AI_NEIGHBOUR_143[] = {{Build::steam_1_0_145, 0x9bea9c, "85 c0"}};
constexpr FnAt AI_NEIGHBOUR_144[] = {{Build::steam_1_0_145, 0x6651cf, "41 0f a3 c8"}};

constexpr Accessor AI_NEIGHBOUR_SITES[] = {
    {.site = "Ai_Update_VehicleDriver+0x1c40", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_0}},
    {.site = "Ai_Update_VehicleDriver+0x1c44", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_1}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x7a", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_2}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x8a", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_3}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x116",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_4}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x118",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_5}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x215",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_6}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x21c",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_7}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x220",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_8}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x28a",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_9}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x292",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_10}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x294",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_11}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x298",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_12}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x2b8",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_13}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x2be",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_14}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x2c1",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_15}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x2c4",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_16}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x2c8",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_17}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x2e1",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_18}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x2fb",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_19}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x310",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_20}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x31d",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_21}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x320",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_22}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x322",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_23}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x956",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_24}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x994",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_25}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x998",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_26}},
    {.site = "Ai_BehaviourTestAlongside_Evaluate+0x9a7",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_27}},
    {.site = "Ai_BehaviourTestAlongsideRecursive_MarkReachable+0x47",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_28}},
    {.site = "Ai_BehaviourTestAlongsideRecursive_MarkReachable+0x4b",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_29}},
    {.site = "Ai_BehaviourTestAlongsideRecursive_MarkReachable+0xa0",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_30}},
    {.site = "Ai_BehaviourTestAlongsideRecursive_MarkReachable+0xa4",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_31}},
    {.site = "Ai_BehaviourTestAlongsideRecursive_MarkReachable+0x13e",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_32}},
    {.site = "Ai_BehaviourTestAlongsideRecursive_MarkReachable+0x145",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_33}},
    {.site = "Ai_BehaviourTestAlongsideRecursive_MarkReachable+0x160",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_34}},
    {.site = "Ai_BehaviourTestAlongsideRecursive_MarkReachable+0x164",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_35}},
    {.site = "Ai_BehaviourTestAlongsideRecursive_MarkReachable+0x168",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_36}},
    {.site = "Ai_BehaviourTestBlock_Evaluate+0x92e", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_37}},
    {.site = "Ai_BehaviourTestBlock_Evaluate+0x932", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_38}},
    {.site = "Ai_BehaviourTestBlock_Evaluate+0x985", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_39}},
    {.site = "Ai_BehaviourTestBlock_Evaluate+0x98c", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_40}},
    {.site = "Ai_BehaviourTestBlock_Evaluate+0xb54", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_41}},
    {.site = "Ai_BehaviourTestBlock_Evaluate+0xb57", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_42}},
    {.site = "Ai_BehaviourTestBlock_Evaluate+0xb6a", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_43}},
    {.site = "Ai_BehaviourTestCanBePassed_Evaluate+0x223",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_44}},
    {.site = "Ai_BehaviourTestCanBePassed_Evaluate+0x230",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_45}},
    {.site = "Ai_Drafting_Evaluate+0x117", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_46}},
    {.site = "Ai_Drafting_Evaluate+0x19f", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_47}},
    {.site = "Ai_Drafting_Evaluate+0x1a3", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_48}},
    {.site = "Ai_Drafting_Evaluate+0x1ab", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_49}},
    {.site = "Ai_BehaviourTestOvertake_Evaluate+0x258",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_50}},
    {.site = "Ai_BehaviourTestOvertake_Evaluate+0x1218",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_51}},
    {.site = "Ai_BehaviourTestOvertake_Evaluate+0x121c",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_52}},
    {.site = "Ai_BehaviourTestOvertake_Evaluate+0x1220",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_53}},
    {.site = "Ai_BehaviourTestOvertake_Evaluate+0x1964",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_54}},
    {.site = "Ai_BehaviourTestOvertake_Evaluate+0x1968",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_55}},
    {.site = "Ai_BehaviourTestOvertake_Evaluate+0x196c",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_56}},
    {.site = "Ai_BehaviourTestOvertake_Evaluate+0x1970",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_57}},
    {.site = "Ai_BehaviourTestOvertake_Evaluate+0x1979",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_58}},
    {.site = "Ai_BehaviourTestOvertake_Evaluate+0x197e",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_59}},
    {.site = "Ai_BehaviourTestOvertake_Evaluate+0x1987",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_60}},
    {.site = "Ai_BehaviourTestOvertake_Evaluate+0x198c",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_61}},
    {.site = "Ai_BehaviourTestPassableSpace_Evaluate+0x1f2",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_62}},
    {.site = "Ai_BehaviourTestPassableSpace_Evaluate+0x228",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_63}},
    {.site = "Ai_BehaviourTestPassableSpace_Evaluate+0x22b",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_64}},
    {.site = "Ai_BehaviourTestPassableSpace_Evaluate+0x2a9",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_65}},
    {.site = "Ai_BehaviourTestPassableSpace_Evaluate+0x2e8",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_66}},
    {.site = "Ai_BehaviourTestPassableSpace_Evaluate+0x2eb",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_67}},
    {.site = "Ai_BehaviourTestSafeToPullAcross_CheckChainRec+0x98",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_68}},
    {.site = "Ai_BehaviourTestSafeToPullAcross_CheckChainRec+0x9c",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_69}},
    {.site = "Ai_BehaviourTestSafeToPullAcross_CheckChainRec+0x149",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_70}},
    {.site = "Ai_BehaviourTestSafeToPullAcross_CheckChainRec+0x14c",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_71}},
    {.site = "Ai_BehaviourTestSafeToPullAcross_CheckChainRec+0x14f",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_72}},
    {.site = "Ai_BehaviourTestSafeToPullAcross_CheckChainRec+0x152",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_73}},
    {.site = "Ai_BehaviourTestSafeToPullAcross_CheckChainRec+0x155",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_74}},
    {.site = "Ai_Unk_140655890+0x17c", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_75}},
    {.site = "Ai_Unk_140655890+0x180", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_76}},
    {.site = "Ai_Unk_140655890+0x194", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_77}},
    {.site = "Ai_Unk_140655890+0x262", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_78}},
    {.site = "Ai_Unk_140655890+0x265", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_79}},
    {.site = "Ai_Unk_140655890+0x2ac", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_80}},
    {.site = "Ai_Unk_140655890+0x35a", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_81}},
    {.site = "Ai_Unk_140655890+0x35e", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_82}},
    {.site = "Ai_Unk_140655890+0x3ac", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_83}},
    {.site = "Ai_Unk_140655890+0x46a", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_84}},
    {.site = "Ai_Unk_140655890+0x48c", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_85}},
    {.site = "Ai_Unk_140655890+0x72d", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_86}},
    {.site = "Ai_Unk_140655890+0x731", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_87}},
    {.site = "Ai_Unk_140655890+0x751", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_88}},
    {.site = "Ai_Unk_140655890+0x753", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_89}},
    {.site = "Ai_Unk_140655890+0x755", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_90}},
    {.site = "Ai_Unk_140655890+0x757", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_91}},
    {.site = "Ai_Unk_140655890+0x75a", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_92}},
    {.site = "Ai_Unk_140655890+0x85e", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_93}},
    {.site = "Ai_Unk_140655890+0x88c", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_94}},
    {.site = "Ai_Unk_140655890+0x8b2", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_95}},
    {.site = "Ai_Unk_140655890+0x903", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_96}},
    {.site = "Ai_Unk_140656b00+0xa0f", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_97}},
    {.site = "Ai_Unk_140656b00+0xa3c", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_98}},
    {.site = "Ai_Unk_140656b00+0xc80", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_99}},
    {.site = "Ai_Unk_140656b00+0xcb0", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_100}},
    {.site = "Ai_Unk_140656b00+0x1608", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_101}},
    {.site = "Ai_Unk_140656b00+0x1627", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_102}},
    {.site = "Ai_Unk_140656b00+0x19c5", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_103}},
    {.site = "Ai_Unk_140656b00+0x19e3", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_104}},
    {.site = "Ai_Unk_140656b00+0x19e7", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_105}},
    {.site = "Ai_Unk_140656b00+0x19ec", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_106}},
    {.site = "Ai_Lateral_Contributor_14065f080+0x228",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_107}},
    {.site = "Ai_Lateral_Contributor_14065f080+0x239",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_108}},
    {.site = "Ai_Lateral_Contributor_14065f080+0x23d",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_109}},
    {.site = "Ai_Lateral_Contributor_14065f080+0x245",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_110}},
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0x11d", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_111}},
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0x125", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_112}},
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0x129", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_113}},
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0x133", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_114}},
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0x5c3", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_115}},
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0x5c7", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_116}},
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0x5fc", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_117}},
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0x5fe", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_118}},
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0x604", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_119}},
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0x630", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_120}},
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0x635", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_121}},
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0x99f", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_122}},
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0x9ac", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_123}},
    {.site = "Ai_Lateral_AddOpponentIntervals+0x14b", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_124}},
    {.site = "Ai_Lateral_AddOpponentIntervals+0x15c", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_125}},
    {.site = "Ai_Lateral_AddOpponentIntervals+0x160", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_126}},
    {.site = "Ai_Lateral_AddOpponentIntervals+0x164", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_127}},
    {.site = "Ai_Lateral_Contrib_Reason1C+0x1aa", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_128}},
    {.site = "Ai_Lateral_Contrib_Reason1C+0x1e4", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_129}},
    {.site = "Ai_Lateral_Contrib_Reason1C+0x201", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_130}},
    {.site = "Ai_SpeedLimit_Contrib_Reason11+0x136", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_131}},
    {.site = "Ai_SpeedLimit_Contrib_Reason11+0x138", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_132}},
    {.site = "Ai_SpeedLimit_Contrib_Reason11+0x13c", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_133}},
    {.site = "Ai_SpeedLimit_Contrib_Reason11+0x13e", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_134}},
    {.site = "Ai_SpeedLimit_Contrib_Reason11+0x142", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_135}},
    {.site = "Ai_Build_BehaviourSystem_CbSlot1_14066a4e0+0x174",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_136}},
    {.site = "Ai_Build_BehaviourSystem_CbSlot1_14066a4e0+0x17b",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_137}},
    {.site = "Ai_Build_BehaviourSystem_CbSlot1_14066a4e0+0x17f",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_138}},
    {.site = "Ai_Build_BehaviourSystem_CbSlot1_14066a4e0+0x18e",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_NEIGHBOUR_139}},
    {.site = "Ai_CannedEvents_Update+0x234f", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_140}},
    {.site = "Ai_CannedEvents_Update+0x2360", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_141}},
    {.site = "Ai_CannedEvents_Update+0x2363", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_142}},
    {.site = "Ai_CannedEvents_Update+0x238c", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_143}},
    {.site = "Ai_Lateral_AddNearbyCarProfiles+0x11f", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_NEIGHBOUR_144}},
};
