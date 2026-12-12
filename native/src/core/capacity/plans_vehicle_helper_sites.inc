// Generated from the Steam 1.0.145 scan of VehicleHelperSystem cache sites (the GT3 repo's lanes/sixty-helper.md):
// every ordinary [owner + id*8 + 0xa0] lookup and fill in a function that walks the helper's participants.

constexpr FnAt SITE_0[] = {{Build::steam_1_0_145, 0x2088ff, "49 8b 84 de a0 00 00 00"}};
constexpr FnAt SITE_1[] = {{Build::steam_1_0_145, 0x208954, "49 89 84 de a0 00 00 00"}};
constexpr FnAt SITE_2[] = {{Build::steam_1_0_145, 0x20af66, "4d 8b 9c c0 a0 00 00 00"}};
constexpr FnAt SITE_3[] = {{Build::steam_1_0_145, 0x20afc0, "4d 89 9c c0 a0 00 00 00"}};
constexpr FnAt SITE_4[] = {{Build::steam_1_0_145, 0x20b108, "4c 8b 84 ca a0 00 00 00"}};
constexpr FnAt SITE_5[] = {{Build::steam_1_0_145, 0x20b154, "4c 89 84 ca a0 00 00 00"}};
constexpr FnAt SITE_6[] = {{Build::steam_1_0_145, 0x39c70c, "4f 8b 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_7[] = {{Build::steam_1_0_145, 0x39c75e, "4f 89 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_8[] = {{Build::steam_1_0_145, 0x3bb6f3, "4d 8b 8c c8 a0 00 00 00"}};
constexpr FnAt SITE_9[] = {{Build::steam_1_0_145, 0x3bb740, "4d 89 8c c8 a0 00 00 00"}};
constexpr FnAt SITE_10[] = {{Build::steam_1_0_145, 0x3bb784, "4d 8b 8c c0 a0 00 00 00"}};
constexpr FnAt SITE_11[] = {{Build::steam_1_0_145, 0x3bb810, "4d 89 8c c0 a0 00 00 00"}};
constexpr FnAt SITE_12[] = {{Build::steam_1_0_145, 0x3d4bcc, "4c 8b 94 ca a0 00 00 00"}};
constexpr FnAt SITE_13[] = {{Build::steam_1_0_145, 0x3d4e8b, "4c 89 94 ca a0 00 00 00"}};
constexpr FnAt SITE_14[] = {{Build::steam_1_0_145, 0x3d89c7, "4c 8b 94 d1 a0 00 00 00"}};
constexpr FnAt SITE_15[] = {{Build::steam_1_0_145, 0x3d8b77, "4c 89 94 d1 a0 00 00 00"}};
constexpr FnAt SITE_16[] = {{Build::steam_1_0_145, 0x61a189, "4c 8b b4 c1 a0 00 00 00"}};
constexpr FnAt SITE_17[] = {{Build::steam_1_0_145, 0x61afe1, "4c 89 b4 c1 a0 00 00 00"}};
constexpr FnAt SITE_18[] = {{Build::steam_1_0_145, 0x61ba72, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_19[] = {{Build::steam_1_0_145, 0x61bdb0, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_20[] = {{Build::steam_1_0_145, 0x642f04, "49 8b 8c c0 a0 00 00 00"}};
constexpr FnAt SITE_21[] = {{Build::steam_1_0_145, 0x642f9e, "49 89 8c c0 a0 00 00 00"}};
constexpr FnAt SITE_22[] = {{Build::steam_1_0_145, 0x643dac, "4c 8b b4 c1 a0 00 00 00"}};
constexpr FnAt SITE_23[] = {{Build::steam_1_0_145, 0x643e2f, "48 8b ac ca a0 00 00 00"}};
constexpr FnAt SITE_24[] = {{Build::steam_1_0_145, 0x644512, "48 8b 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_25[] = {{Build::steam_1_0_145, 0x644560, "48 89 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_26[] = {{Build::steam_1_0_145, 0x644646, "4c 89 b4 c1 a0 00 00 00"}};
constexpr FnAt SITE_27[] = {{Build::steam_1_0_145, 0x644653, "48 89 ac ca a0 00 00 00"}};
constexpr FnAt SITE_28[] = {{Build::steam_1_0_145, 0x6565ab, "4c 8b a4 c1 a0 00 00 00"}};
constexpr FnAt SITE_29[] = {{Build::steam_1_0_145, 0x656896, "4c 89 a4 c1 a0 00 00 00"}};
constexpr FnAt SITE_30[] = {{Build::steam_1_0_145, 0x65a1a2, "4e 8b 9c ce a0 00 00 00"}};
constexpr FnAt SITE_31[] = {{Build::steam_1_0_145, 0x65a215, "4c 89 9c fe a0 00 00 00"}};
constexpr FnAt SITE_32[] = {{Build::steam_1_0_145, 0x6b3b98, "4e 8b 9c c1 a0 00 00 00"}};
constexpr FnAt SITE_33[] = {{Build::steam_1_0_145, 0x6b3c17, "4e 89 9c c1 a0 00 00 00"}};
constexpr FnAt SITE_34[] = {{Build::steam_1_0_145, 0x6c17f1, "4e 8b 9c c2 a0 00 00 00"}};
constexpr FnAt SITE_35[] = {{Build::steam_1_0_145, 0x6c1955, "4e 89 9c c2 a0 00 00 00"}};
constexpr FnAt SITE_36[] = {{Build::steam_1_0_145, 0x9aac1c, "4c 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_37[] = {{Build::steam_1_0_145, 0x9ab012, "4c 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_38[] = {{Build::steam_1_0_145, 0x9bcfd3, "4c 8b 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_39[] = {{Build::steam_1_0_145, 0x9bd2d3, "4c 89 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_40[] = {{Build::steam_1_0_145, 0x9bd961, "4c 8b 84 ca a0 00 00 00"}};
constexpr FnAt SITE_41[] = {{Build::steam_1_0_145, 0x9bd98a, "4d 8b 94 d0 a0 00 00 00"}};
constexpr FnAt SITE_42[] = {{Build::steam_1_0_145, 0x9bda20, "4c 89 8c ca a0 00 00 00"}};
constexpr FnAt SITE_43[] = {{Build::steam_1_0_145, 0x9bdb50, "4d 89 94 d0 a0 00 00 00"}};
constexpr FnAt SITE_44[] = {{Build::steam_1_0_145, 0x9e233b, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_45[] = {{Build::steam_1_0_145, 0x9e25df, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_46[] = {{Build::steam_1_0_145, 0xaa006c, "4c 8b 8c c8 a0 00 00 00"}};
constexpr FnAt SITE_47[] = {{Build::steam_1_0_145, 0xaa00e5, "4c 89 8c c8 a0 00 00 00"}};
constexpr FnAt SITE_48[] = {{Build::steam_1_0_145, 0xaa050b, "4c 8b 8c c8 a0 00 00 00"}};
constexpr FnAt SITE_49[] = {{Build::steam_1_0_145, 0xaa0575, "4c 89 8c c8 a0 00 00 00"}};
constexpr FnAt SITE_50[] = {{Build::steam_1_0_145, 0xb81d93, "48 8b 8c f8 a0 00 00 00"}};
constexpr FnAt SITE_51[] = {{Build::steam_1_0_145, 0xb81e4e, "48 89 8c f8 a0 00 00 00"}};
constexpr FnAt SITE_52[] = {{Build::steam_1_0_145, 0xe2905f, "49 8b 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_53[] = {{Build::steam_1_0_145, 0xe29170, "49 89 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_54[] = {{Build::steam_1_0_145, 0x1033a68, "4c 89 94 ca a0 00 00 00"}};
constexpr FnAt SITE_55[] = {{Build::steam_1_0_145, 0x1033abf, "4e 8b b4 f8 a0 00 00 00"}};
constexpr FnAt SITE_56[] = {{Build::steam_1_0_145, 0x1033bd5, "4e 89 b4 f8 a0 00 00 00"}};
constexpr FnAt SITE_57[] = {{Build::steam_1_0_145, 0x1033c95, "48 83 bc ca a0 00 00 00 00"}};
constexpr FnAt SITE_58[] = {{Build::steam_1_0_145, 0x1033df5, "4a 83 bc f9 a0 00 00 00 00"}};
constexpr FnAt SITE_59[] = {{Build::steam_1_0_145, 0x1034036, "4a 83 bc f9 a0 00 00 00 00"}};
constexpr FnAt SITE_60[] = {{Build::steam_1_0_145, 0x1034092, "4e 89 8c f9 a0 00 00 00"}};
constexpr FnAt SITE_61[] = {{Build::steam_1_0_145, 0x1034416, "4a 83 bc f9 a0 00 00 00 00"}};
constexpr FnAt SITE_62[] = {{Build::steam_1_0_145, 0x10344dd, "4a 83 bc f9 a0 00 00 00 00"}};
constexpr FnAt SITE_63[] = {{Build::steam_1_0_145, 0x1034878, "4e 89 8c f9 a0 00 00 00"}};
constexpr FnAt SITE_64[] = {{Build::steam_1_0_145, 0x1034951, "4e 8b 84 f8 a0 00 00 00"}};
constexpr FnAt SITE_65[] = {{Build::steam_1_0_145, 0x1034b7d, "4e 89 8c f9 a0 00 00 00"}};
constexpr FnAt SITE_66[] = {{Build::steam_1_0_145, 0x1034d5b, "4e 89 84 f8 a0 00 00 00"}};
constexpr FnAt SITE_67[] = {{Build::steam_1_0_145, 0x1035f9f, "4c 89 94 ca a0 00 00 00"}};
constexpr FnAt SITE_68[] = {{Build::steam_1_0_145, 0x1036059, "48 83 bc ca a0 00 00 00 00"}};
constexpr FnAt SITE_69[] = {{Build::steam_1_0_145, 0x1039c97, "4e 8b 84 f0 a0 00 00 00"}};
constexpr FnAt SITE_70[] = {{Build::steam_1_0_145, 0x1039fd9, "4e 89 84 f0 a0 00 00 00"}};
constexpr FnAt SITE_71[] = {{Build::steam_1_0_145, 0x103b6cf, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_72[] = {{Build::steam_1_0_145, 0x103b775, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_73[] = {{Build::steam_1_0_145, 0x115dd71, "4c 8b 94 ca a0 00 00 00"}};
constexpr FnAt SITE_74[] = {{Build::steam_1_0_145, 0x115e0f7, "4c 89 94 ca a0 00 00 00"}};
constexpr FnAt SITE_75[] = {{Build::steam_1_0_145, 0x115eb78, "4d 8b 9c d0 a0 00 00 00"}};
constexpr FnAt SITE_76[] = {{Build::steam_1_0_145, 0x115ec3b, "4d 89 9c d0 a0 00 00 00"}};
constexpr FnAt SITE_77[] = {{Build::steam_1_0_145, 0x1169d9a, "4c 8b 84 c2 a0 00 00 00"}};
constexpr FnAt SITE_78[] = {{Build::steam_1_0_145, 0x1169e05, "4c 89 84 c2 a0 00 00 00"}};
constexpr FnAt SITE_79[] = {{Build::steam_1_0_145, 0x116a36b, "4c 8b b4 c1 a0 00 00 00"}};
constexpr FnAt SITE_80[] = {{Build::steam_1_0_145, 0x116a509, "4c 89 b4 c1 a0 00 00 00"}};
constexpr FnAt SITE_81[] = {{Build::steam_1_0_145, 0x116f1a5, "4e 8b 94 df a0 00 00 00"}};
constexpr FnAt SITE_82[] = {{Build::steam_1_0_145, 0x116f416, "4e 89 94 df a0 00 00 00"}};
constexpr FnAt SITE_83[] = {{Build::steam_1_0_145, 0x117f269, "4c 8b 94 c2 a0 00 00 00"}};
constexpr FnAt SITE_84[] = {{Build::steam_1_0_145, 0x117f358, "4c 89 94 c2 a0 00 00 00"}};
constexpr FnAt SITE_85[] = {{Build::steam_1_0_145, 0x117f692, "4c 8b 94 c2 a0 00 00 00"}};
constexpr FnAt SITE_86[] = {{Build::steam_1_0_145, 0x117f705, "4c 89 94 c2 a0 00 00 00"}};
constexpr FnAt SITE_87[] = {{Build::steam_1_0_145, 0x117fbd6, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_88[] = {{Build::steam_1_0_145, 0x118006e, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_89[] = {{Build::steam_1_0_145, 0x1180d2a, "4c 8b 94 ca a0 00 00 00"}};
constexpr FnAt SITE_90[] = {{Build::steam_1_0_145, 0x1180db5, "4c 89 94 ca a0 00 00 00"}};
constexpr FnAt SITE_91[] = {{Build::steam_1_0_145, 0x11821ef, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_92[] = {{Build::steam_1_0_145, 0x1182275, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_93[] = {{Build::steam_1_0_145, 0x1182833, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_94[] = {{Build::steam_1_0_145, 0x11828c5, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_95[] = {{Build::steam_1_0_145, 0x1183175, "48 8b bc d0 a0 00 00 00"}};
constexpr FnAt SITE_96[] = {{Build::steam_1_0_145, 0x1183360, "4c 8b 94 ca a0 00 00 00"}};
constexpr FnAt SITE_97[] = {{Build::steam_1_0_145, 0x11834bd, "48 89 bc d0 a0 00 00 00"}};
constexpr FnAt SITE_98[] = {{Build::steam_1_0_145, 0x11835e0, "4c 89 94 ca a0 00 00 00"}};
constexpr FnAt SITE_99[] = {{Build::steam_1_0_145, 0x11844e0, "4d 8b 9c d0 a0 00 00 00"}};
constexpr FnAt SITE_100[] = {{Build::steam_1_0_145, 0x11845ce, "49 8b 84 d0 a0 00 00 00"}};
constexpr FnAt SITE_101[] = {{Build::steam_1_0_145, 0x1184826, "4d 89 9c d0 a0 00 00 00"}};
constexpr FnAt SITE_102[] = {{Build::steam_1_0_145, 0x1184833, "49 89 84 d0 a0 00 00 00"}};
constexpr FnAt SITE_103[] = {{Build::steam_1_0_145, 0x1184c07, "4c 8b 94 c2 a0 00 00 00"}};
constexpr FnAt SITE_104[] = {{Build::steam_1_0_145, 0x1184c94, "4c 89 94 c2 a0 00 00 00"}};
constexpr FnAt SITE_105[] = {{Build::steam_1_0_145, 0x1185050, "4d 8b 9c d0 a0 00 00 00"}};
constexpr FnAt SITE_106[] = {{Build::steam_1_0_145, 0x118513e, "49 8b 84 d0 a0 00 00 00"}};
constexpr FnAt SITE_107[] = {{Build::steam_1_0_145, 0x1185396, "4d 89 9c d0 a0 00 00 00"}};
constexpr FnAt SITE_108[] = {{Build::steam_1_0_145, 0x11853a3, "49 89 84 d0 a0 00 00 00"}};
constexpr FnAt SITE_109[] = {{Build::steam_1_0_145, 0x1185777, "4c 8b 94 c2 a0 00 00 00"}};
constexpr FnAt SITE_110[] = {{Build::steam_1_0_145, 0x1185804, "4c 89 94 c2 a0 00 00 00"}};
constexpr FnAt SITE_111[] = {{Build::steam_1_0_145, 0x1185bfa, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_112[] = {{Build::steam_1_0_145, 0x11862b2, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_113[] = {{Build::steam_1_0_145, 0x1186c9d, "4c 8b 94 ca a0 00 00 00"}};
constexpr FnAt SITE_114[] = {{Build::steam_1_0_145, 0x1186d15, "4c 89 94 ca a0 00 00 00"}};
constexpr FnAt SITE_115[] = {{Build::steam_1_0_145, 0x1186e7d, "4c 8b 94 ca a0 00 00 00"}};
constexpr FnAt SITE_116[] = {{Build::steam_1_0_145, 0x1186ef5, "4c 89 94 ca a0 00 00 00"}};
constexpr FnAt SITE_117[] = {{Build::steam_1_0_145, 0x118705d, "4c 8b 94 ca a0 00 00 00"}};
constexpr FnAt SITE_118[] = {{Build::steam_1_0_145, 0x11870d5, "4c 89 94 ca a0 00 00 00"}};
constexpr FnAt SITE_119[] = {{Build::steam_1_0_145, 0x11879d1, "4c 8b 94 ca a0 00 00 00"}};
constexpr FnAt SITE_120[] = {{Build::steam_1_0_145, 0x1187d42, "4c 89 94 ca a0 00 00 00"}};
constexpr FnAt SITE_121[] = {{Build::steam_1_0_145, 0x118934d, "4c 8b 8c ca a0 00 00 00"}};
constexpr FnAt SITE_122[] = {{Build::steam_1_0_145, 0x1189509, "4c 89 8c ca a0 00 00 00"}};
constexpr FnAt SITE_123[] = {{Build::steam_1_0_145, 0x118a96f, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_124[] = {{Build::steam_1_0_145, 0x118a9f5, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_125[] = {{Build::steam_1_0_145, 0x118afb3, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_126[] = {{Build::steam_1_0_145, 0x118b045, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_127[] = {{Build::steam_1_0_145, 0x118b8f5, "48 8b bc d0 a0 00 00 00"}};
constexpr FnAt SITE_128[] = {{Build::steam_1_0_145, 0x118baf0, "4c 8b 94 ca a0 00 00 00"}};
constexpr FnAt SITE_129[] = {{Build::steam_1_0_145, 0x118bc4d, "48 89 bc d0 a0 00 00 00"}};
constexpr FnAt SITE_130[] = {{Build::steam_1_0_145, 0x118bd7b, "4c 89 94 ca a0 00 00 00"}};
constexpr FnAt SITE_131[] = {{Build::steam_1_0_145, 0x118cd12, "4e 8b 9c c2 a0 00 00 00"}};
constexpr FnAt SITE_132[] = {{Build::steam_1_0_145, 0x118ce28, "4e 89 9c c2 a0 00 00 00"}};
constexpr FnAt SITE_133[] = {{Build::steam_1_0_145, 0x118d45c, "4c 8b 94 d0 a0 00 00 00"}};
constexpr FnAt SITE_134[] = {{Build::steam_1_0_145, 0x118d4c5, "4c 89 94 d0 a0 00 00 00"}};
constexpr FnAt SITE_135[] = {{Build::steam_1_0_145, 0x118d52c, "4c 8b 94 d0 a0 00 00 00"}};
constexpr FnAt SITE_136[] = {{Build::steam_1_0_145, 0x118d595, "4c 89 94 d0 a0 00 00 00"}};
constexpr FnAt SITE_137[] = {{Build::steam_1_0_145, 0x118dbc3, "4c 8b 94 d1 a0 00 00 00"}};
constexpr FnAt SITE_138[] = {{Build::steam_1_0_145, 0x118dcd9, "4c 89 94 d1 a0 00 00 00"}};
constexpr FnAt SITE_139[] = {{Build::steam_1_0_145, 0x118e30f, "4c 8b 94 d0 a0 00 00 00"}};
constexpr FnAt SITE_140[] = {{Build::steam_1_0_145, 0x118e375, "4c 89 94 d0 a0 00 00 00"}};
constexpr FnAt SITE_141[] = {{Build::steam_1_0_145, 0x118e3df, "4c 8b 94 d0 a0 00 00 00"}};
constexpr FnAt SITE_142[] = {{Build::steam_1_0_145, 0x118e445, "4c 89 94 d0 a0 00 00 00"}};
constexpr FnAt SITE_143[] = {{Build::steam_1_0_145, 0x118e9cf, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_144[] = {{Build::steam_1_0_145, 0x118ee4e, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_145[] = {{Build::steam_1_0_145, 0x118ee9c, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_146[] = {{Build::steam_1_0_145, 0x118ef9c, "4c 8b 84 c2 a0 00 00 00"}};
constexpr FnAt SITE_147[] = {{Build::steam_1_0_145, 0x118f213, "4c 89 84 c2 a0 00 00 00"}};
constexpr FnAt SITE_148[] = {{Build::steam_1_0_145, 0x118f22e, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_149[] = {{Build::steam_1_0_145, 0x118fe77, "4c 8b 84 c2 a0 00 00 00"}};
constexpr FnAt SITE_150[] = {{Build::steam_1_0_145, 0x119013a, "4c 89 84 c2 a0 00 00 00"}};
constexpr FnAt SITE_151[] = {{Build::steam_1_0_145, 0x1190187, "4c 8b 84 c2 a0 00 00 00"}};
constexpr FnAt SITE_152[] = {{Build::steam_1_0_145, 0x119044a, "4c 89 84 c2 a0 00 00 00"}};
constexpr FnAt SITE_153[] = {{Build::steam_1_0_145, 0x1195c69, "4c 8b 94 c2 a0 00 00 00"}};
constexpr FnAt SITE_154[] = {{Build::steam_1_0_145, 0x1195cd5, "4c 89 94 c2 a0 00 00 00"}};
constexpr FnAt SITE_155[] = {{Build::steam_1_0_145, 0x1198e9e, "48 8b 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_156[] = {{Build::steam_1_0_145, 0x119902e, "48 89 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_157[] = {{Build::steam_1_0_145, 0x119a6b8, "48 8b 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_158[] = {{Build::steam_1_0_145, 0x119a888, "48 89 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_159[] = {{Build::steam_1_0_145, 0x119b843, "48 8b 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_160[] = {{Build::steam_1_0_145, 0x119b861, "4c 8b 94 d0 a0 00 00 00"}};
constexpr FnAt SITE_161[] = {{Build::steam_1_0_145, 0x119b929, "48 89 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_162[] = {{Build::steam_1_0_145, 0x119b93e, "4c 89 94 d0 a0 00 00 00"}};
constexpr FnAt SITE_163[] = {{Build::steam_1_0_145, 0x119c216, "4b 8b b4 c1 a0 00 00 00"}};
constexpr FnAt SITE_164[] = {{Build::steam_1_0_145, 0x119c2a2, "4b 89 b4 c1 a0 00 00 00"}};
constexpr FnAt SITE_165[] = {{Build::steam_1_0_145, 0x11e9b07, "4e 8b 84 f0 a0 00 00 00"}};
constexpr FnAt SITE_166[] = {{Build::steam_1_0_145, 0x11e9d29, "4e 89 84 f0 a0 00 00 00"}};
constexpr FnAt SITE_167[] = {{Build::steam_1_0_145, 0x11ecc4b, "4c 8b 94 d1 a0 00 00 00"}};
constexpr FnAt SITE_168[] = {{Build::steam_1_0_145, 0x11ecd03, "4c 89 94 d1 a0 00 00 00"}};
constexpr FnAt SITE_169[] = {{Build::steam_1_0_145, 0x12fd515, "4c 8b 94 c2 a0 00 00 00"}};
constexpr FnAt SITE_170[] = {{Build::steam_1_0_145, 0x12fd5a0, "4c 89 94 c2 a0 00 00 00"}};
constexpr FnAt SITE_171[] = {{Build::steam_1_0_145, 0x12fe2b8, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_172[] = {{Build::steam_1_0_145, 0x12fe484, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_173[] = {{Build::steam_1_0_145, 0x130803b, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_174[] = {{Build::steam_1_0_145, 0x1308224, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_175[] = {{Build::steam_1_0_145, 0x13ac916, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_176[] = {{Build::steam_1_0_145, 0x13ac970, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_177[] = {{Build::steam_1_0_145, 0x13bcdb3, "4d 8b 84 c9 a0 00 00 00"}};
constexpr FnAt SITE_178[] = {{Build::steam_1_0_145, 0x13bcf5a, "4d 89 84 c9 a0 00 00 00"}};
constexpr FnAt SITE_179[] = {{Build::steam_1_0_145, 0x13bd094, "4c 8b 94 d1 a0 00 00 00"}};
constexpr FnAt SITE_180[] = {{Build::steam_1_0_145, 0x13bd135, "4c 89 94 d1 a0 00 00 00"}};
constexpr FnAt SITE_181[] = {{Build::steam_1_0_145, 0x13bff49, "48 8b 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_182[] = {{Build::steam_1_0_145, 0x13c020e, "48 89 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_183[] = {{Build::steam_1_0_145, 0x13c0c61, "4c 8b 8c f8 a0 00 00 00"}};
constexpr FnAt SITE_184[] = {{Build::steam_1_0_145, 0x13c0cc5, "4c 89 8c f8 a0 00 00 00"}};
constexpr FnAt SITE_185[] = {{Build::steam_1_0_145, 0x13c1c28, "48 8b 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_186[] = {{Build::steam_1_0_145, 0x13c1c54, "4c 8b 84 d0 a0 00 00 00"}};
constexpr FnAt SITE_187[] = {{Build::steam_1_0_145, 0x13c1cd9, "4c 89 84 d0 a0 00 00 00"}};
constexpr FnAt SITE_188[] = {{Build::steam_1_0_145, 0x13c1f0e, "48 89 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_189[] = {{Build::steam_1_0_145, 0x13f2fe3, "4e 8b 8c c0 a0 00 00 00"}};
constexpr FnAt SITE_190[] = {{Build::steam_1_0_145, 0x13f3096, "4e 89 9c c0 a0 00 00 00"}};
constexpr FnAt SITE_191[] = {{Build::steam_1_0_145, 0x13f30a9, "4e 8b 8c c0 a0 00 00 00"}};
constexpr FnAt SITE_192[] = {{Build::steam_1_0_145, 0x13f310a, "4e 89 8c c0 a0 00 00 00"}};
constexpr FnAt SITE_193[] = {{Build::steam_1_0_145, 0x14a2f35, "48 8b 8c f8 a0 00 00 00"}};
constexpr FnAt SITE_194[] = {{Build::steam_1_0_145, 0x14a3321, "48 89 8c f8 a0 00 00 00"}};
constexpr FnAt SITE_195[] = {{Build::steam_1_0_145, 0x14efdc0, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_196[] = {{Build::steam_1_0_145, 0x14f03b9, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_197[] = {{Build::steam_1_0_145, 0x152f2f6, "4f 8b b4 c1 a0 00 00 00"}};
constexpr FnAt SITE_198[] = {{Build::steam_1_0_145, 0x152f7ac, "4f 89 b4 c1 a0 00 00 00"}};
constexpr FnAt SITE_199[] = {{Build::steam_1_0_145, 0x158b189, "4d 8b 94 c9 a0 00 00 00"}};
constexpr FnAt SITE_200[] = {{Build::steam_1_0_145, 0x158b2ca, "4d 89 94 c9 a0 00 00 00"}};
constexpr FnAt SITE_201[] = {{Build::steam_1_0_145, 0x158b61a, "4e 8b bc c2 a0 00 00 00"}};
constexpr FnAt SITE_202[] = {{Build::steam_1_0_145, 0x158b858, "4e 89 bc c2 a0 00 00 00"}};
constexpr FnAt SITE_203[] = {{Build::steam_1_0_145, 0x176613e, "48 8b 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_204[] = {{Build::steam_1_0_145, 0x176631b, "48 89 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_205[] = {{Build::steam_1_0_145, 0x176d88b, "49 8b 84 cf a0 00 00 00"}};
constexpr FnAt SITE_206[] = {{Build::steam_1_0_145, 0x176d963, "49 8b 8c c7 a0 00 00 00"}};
constexpr FnAt SITE_207[] = {{Build::steam_1_0_145, 0x176dd82, "49 89 84 cf a0 00 00 00"}};
constexpr FnAt SITE_208[] = {{Build::steam_1_0_145, 0x176dd8f, "49 89 8c c7 a0 00 00 00"}};
constexpr FnAt SITE_209[] = {{Build::steam_1_0_145, 0x17fd671, "48 8b 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_210[] = {{Build::steam_1_0_145, 0x17fd819, "48 89 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_211[] = {{Build::steam_1_0_145, 0x18d2766, "4c 8b 84 d8 a0 00 00 00"}};
constexpr FnAt SITE_212[] = {{Build::steam_1_0_145, 0x18d3085, "4c 89 84 d8 a0 00 00 00"}};
constexpr FnAt SITE_213[] = {{Build::steam_1_0_145, 0x2439c7a, "49 8b bc c2 a0 00 00 00"}};
constexpr FnAt SITE_214[] = {{Build::steam_1_0_145, 0x2439d53, "49 89 bc c2 a0 00 00 00"}};
constexpr FnAt SITE_215[] = {{Build::steam_1_0_145, 0x243efba, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_216[] = {{Build::steam_1_0_145, 0x243f17c, "4b 8b b4 c1 a0 00 00 00"}};
constexpr FnAt SITE_217[] = {{Build::steam_1_0_145, 0x243f235, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_218[] = {{Build::steam_1_0_145, 0x243f4f6, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_219[] = {{Build::steam_1_0_145, 0x24401ea, "4b 89 b4 c1 a0 00 00 00"}};
constexpr FnAt SITE_220[] = {{Build::steam_1_0_145, 0x24401f7, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_221[] = {{Build::steam_1_0_145, 0x2519885, "4f 8b bc d1 a0 00 00 00"}};
constexpr FnAt SITE_222[] = {{Build::steam_1_0_145, 0x2519a90, "4f 89 bc d1 a0 00 00 00"}};
constexpr FnAt SITE_223[] = {{Build::steam_1_0_145, 0x2526694, "4b 8b b4 c8 a0 00 00 00"}};
constexpr FnAt SITE_224[] = {{Build::steam_1_0_145, 0x252676b, "4b 89 b4 c8 a0 00 00 00"}};
constexpr FnAt SITE_225[] = {{Build::steam_1_0_145, 0x25268f1, "4d 8b 9c c0 a0 00 00 00"}};
constexpr FnAt SITE_226[] = {{Build::steam_1_0_145, 0x2526962, "4d 89 9c c0 a0 00 00 00"}};
constexpr FnAt SITE_227[] = {{Build::steam_1_0_145, 0x29c2cf4, "4f 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_228[] = {{Build::steam_1_0_145, 0x29c2e47, "4f 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_229[] = {{Build::steam_1_0_145, 0x29c3b0d, "4c 8b 84 ca a0 00 00 00"}};
constexpr FnAt SITE_230[] = {{Build::steam_1_0_145, 0x29c3dc3, "4c 89 84 ca a0 00 00 00"}};
constexpr FnAt SITE_231[] = {{Build::steam_1_0_145, 0x29c46c2, "4f 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_232[] = {{Build::steam_1_0_145, 0x29c4908, "4f 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_233[] = {{Build::steam_1_0_145, 0x29c70d1, "4c 8b 94 c2 a0 00 00 00"}};
constexpr FnAt SITE_234[] = {{Build::steam_1_0_145, 0x29c7165, "4c 89 94 c2 a0 00 00 00"}};
constexpr FnAt SITE_235[] = {{Build::steam_1_0_145, 0x29ce412, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_236[] = {{Build::steam_1_0_145, 0x29ce5ce, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_237[] = {{Build::steam_1_0_145, 0x2a5595b, "4e 8b 94 f2 a0 00 00 00"}};
constexpr FnAt SITE_238[] = {{Build::steam_1_0_145, 0x2a55af9, "4e 89 94 f2 a0 00 00 00"}};
constexpr FnAt SITE_239[] = {{Build::steam_1_0_145, 0x2a55d12, "4e 8b 84 f0 a0 00 00 00"}};
constexpr FnAt SITE_240[] = {{Build::steam_1_0_145, 0x2a55da9, "4e 89 84 f0 a0 00 00 00"}};
constexpr FnAt SITE_241[] = {{Build::steam_1_0_145, 0x2a56f21, "4c 8b 94 d1 a0 00 00 00"}};
constexpr FnAt SITE_242[] = {{Build::steam_1_0_145, 0x2a56fc9, "4c 89 94 d1 a0 00 00 00"}};
constexpr FnAt SITE_243[] = {{Build::steam_1_0_145, 0x2a5702f, "48 8b 8c c8 a0 00 00 00"}};
constexpr FnAt SITE_244[] = {{Build::steam_1_0_145, 0x2a5712e, "4c 89 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_245[] = {{Build::steam_1_0_145, 0x2a57d0d, "4c 8b 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_246[] = {{Build::steam_1_0_145, 0x2a57e70, "4c 89 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_247[] = {{Build::steam_1_0_145, 0x2a583bf, "4c 8b 8c c8 a0 00 00 00"}};
constexpr FnAt SITE_248[] = {{Build::steam_1_0_145, 0x2a58569, "4c 89 8c c8 a0 00 00 00"}};
constexpr FnAt SITE_249[] = {{Build::steam_1_0_145, 0x2bb6414, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_250[] = {{Build::steam_1_0_145, 0x2bb6664, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_251[] = {{Build::steam_1_0_145, 0x2bb723c, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_252[] = {{Build::steam_1_0_145, 0x2bb7545, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_253[] = {{Build::steam_1_0_145, 0x2bec0b1, "4a 8b 84 c1 a0 00 00 00"}};
constexpr FnAt SITE_254[] = {{Build::steam_1_0_145, 0x2bec2cb, "4a 89 84 c1 a0 00 00 00"}};
constexpr FnAt SITE_255[] = {{Build::steam_1_0_145, 0x2c1b98b, "4e 8b 9c c2 a0 00 00 00"}};
constexpr FnAt SITE_256[] = {{Build::steam_1_0_145, 0x2c1b9ce, "4c 8b 94 c2 a0 00 00 00"}};
constexpr FnAt SITE_257[] = {{Build::steam_1_0_145, 0x2c1ba20, "4c 89 94 c2 a0 00 00 00"}};
constexpr FnAt SITE_258[] = {{Build::steam_1_0_145, 0x2c1d9d5, "4e 89 9c c2 a0 00 00 00"}};
constexpr FnAt SITE_259[] = {{Build::steam_1_0_145, 0x2c532d4, "4f 8b 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_260[] = {{Build::steam_1_0_145, 0x2c53320, "4f 89 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_261[] = {{Build::steam_1_0_145, 0x2c54aae, "48 8b 8c f8 a0 00 00 00"}};
constexpr FnAt SITE_262[] = {{Build::steam_1_0_145, 0x2c54b04, "48 89 8c f8 a0 00 00 00"}};
constexpr FnAt SITE_263[] = {{Build::steam_1_0_145, 0x2cf9533, "4f 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_264[] = {{Build::steam_1_0_145, 0x2cf95e3, "4f 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_265[] = {{Build::steam_1_0_145, 0x2cfff70, "4a 8b 9c e8 a0 00 00 00"}};
constexpr FnAt SITE_266[] = {{Build::steam_1_0_145, 0x2d0075f, "4a 89 9c e8 a0 00 00 00"}};
constexpr FnAt SITE_267[] = {{Build::steam_1_0_145, 0x2d06c4c, "4c 8b 84 ca a0 00 00 00"}};
constexpr FnAt SITE_268[] = {{Build::steam_1_0_145, 0x2d06d05, "4c 89 84 ca a0 00 00 00"}};
constexpr FnAt SITE_269[] = {{Build::steam_1_0_145, 0x2d148cf, "48 8b 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_270[] = {{Build::steam_1_0_145, 0x2d1495a, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_271[] = {{Build::steam_1_0_145, 0x2d149fd, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_272[] = {{Build::steam_1_0_145, 0x2d14a93, "48 89 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_273[] = {{Build::steam_1_0_145, 0x2d14d7f, "48 8b 9c f8 a0 00 00 00"}};
constexpr FnAt SITE_274[] = {{Build::steam_1_0_145, 0x2d14eea, "48 89 9c f8 a0 00 00 00"}};
constexpr FnAt SITE_275[] = {{Build::steam_1_0_145, 0x2d1b963, "4c 8b 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_276[] = {{Build::steam_1_0_145, 0x2d1ba15, "4c 89 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_277[] = {{Build::steam_1_0_145, 0x2d1d6ff, "4c 8b 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_278[] = {{Build::steam_1_0_145, 0x2d1d822, "4c 89 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_279[] = {{Build::steam_1_0_145, 0x2d1db8f, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_280[] = {{Build::steam_1_0_145, 0x2d1dbf8, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_281[] = {{Build::steam_1_0_145, 0x2d23fcf, "48 8b 84 ca a0 00 00 00"}};
constexpr FnAt SITE_282[] = {{Build::steam_1_0_145, 0x2d24020, "48 89 84 ca a0 00 00 00"}};
constexpr FnAt SITE_283[] = {{Build::steam_1_0_145, 0x2d278ac, "4c 8b 84 d0 a0 00 00 00"}};
constexpr FnAt SITE_284[] = {{Build::steam_1_0_145, 0x2d27a90, "4c 89 84 d0 a0 00 00 00"}};
constexpr FnAt SITE_285[] = {{Build::steam_1_0_145, 0x2d32642, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_286[] = {{Build::steam_1_0_145, 0x2d32690, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_287[] = {{Build::steam_1_0_145, 0x2d33cce, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_288[] = {{Build::steam_1_0_145, 0x2d33d14, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_289[] = {{Build::steam_1_0_145, 0x2d36be6, "4e 8b 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_290[] = {{Build::steam_1_0_145, 0x2d36c30, "4e 89 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_291[] = {{Build::steam_1_0_145, 0x2d40c65, "4a 8b bc f8 a0 00 00 00"}};
constexpr FnAt SITE_292[] = {{Build::steam_1_0_145, 0x2d40d59, "4a 89 bc f8 a0 00 00 00"}};
constexpr FnAt SITE_293[] = {{Build::steam_1_0_145, 0x2d5fb3b, "4c 8b 94 d1 a0 00 00 00"}};
constexpr FnAt SITE_294[] = {{Build::steam_1_0_145, 0x2d5fe73, "4c 89 94 d1 a0 00 00 00"}};
constexpr FnAt SITE_295[] = {{Build::steam_1_0_145, 0x2d64865, "48 8b 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_296[] = {{Build::steam_1_0_145, 0x2d648b0, "48 89 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_297[] = {{Build::steam_1_0_145, 0x2e651d8, "4e 8b 84 e8 a0 00 00 00"}};
constexpr FnAt SITE_298[] = {{Build::steam_1_0_145, 0x2e65229, "4a 8b 84 e9 a0 00 00 00"}};
constexpr FnAt SITE_299[] = {{Build::steam_1_0_145, 0x2e653a8, "4e 89 84 e8 a0 00 00 00"}};
constexpr FnAt SITE_300[] = {{Build::steam_1_0_145, 0x2e656f4, "4a 89 84 e9 a0 00 00 00"}};
constexpr FnAt SITE_301[] = {{Build::steam_1_0_145, 0x2ea517f, "4c 8b 94 ca a0 00 00 00"}};
constexpr FnAt SITE_302[] = {{Build::steam_1_0_145, 0x2ea5389, "4c 89 94 ca a0 00 00 00"}};
constexpr FnAt SITE_303[] = {{Build::steam_1_0_145, 0x2f03ad6, "4b 8b 84 e0 a0 00 00 00"}};
constexpr FnAt SITE_304[] = {{Build::steam_1_0_145, 0x2f03e7d, "4b 89 84 e0 a0 00 00 00"}};
constexpr FnAt SITE_305[] = {{Build::steam_1_0_145, 0x2f046ec, "48 8b 94 d9 a0 00 00 00"}};
constexpr FnAt SITE_306[] = {{Build::steam_1_0_145, 0x2f04760, "48 89 94 d9 a0 00 00 00"}};
constexpr FnAt SITE_307[] = {{Build::steam_1_0_145, 0x2f05920, "4c 8b a4 f0 a0 00 00 00"}};
constexpr FnAt SITE_308[] = {{Build::steam_1_0_145, 0x2f05dc5, "4c 89 a4 f0 a0 00 00 00"}};
constexpr FnAt SITE_309[] = {{Build::steam_1_0_145, 0x2f24f7d, "4c 8b 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_310[] = {{Build::steam_1_0_145, 0x2f24fee, "4c 89 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_311[] = {{Build::steam_1_0_145, 0x2f25e31, "4a 8b bc c8 a0 00 00 00"}};
constexpr FnAt SITE_312[] = {{Build::steam_1_0_145, 0x2f25e9a, "4a 89 bc c8 a0 00 00 00"}};
constexpr FnAt SITE_313[] = {{Build::steam_1_0_145, 0x2f2b1da, "4c 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_314[] = {{Build::steam_1_0_145, 0x2f2b285, "4c 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_315[] = {{Build::steam_1_0_145, 0x2f2b48f, "48 8b 84 f9 a0 00 00 00"}};
constexpr FnAt SITE_316[] = {{Build::steam_1_0_145, 0x2f2b579, "48 89 84 f9 a0 00 00 00"}};
constexpr FnAt SITE_317[] = {{Build::steam_1_0_145, 0x2f2b8ae, "4e 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_318[] = {{Build::steam_1_0_145, 0x2f2b985, "4e 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_319[] = {{Build::steam_1_0_145, 0x2f2bada, "48 8b 94 cf a0 00 00 00"}};
constexpr FnAt SITE_320[] = {{Build::steam_1_0_145, 0x2f2bb75, "48 89 94 cf a0 00 00 00"}};
constexpr FnAt SITE_321[] = {{Build::steam_1_0_145, 0x2f2bbf1, "4e 8b 8c c0 a0 00 00 00"}};
constexpr FnAt SITE_322[] = {{Build::steam_1_0_145, 0x2f2bc40, "4e 89 8c c0 a0 00 00 00"}};
constexpr FnAt SITE_323[] = {{Build::steam_1_0_145, 0x2f2bd21, "4a 8b b4 d9 a0 00 00 00"}};
constexpr FnAt SITE_324[] = {{Build::steam_1_0_145, 0x2f2bd88, "4a 89 b4 d9 a0 00 00 00"}};
constexpr FnAt SITE_325[] = {{Build::steam_1_0_145, 0x2f446d0, "4e 89 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_326[] = {{Build::steam_1_0_145, 0x2f4471d, "4e 8b 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_327[] = {{Build::steam_1_0_145, 0x2f481b0, "4e 89 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_328[] = {{Build::steam_1_0_145, 0x2f481fd, "4e 8b 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_329[] = {{Build::steam_1_0_145, 0x2f55630, "4d 8b 94 f3 a0 00 00 00"}};
constexpr FnAt SITE_330[] = {{Build::steam_1_0_145, 0x2f557b4, "4d 89 94 f3 a0 00 00 00"}};
constexpr FnAt SITE_331[] = {{Build::steam_1_0_145, 0x2f55ad8, "4c 8b 9c fe a0 00 00 00"}};
constexpr FnAt SITE_332[] = {{Build::steam_1_0_145, 0x2f55b79, "4c 89 9c fe a0 00 00 00"}};
constexpr FnAt SITE_333[] = {{Build::steam_1_0_145, 0x2f56a7e, "4c 8b bc e8 a0 00 00 00"}};
constexpr FnAt SITE_334[] = {{Build::steam_1_0_145, 0x2f56c19, "4c 89 bc e8 a0 00 00 00"}};
constexpr FnAt SITE_335[] = {{Build::steam_1_0_145, 0x2f56cdd, "48 8b 84 ca a0 00 00 00"}};
constexpr FnAt SITE_336[] = {{Build::steam_1_0_145, 0x2f56ee9, "48 89 84 ca a0 00 00 00"}};
constexpr FnAt SITE_337[] = {{Build::steam_1_0_145, 0x2f5763c, "4a 8b 9c c8 a0 00 00 00"}};
constexpr FnAt SITE_338[] = {{Build::steam_1_0_145, 0x2f57663, "4c 8b b4 d0 a0 00 00 00"}};
constexpr FnAt SITE_339[] = {{Build::steam_1_0_145, 0x2f579c3, "4a 89 9c c8 a0 00 00 00"}};
constexpr FnAt SITE_340[] = {{Build::steam_1_0_145, 0x2f579d8, "4c 89 b4 d0 a0 00 00 00"}};
constexpr FnAt SITE_341[] = {{Build::steam_1_0_145, 0x2f58f19, "4b 8b 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_342[] = {{Build::steam_1_0_145, 0x2f59094, "4b 89 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_343[] = {{Build::steam_1_0_145, 0x2f59444, "49 8b b4 d1 a0 00 00 00"}};
constexpr FnAt SITE_344[] = {{Build::steam_1_0_145, 0x2f594d1, "4d 8b 94 d1 a0 00 00 00"}};
constexpr FnAt SITE_345[] = {{Build::steam_1_0_145, 0x2f59562, "49 89 b4 d1 a0 00 00 00"}};
constexpr FnAt SITE_346[] = {{Build::steam_1_0_145, 0x2f59579, "4d 89 94 d1 a0 00 00 00"}};
constexpr FnAt SITE_347[] = {{Build::steam_1_0_145, 0x2f59daf, "4e 8b 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_348[] = {{Build::steam_1_0_145, 0x2f59e35, "4e 89 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_349[] = {{Build::steam_1_0_145, 0x2f5a100, "4d 8b 94 f3 a0 00 00 00"}};
constexpr FnAt SITE_350[] = {{Build::steam_1_0_145, 0x2f5a284, "4d 89 94 f3 a0 00 00 00"}};
constexpr FnAt SITE_351[] = {{Build::steam_1_0_145, 0x2f5a7ff, "4c 8b 9c f7 a0 00 00 00"}};
constexpr FnAt SITE_352[] = {{Build::steam_1_0_145, 0x2f5a8e5, "4c 89 9c f7 a0 00 00 00"}};
constexpr FnAt SITE_353[] = {{Build::steam_1_0_145, 0x2f5b094, "4f 89 9c ca a0 00 00 00"}};
constexpr FnAt SITE_354[] = {{Build::steam_1_0_145, 0x2f5b110, "4f 8b 9c ca a0 00 00 00"}};
constexpr FnAt SITE_355[] = {{Build::steam_1_0_145, 0x2f5b205, "4b 8b 8c ca a0 00 00 00"}};
constexpr FnAt SITE_356[] = {{Build::steam_1_0_145, 0x2f5b2f8, "4e 8b 94 c9 a0 00 00 00"}};
constexpr FnAt SITE_357[] = {{Build::steam_1_0_145, 0x2f5b398, "4b 89 8c ca a0 00 00 00"}};
constexpr FnAt SITE_358[] = {{Build::steam_1_0_145, 0x2f5b567, "4e 89 94 c9 a0 00 00 00"}};
constexpr FnAt SITE_359[] = {{Build::steam_1_0_145, 0x2f5bc06, "49 83 bc c0 a0 00 00 00 00"}};
constexpr FnAt SITE_360[] = {{Build::steam_1_0_145, 0x2f5bc72, "4d 89 9c c0 a0 00 00 00"}};
constexpr FnAt SITE_361[] = {{Build::steam_1_0_145, 0x2f5c5cb, "48 8b 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_362[] = {{Build::steam_1_0_145, 0x2f5c739, "48 89 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_363[] = {{Build::steam_1_0_145, 0x2f5e959, "48 8b 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_364[] = {{Build::steam_1_0_145, 0x2f5ea6b, "48 8b 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_365[] = {{Build::steam_1_0_145, 0x2f5ec15, "48 89 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_366[] = {{Build::steam_1_0_145, 0x2f5ec2c, "48 89 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_367[] = {{Build::steam_1_0_145, 0x2f5ee42, "4f 8b 9c d1 a0 00 00 00"}};
constexpr FnAt SITE_368[] = {{Build::steam_1_0_145, 0x2f5ef08, "4f 89 9c d1 a0 00 00 00"}};
constexpr FnAt SITE_369[] = {{Build::steam_1_0_145, 0x2f5f0e0, "4c 8b 94 f8 a0 00 00 00"}};
constexpr FnAt SITE_370[] = {{Build::steam_1_0_145, 0x2f5f5e6, "4c 89 94 f8 a0 00 00 00"}};
constexpr FnAt SITE_371[] = {{Build::steam_1_0_145, 0x2f5fe57, "4c 8b bc f7 a0 00 00 00"}};
constexpr FnAt SITE_372[] = {{Build::steam_1_0_145, 0x2f5ff24, "4c 89 bc f7 a0 00 00 00"}};
constexpr FnAt SITE_373[] = {{Build::steam_1_0_145, 0x2f60329, "4c 8b 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_374[] = {{Build::steam_1_0_145, 0x2f603d5, "4c 89 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_375[] = {{Build::steam_1_0_145, 0x2f60b68, "4c 8b 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_376[] = {{Build::steam_1_0_145, 0x2f60c35, "4c 89 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_377[] = {{Build::steam_1_0_145, 0x2f61274, "4c 8b ac c1 a0 00 00 00"}};
constexpr FnAt SITE_378[] = {{Build::steam_1_0_145, 0x2f61369, "4c 89 ac c1 a0 00 00 00"}};
constexpr FnAt SITE_379[] = {{Build::steam_1_0_145, 0x2f614bd, "4c 8b 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_380[] = {{Build::steam_1_0_145, 0x2f61535, "4c 89 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_381[] = {{Build::steam_1_0_145, 0x2f61822, "4d 8b 94 f3 a0 00 00 00"}};
constexpr FnAt SITE_382[] = {{Build::steam_1_0_145, 0x2f61a09, "4d 89 94 f3 a0 00 00 00"}};
constexpr FnAt SITE_383[] = {{Build::steam_1_0_145, 0x2f61da2, "4d 8b 94 f3 a0 00 00 00"}};
constexpr FnAt SITE_384[] = {{Build::steam_1_0_145, 0x2f61ec9, "4d 89 94 f3 a0 00 00 00"}};
constexpr FnAt SITE_385[] = {{Build::steam_1_0_145, 0x2f623e6, "48 8b ac c8 a0 00 00 00"}};
constexpr FnAt SITE_386[] = {{Build::steam_1_0_145, 0x2f62465, "48 89 ac c8 a0 00 00 00"}};
constexpr FnAt SITE_387[] = {{Build::steam_1_0_145, 0x2f6277b, "4c 8b 9c fe a0 00 00 00"}};
constexpr FnAt SITE_388[] = {{Build::steam_1_0_145, 0x2f62835, "4c 89 9c fe a0 00 00 00"}};
constexpr FnAt SITE_389[] = {{Build::steam_1_0_145, 0x2f8020d, "4a 83 bc f9 a0 00 00 00 00"}};
constexpr FnAt SITE_390[] = {{Build::steam_1_0_145, 0x2f802e2, "4e 89 84 f9 a0 00 00 00"}};
constexpr FnAt SITE_391[] = {{Build::steam_1_0_145, 0x2fdd2b9, "4c 8b 84 ca a0 00 00 00"}};
constexpr FnAt SITE_392[] = {{Build::steam_1_0_145, 0x2fdd4a3, "4e 8b 84 f0 a0 00 00 00"}};
constexpr FnAt SITE_393[] = {{Build::steam_1_0_145, 0x2fdd66d, "4e 89 84 f0 a0 00 00 00"}};
constexpr FnAt SITE_394[] = {{Build::steam_1_0_145, 0x2fde266, "48 8b 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_395[] = {{Build::steam_1_0_145, 0x2fde309, "48 89 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_396[] = {{Build::steam_1_0_145, 0x2fdea03, "4c 89 84 ca a0 00 00 00"}};
constexpr FnAt SITE_397[] = {{Build::steam_1_0_145, 0x324bf25, "4c 8b 84 f8 a0 00 00 00"}};
constexpr FnAt SITE_398[] = {{Build::steam_1_0_145, 0x324c0e0, "48 89 ac f8 a0 00 00 00"}};
constexpr FnAt SITE_399[] = {{Build::steam_1_0_145, 0x32624a9, "48 83 bc d8 a0 00 00 00 00"}};
constexpr FnAt SITE_400[] = {{Build::steam_1_0_145, 0x326251c, "4c 89 84 d8 a0 00 00 00"}};
constexpr FnAt SITE_401[] = {{Build::steam_1_0_145, 0x337afd5, "4c 8b 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_402[] = {{Build::steam_1_0_145, 0x337b069, "4c 89 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_403[] = {{Build::steam_1_0_145, 0x337b190, "4c 8b 8c c8 a0 00 00 00"}};
constexpr FnAt SITE_404[] = {{Build::steam_1_0_145, 0x337b2ad, "4c 89 8c c8 a0 00 00 00"}};
constexpr FnAt SITE_405[] = {{Build::steam_1_0_145, 0x34baea0, "48 83 bc c8 a0 00 00 00 00"}};
constexpr FnAt SITE_406[] = {{Build::steam_1_0_145, 0x34bb81e, "48 83 bc c8 a0 00 00 00 00"}};
constexpr FnAt SITE_407[] = {{Build::steam_1_0_145, 0x34bc103, "48 83 bc c8 a0 00 00 00 00"}};
constexpr FnAt SITE_408[] = {{Build::steam_1_0_145, 0x34bcac5, "4c 8b 94 ca a0 00 00 00"}};
constexpr FnAt SITE_409[] = {{Build::steam_1_0_145, 0x34bd1bf, "48 83 bc c8 a0 00 00 00 00"}};
constexpr FnAt SITE_410[] = {{Build::steam_1_0_145, 0x34bd326, "48 83 bc c8 a0 00 00 00 00"}};
constexpr FnAt SITE_411[] = {{Build::steam_1_0_145, 0x34bd385, "4c 89 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_412[] = {{Build::steam_1_0_145, 0x34bd66b, "4c 89 94 ca a0 00 00 00"}};
constexpr FnAt SITE_413[] = {{Build::steam_1_0_145, 0x34bd9e1, "48 83 bc c8 a0 00 00 00 00"}};
constexpr FnAt SITE_414[] = {{Build::steam_1_0_145, 0x34bda4a, "4c 89 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_415[] = {{Build::steam_1_0_145, 0x34bdabf, "48 83 bc c8 a0 00 00 00 00"}};
constexpr FnAt SITE_416[] = {{Build::steam_1_0_145, 0x34bddb7, "48 83 bc c8 a0 00 00 00 00"}};
constexpr FnAt SITE_417[] = {{Build::steam_1_0_145, 0x34bded4, "4c 89 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_418[] = {{Build::steam_1_0_145, 0x34bdf33, "4c 89 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_419[] = {{Build::steam_1_0_145, 0x34bdfdb, "4c 89 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_420[] = {{Build::steam_1_0_145, 0x34bdfed, "4c 89 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_421[] = {{Build::steam_1_0_145, 0x34bdfff, "4c 89 84 c8 a0 00 00 00"}};
constexpr FnAt SITE_422[] = {{Build::steam_1_0_145, 0x34befa4, "4c 8b ac f8 a0 00 00 00"}};
constexpr FnAt SITE_423[] = {{Build::steam_1_0_145, 0x34bf282, "4c 89 ac f8 a0 00 00 00"}};
constexpr FnAt SITE_424[] = {{Build::steam_1_0_145, 0x34bf8dc, "4c 8b 84 c1 a0 00 00 00"}};
constexpr FnAt SITE_425[] = {{Build::steam_1_0_145, 0x34bfa19, "4c 89 84 c1 a0 00 00 00"}};
constexpr FnAt SITE_426[] = {{Build::steam_1_0_145, 0x34c20d4, "48 83 bc f8 a0 00 00 00 00"}};
constexpr FnAt SITE_427[] = {{Build::steam_1_0_145, 0x34c2171, "4c 89 84 f8 a0 00 00 00"}};
constexpr FnAt SITE_428[] = {{Build::steam_1_0_145, 0x34c21f2, "4c 8b a4 c1 a0 00 00 00"}};
constexpr FnAt SITE_429[] = {{Build::steam_1_0_145, 0x34c2365, "4c 89 a4 c1 a0 00 00 00"}};
constexpr FnAt SITE_430[] = {{Build::steam_1_0_145, 0x34ce3d0, "48 83 bc f8 a0 00 00 00 00"}};
constexpr FnAt SITE_431[] = {{Build::steam_1_0_145, 0x34ce431, "4c 89 84 f8 a0 00 00 00"}};
constexpr FnAt SITE_432[] = {{Build::steam_1_0_145, 0x34ce62a, "48 83 bc f8 a0 00 00 00 00"}};
constexpr FnAt SITE_433[] = {{Build::steam_1_0_145, 0x34ce68b, "4c 89 84 f8 a0 00 00 00"}};
constexpr FnAt SITE_434[] = {{Build::steam_1_0_145, 0x34d2840, "48 83 bc f8 a0 00 00 00 00"}};
constexpr FnAt SITE_435[] = {{Build::steam_1_0_145, 0x34d28a1, "4c 89 84 f8 a0 00 00 00"}};
constexpr FnAt SITE_436[] = {{Build::steam_1_0_145, 0x34d2b41, "48 83 bc f0 a0 00 00 00 00"}};
constexpr FnAt SITE_437[] = {{Build::steam_1_0_145, 0x34d2d29, "4c 89 84 f0 a0 00 00 00"}};
constexpr FnAt SITE_438[] = {{Build::steam_1_0_145, 0x34d2fc6, "48 83 bc f8 a0 00 00 00 00"}};
constexpr FnAt SITE_439[] = {{Build::steam_1_0_145, 0x34d3115, "4c 89 84 f8 a0 00 00 00"}};
constexpr FnAt SITE_440[] = {{Build::steam_1_0_145, 0x356b651, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_441[] = {{Build::steam_1_0_145, 0x356b6f1, "4f 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_442[] = {{Build::steam_1_0_145, 0x356b740, "4f 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_443[] = {{Build::steam_1_0_145, 0x356b818, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_444[] = {{Build::steam_1_0_145, 0x356d1ef, "4a 8b 8c f0 a0 00 00 00"}};
constexpr FnAt SITE_445[] = {{Build::steam_1_0_145, 0x356d3c9, "4a 89 8c f0 a0 00 00 00"}};
constexpr FnAt SITE_446[] = {{Build::steam_1_0_145, 0x356d89c, "4d 8b 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_447[] = {{Build::steam_1_0_145, 0x356d9d0, "4d 89 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_448[] = {{Build::steam_1_0_145, 0x356daf7, "4a 8b 84 c1 a0 00 00 00"}};
constexpr FnAt SITE_449[] = {{Build::steam_1_0_145, 0x356dcea, "4a 89 84 c1 a0 00 00 00"}};
constexpr FnAt SITE_450[] = {{Build::steam_1_0_145, 0x356e149, "48 8b 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_451[] = {{Build::steam_1_0_145, 0x356e190, "48 89 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_452[] = {{Build::steam_1_0_145, 0x356e32e, "4c 8b 8c d1 a0 00 00 00"}};
constexpr FnAt SITE_453[] = {{Build::steam_1_0_145, 0x356e434, "4d 8b 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_454[] = {{Build::steam_1_0_145, 0x356e565, "4c 8b 84 f8 a0 00 00 00"}};
constexpr FnAt SITE_455[] = {{Build::steam_1_0_145, 0x356e600, "4c 8b 84 f8 a0 00 00 00"}};
constexpr FnAt SITE_456[] = {{Build::steam_1_0_145, 0x356e846, "4c 8b 84 ca a0 00 00 00"}};
constexpr FnAt SITE_457[] = {{Build::steam_1_0_145, 0x356e957, "48 8b bc f0 a0 00 00 00"}};
constexpr FnAt SITE_458[] = {{Build::steam_1_0_145, 0x356eb17, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_459[] = {{Build::steam_1_0_145, 0x356ec9e, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_460[] = {{Build::steam_1_0_145, 0x356efad, "4d 8b 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_461[] = {{Build::steam_1_0_145, 0x356f277, "4c 8b 84 f8 a0 00 00 00"}};
constexpr FnAt SITE_462[] = {{Build::steam_1_0_145, 0x356f312, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_463[] = {{Build::steam_1_0_145, 0x356f41f, "4c 89 8c d1 a0 00 00 00"}};
constexpr FnAt SITE_464[] = {{Build::steam_1_0_145, 0x356f44e, "4c 89 84 f8 a0 00 00 00"}};
constexpr FnAt SITE_465[] = {{Build::steam_1_0_145, 0x356f466, "4c 89 84 f8 a0 00 00 00"}};
constexpr FnAt SITE_466[] = {{Build::steam_1_0_145, 0x356f47e, "48 89 bc f0 a0 00 00 00"}};
constexpr FnAt SITE_467[] = {{Build::steam_1_0_145, 0x356f58d, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_468[] = {{Build::steam_1_0_145, 0x356f59a, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_469[] = {{Build::steam_1_0_145, 0x356f768, "4c 89 84 f8 a0 00 00 00"}};
constexpr FnAt SITE_470[] = {{Build::steam_1_0_145, 0x356f9ed, "4c 8b 84 f0 a0 00 00 00"}};
constexpr FnAt SITE_471[] = {{Build::steam_1_0_145, 0x356fcef, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_472[] = {{Build::steam_1_0_145, 0x356fdcb, "4c 89 84 ca a0 00 00 00"}};
constexpr FnAt SITE_473[] = {{Build::steam_1_0_145, 0x356fde5, "4d 89 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_474[] = {{Build::steam_1_0_145, 0x356fea4, "4d 89 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_475[] = {{Build::steam_1_0_145, 0x356feb1, "4c 89 84 f0 a0 00 00 00"}};
constexpr FnAt SITE_476[] = {{Build::steam_1_0_145, 0x35713cb, "48 8b 9c c8 a0 00 00 00"}};
constexpr FnAt SITE_477[] = {{Build::steam_1_0_145, 0x3571935, "48 89 9c c8 a0 00 00 00"}};
constexpr FnAt SITE_478[] = {{Build::steam_1_0_145, 0x3571984, "4a 8b 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_479[] = {{Build::steam_1_0_145, 0x3571a78, "4a 89 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_480[] = {{Build::steam_1_0_145, 0x3571c47, "48 8b 84 f9 a0 00 00 00"}};
constexpr FnAt SITE_481[] = {{Build::steam_1_0_145, 0x3571c90, "48 89 84 f9 a0 00 00 00"}};
constexpr FnAt SITE_482[] = {{Build::steam_1_0_145, 0x3571db5, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_483[] = {{Build::steam_1_0_145, 0x3571e1a, "4c 8b 94 ca a0 00 00 00"}};
constexpr FnAt SITE_484[] = {{Build::steam_1_0_145, 0x357240c, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_485[] = {{Build::steam_1_0_145, 0x3572423, "4c 89 94 ca a0 00 00 00"}};
constexpr FnAt SITE_486[] = {{Build::steam_1_0_145, 0x35739f7, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_487[] = {{Build::steam_1_0_145, 0x3573ad9, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_488[] = {{Build::steam_1_0_145, 0x3573e12, "4d 8b 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_489[] = {{Build::steam_1_0_145, 0x357401e, "4d 89 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_490[] = {{Build::steam_1_0_145, 0x35742d6, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_491[] = {{Build::steam_1_0_145, 0x3574400, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_492[] = {{Build::steam_1_0_145, 0x3574515, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_493[] = {{Build::steam_1_0_145, 0x35745dd, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_494[] = {{Build::steam_1_0_145, 0x35746f5, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_495[] = {{Build::steam_1_0_145, 0x35747c5, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_496[] = {{Build::steam_1_0_145, 0x35749c6, "4c 8b 84 f8 a0 00 00 00"}};
constexpr FnAt SITE_497[] = {{Build::steam_1_0_145, 0x3574bf4, "4c 89 84 f8 a0 00 00 00"}};
constexpr FnAt SITE_498[] = {{Build::steam_1_0_145, 0x35750bb, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_499[] = {{Build::steam_1_0_145, 0x35751ee, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_500[] = {{Build::steam_1_0_145, 0x3575290, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_501[] = {{Build::steam_1_0_145, 0x3575405, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_502[] = {{Build::steam_1_0_145, 0x357541a, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_503[] = {{Build::steam_1_0_145, 0x357542f, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_504[] = {{Build::steam_1_0_145, 0x357546a, "4e 8b 9c c0 a0 00 00 00"}};
constexpr FnAt SITE_505[] = {{Build::steam_1_0_145, 0x3575502, "4e 89 9c c0 a0 00 00 00"}};
constexpr FnAt SITE_506[] = {{Build::steam_1_0_145, 0x3575f92, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_507[] = {{Build::steam_1_0_145, 0x3576065, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_508[] = {{Build::steam_1_0_145, 0x3576149, "4e 8b 94 e2 a0 00 00 00"}};
constexpr FnAt SITE_509[] = {{Build::steam_1_0_145, 0x3576348, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_510[] = {{Build::steam_1_0_145, 0x3576499, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_511[] = {{Build::steam_1_0_145, 0x35764b1, "4e 89 94 e2 a0 00 00 00"}};
constexpr FnAt SITE_512[] = {{Build::steam_1_0_145, 0x357682d, "4d 8b 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_513[] = {{Build::steam_1_0_145, 0x3576a9c, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_514[] = {{Build::steam_1_0_145, 0x3576b91, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_515[] = {{Build::steam_1_0_145, 0x3576ba9, "4d 89 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_516[] = {{Build::steam_1_0_145, 0x3576c14, "4e 8b 84 e0 a0 00 00 00"}};
constexpr FnAt SITE_517[] = {{Build::steam_1_0_145, 0x3576d7a, "4e 89 84 e0 a0 00 00 00"}};
constexpr FnAt SITE_518[] = {{Build::steam_1_0_145, 0x3576f2a, "4a 8b 94 e1 a0 00 00 00"}};
constexpr FnAt SITE_519[] = {{Build::steam_1_0_145, 0x35770fa, "4e 8b 84 d2 a0 00 00 00"}};
constexpr FnAt SITE_520[] = {{Build::steam_1_0_145, 0x357722d, "4a 89 94 e1 a0 00 00 00"}};
constexpr FnAt SITE_521[] = {{Build::steam_1_0_145, 0x3577243, "4e 89 84 d2 a0 00 00 00"}};
constexpr FnAt SITE_522[] = {{Build::steam_1_0_145, 0x3577863, "4e 8b 8c c0 a0 00 00 00"}};
constexpr FnAt SITE_523[] = {{Build::steam_1_0_145, 0x3577935, "4e 89 8c c0 a0 00 00 00"}};
constexpr FnAt SITE_524[] = {{Build::steam_1_0_145, 0x357fc95, "4b 8b bc d8 a0 00 00 00"}};
constexpr FnAt SITE_525[] = {{Build::steam_1_0_145, 0x357fcf7, "4b 89 bc d8 a0 00 00 00"}};
constexpr FnAt SITE_526[] = {{Build::steam_1_0_145, 0x357fd80, "4e 8b 9c d2 a0 00 00 00"}};
constexpr FnAt SITE_527[] = {{Build::steam_1_0_145, 0x357fde6, "4e 89 9c d2 a0 00 00 00"}};
constexpr FnAt SITE_528[] = {{Build::steam_1_0_145, 0x357fe70, "4e 8b 9c d2 a0 00 00 00"}};
constexpr FnAt SITE_529[] = {{Build::steam_1_0_145, 0x357fed6, "4e 89 9c d2 a0 00 00 00"}};
constexpr FnAt SITE_530[] = {{Build::steam_1_0_145, 0x3580d6a, "4d 8b 9c d0 a0 00 00 00"}};
constexpr FnAt SITE_531[] = {{Build::steam_1_0_145, 0x3580dbf, "4d 89 9c d0 a0 00 00 00"}};
constexpr FnAt SITE_532[] = {{Build::steam_1_0_145, 0x3583f61, "4a 8b 8c f0 a0 00 00 00"}};
constexpr FnAt SITE_533[] = {{Build::steam_1_0_145, 0x3583fbc, "4a 89 8c f0 a0 00 00 00"}};
constexpr FnAt SITE_534[] = {{Build::steam_1_0_145, 0x3584738, "4b 8b 84 ca a0 00 00 00"}};
constexpr FnAt SITE_535[] = {{Build::steam_1_0_145, 0x3584790, "4b 89 84 ca a0 00 00 00"}};
constexpr FnAt SITE_536[] = {{Build::steam_1_0_145, 0x358bc8b, "4d 8b b4 f3 a0 00 00 00"}};
constexpr FnAt SITE_537[] = {{Build::steam_1_0_145, 0x358bcf5, "4d 89 b4 f3 a0 00 00 00"}};
constexpr FnAt SITE_538[] = {{Build::steam_1_0_145, 0x359227a, "48 8b 84 ca a0 00 00 00"}};
constexpr FnAt SITE_539[] = {{Build::steam_1_0_145, 0x35922e1, "48 8b 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_540[] = {{Build::steam_1_0_145, 0x3592382, "48 8b 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_541[] = {{Build::steam_1_0_145, 0x3592405, "48 8b 84 ca a0 00 00 00"}};
constexpr FnAt SITE_542[] = {{Build::steam_1_0_145, 0x35924e5, "48 89 84 ca a0 00 00 00"}};
constexpr FnAt SITE_543[] = {{Build::steam_1_0_145, 0x35924fc, "48 89 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_544[] = {{Build::steam_1_0_145, 0x359298a, "4a 8b 84 e9 a0 00 00 00"}};
constexpr FnAt SITE_545[] = {{Build::steam_1_0_145, 0x35929d0, "4a 89 84 e9 a0 00 00 00"}};
constexpr FnAt SITE_546[] = {{Build::steam_1_0_145, 0x3592a23, "4f 8b 84 e9 a0 00 00 00"}};
constexpr FnAt SITE_547[] = {{Build::steam_1_0_145, 0x3592c78, "4f 89 84 e9 a0 00 00 00"}};
constexpr FnAt SITE_548[] = {{Build::steam_1_0_145, 0x3593a48, "4a 8b 84 e9 a0 00 00 00"}};
constexpr FnAt SITE_549[] = {{Build::steam_1_0_145, 0x3593ad9, "4f 8b 94 e9 a0 00 00 00"}};
constexpr FnAt SITE_550[] = {{Build::steam_1_0_145, 0x3593d2f, "4f 89 ac d3 a0 00 00 00"}};
constexpr FnAt SITE_551[] = {{Build::steam_1_0_145, 0x3593d83, "4f 8b ac d3 a0 00 00 00"}};
constexpr FnAt SITE_552[] = {{Build::steam_1_0_145, 0x3593e96, "4a 89 84 e9 a0 00 00 00"}};
constexpr FnAt SITE_553[] = {{Build::steam_1_0_145, 0x3593ea3, "4f 89 94 e9 a0 00 00 00"}};
constexpr FnAt SITE_554[] = {{Build::steam_1_0_145, 0x3594b84, "48 8b bc e8 a0 00 00 00"}};
constexpr FnAt SITE_555[] = {{Build::steam_1_0_145, 0x3594bac, "4e 8b bc f0 a0 00 00 00"}};
constexpr FnAt SITE_556[] = {{Build::steam_1_0_145, 0x3594cd9, "48 89 bc e8 a0 00 00 00"}};
constexpr FnAt SITE_557[] = {{Build::steam_1_0_145, 0x3594cea, "4e 89 bc f0 a0 00 00 00"}};
constexpr FnAt SITE_558[] = {{Build::steam_1_0_145, 0x35957cd, "4d 8b 9c d0 a0 00 00 00"}};
constexpr FnAt SITE_559[] = {{Build::steam_1_0_145, 0x3595879, "4d 89 9c d0 a0 00 00 00"}};
constexpr FnAt SITE_560[] = {{Build::steam_1_0_145, 0x3595b28, "48 8b bc d0 a0 00 00 00"}};
constexpr FnAt SITE_561[] = {{Build::steam_1_0_145, 0x3595c01, "48 89 bc d0 a0 00 00 00"}};
constexpr FnAt SITE_562[] = {{Build::steam_1_0_145, 0x3596522, "4e 8b bc d1 a0 00 00 00"}};
constexpr FnAt SITE_563[] = {{Build::steam_1_0_145, 0x359655e, "4c 8b ac c1 a0 00 00 00"}};
constexpr FnAt SITE_564[] = {{Build::steam_1_0_145, 0x35968d7, "4c 8b 8c f1 a0 00 00 00"}};
constexpr FnAt SITE_565[] = {{Build::steam_1_0_145, 0x35969ba, "4c 8b 84 ca a0 00 00 00"}};
constexpr FnAt SITE_566[] = {{Build::steam_1_0_145, 0x35969e5, "4c 8b 94 d1 a0 00 00 00"}};
constexpr FnAt SITE_567[] = {{Build::steam_1_0_145, 0x3596ace, "4c 8b 84 ca a0 00 00 00"}};
constexpr FnAt SITE_568[] = {{Build::steam_1_0_145, 0x3596be0, "4c 89 84 ca a0 00 00 00"}};
constexpr FnAt SITE_569[] = {{Build::steam_1_0_145, 0x3596bfc, "4c 89 84 ca a0 00 00 00"}};
constexpr FnAt SITE_570[] = {{Build::steam_1_0_145, 0x3596c69, "4c 89 94 d1 a0 00 00 00"}};
constexpr FnAt SITE_571[] = {{Build::steam_1_0_145, 0x3596c76, "4e 89 bc d1 a0 00 00 00"}};
constexpr FnAt SITE_572[] = {{Build::steam_1_0_145, 0x3596c87, "4c 89 ac c1 a0 00 00 00"}};
constexpr FnAt SITE_573[] = {{Build::steam_1_0_145, 0x3596c98, "4c 89 8c f1 a0 00 00 00"}};
constexpr FnAt SITE_574[] = {{Build::steam_1_0_145, 0x359b9b8, "48 8b 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_575[] = {{Build::steam_1_0_145, 0x359ba10, "48 89 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_576[] = {{Build::steam_1_0_145, 0x359ba4f, "48 8b 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_577[] = {{Build::steam_1_0_145, 0x359baa0, "48 89 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_578[] = {{Build::steam_1_0_145, 0x359bcc1, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_579[] = {{Build::steam_1_0_145, 0x359bd20, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_580[] = {{Build::steam_1_0_145, 0x359bd5f, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_581[] = {{Build::steam_1_0_145, 0x359be35, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_582[] = {{Build::steam_1_0_145, 0x359bec5, "4c 8b 8c d1 a0 00 00 00"}};
constexpr FnAt SITE_583[] = {{Build::steam_1_0_145, 0x359bf3d, "4c 89 8c d1 a0 00 00 00"}};
constexpr FnAt SITE_584[] = {{Build::steam_1_0_145, 0x359bf5f, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_585[] = {{Build::steam_1_0_145, 0x359bfd5, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_586[] = {{Build::steam_1_0_145, 0x359c1db, "4a 8b 9c c0 a0 00 00 00"}};
constexpr FnAt SITE_587[] = {{Build::steam_1_0_145, 0x359c2b1, "4a 89 9c c0 a0 00 00 00"}};
constexpr FnAt SITE_588[] = {{Build::steam_1_0_145, 0x359c45a, "4e 8b a4 c2 a0 00 00 00"}};
constexpr FnAt SITE_589[] = {{Build::steam_1_0_145, 0x359c4b1, "4e 89 a4 c2 a0 00 00 00"}};
constexpr FnAt SITE_590[] = {{Build::steam_1_0_145, 0x359c565, "48 8b 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_591[] = {{Build::steam_1_0_145, 0x359c5c0, "48 89 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_592[] = {{Build::steam_1_0_145, 0x359ffb2, "48 8b ac c1 a0 00 00 00"}};
constexpr FnAt SITE_593[] = {{Build::steam_1_0_145, 0x35a0000, "48 89 ac c1 a0 00 00 00"}};
constexpr FnAt SITE_594[] = {{Build::steam_1_0_145, 0x35a0045, "49 8b 94 c0 a0 00 00 00"}};
constexpr FnAt SITE_595[] = {{Build::steam_1_0_145, 0x35a0076, "49 8b 94 c0 a0 00 00 00"}};
constexpr FnAt SITE_596[] = {{Build::steam_1_0_145, 0x35a0363, "49 89 94 c0 a0 00 00 00"}};
constexpr FnAt SITE_597[] = {{Build::steam_1_0_145, 0x35a0370, "49 89 94 c0 a0 00 00 00"}};
constexpr FnAt SITE_598[] = {{Build::steam_1_0_145, 0x35a073a, "49 8b 94 c0 a0 00 00 00"}};
constexpr FnAt SITE_599[] = {{Build::steam_1_0_145, 0x35a07f5, "49 89 94 c0 a0 00 00 00"}};
constexpr FnAt SITE_600[] = {{Build::steam_1_0_145, 0x35a0838, "4a 8b bc d1 a0 00 00 00"}};
constexpr FnAt SITE_601[] = {{Build::steam_1_0_145, 0x35a08b4, "4a 89 bc d1 a0 00 00 00"}};
constexpr FnAt SITE_602[] = {{Build::steam_1_0_145, 0x35a0ba0, "48 8b 94 f9 a0 00 00 00"}};
constexpr FnAt SITE_603[] = {{Build::steam_1_0_145, 0x35a1277, "48 89 94 f9 a0 00 00 00"}};
constexpr FnAt SITE_604[] = {{Build::steam_1_0_145, 0x35a1547, "4e 8b a4 f1 a0 00 00 00"}};
constexpr FnAt SITE_605[] = {{Build::steam_1_0_145, 0x35a1591, "4e 89 a4 f1 a0 00 00 00"}};
constexpr FnAt SITE_606[] = {{Build::steam_1_0_145, 0x35a16aa, "4e 8b bc f0 a0 00 00 00"}};
constexpr FnAt SITE_607[] = {{Build::steam_1_0_145, 0x35a17f2, "4e 89 bc f0 a0 00 00 00"}};
constexpr FnAt SITE_608[] = {{Build::steam_1_0_145, 0x35a1870, "4e 8b b4 e0 a0 00 00 00"}};
constexpr FnAt SITE_609[] = {{Build::steam_1_0_145, 0x35a19e9, "4e 89 b4 e0 a0 00 00 00"}};
constexpr FnAt SITE_610[] = {{Build::steam_1_0_145, 0x35a1ae2, "4c 8b 84 c1 a0 00 00 00"}};
constexpr FnAt SITE_611[] = {{Build::steam_1_0_145, 0x35a1bf7, "4c 89 84 c1 a0 00 00 00"}};
constexpr FnAt SITE_612[] = {{Build::steam_1_0_145, 0x35a1c35, "48 8b bc c1 a0 00 00 00"}};
constexpr FnAt SITE_613[] = {{Build::steam_1_0_145, 0x35a1d96, "48 89 bc c1 a0 00 00 00"}};
constexpr FnAt SITE_614[] = {{Build::steam_1_0_145, 0x35a2166, "4e 8b b4 e1 a0 00 00 00"}};
constexpr FnAt SITE_615[] = {{Build::steam_1_0_145, 0x35a253e, "4e 89 b4 e1 a0 00 00 00"}};
constexpr FnAt SITE_616[] = {{Build::steam_1_0_145, 0x35a2599, "4c 8b a4 f8 a0 00 00 00"}};
constexpr FnAt SITE_617[] = {{Build::steam_1_0_145, 0x35a29a0, "4c 89 a4 f8 a0 00 00 00"}};
constexpr FnAt SITE_618[] = {{Build::steam_1_0_145, 0x35a29f2, "4a 8b bc c9 a0 00 00 00"}};
constexpr FnAt SITE_619[] = {{Build::steam_1_0_145, 0x35a2a11, "4a 8b 9c f1 a0 00 00 00"}};
constexpr FnAt SITE_620[] = {{Build::steam_1_0_145, 0x35a2ba5, "4a 89 bc c9 a0 00 00 00"}};
constexpr FnAt SITE_621[] = {{Build::steam_1_0_145, 0x35a2bbd, "4a 89 9c f1 a0 00 00 00"}};
constexpr FnAt SITE_622[] = {{Build::steam_1_0_145, 0x35a72c8, "4a 8b bc d1 a0 00 00 00"}};
constexpr FnAt SITE_623[] = {{Build::steam_1_0_145, 0x35a7344, "4a 89 bc d1 a0 00 00 00"}};
constexpr FnAt SITE_624[] = {{Build::steam_1_0_145, 0x35a7ab8, "4a 8b 84 e9 a0 00 00 00"}};
constexpr FnAt SITE_625[] = {{Build::steam_1_0_145, 0x35a7b00, "4a 89 84 e9 a0 00 00 00"}};
constexpr FnAt SITE_626[] = {{Build::steam_1_0_145, 0x35a98e6, "4c 8b b4 c1 a0 00 00 00"}};
constexpr FnAt SITE_627[] = {{Build::steam_1_0_145, 0x35a9930, "4c 89 b4 c1 a0 00 00 00"}};
constexpr FnAt SITE_628[] = {{Build::steam_1_0_145, 0x35aa5a4, "4f 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_629[] = {{Build::steam_1_0_145, 0x35aa5ef, "4f 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_630[] = {{Build::steam_1_0_145, 0x35aa711, "4d 8b 8c c8 a0 00 00 00"}};
constexpr FnAt SITE_631[] = {{Build::steam_1_0_145, 0x35aaac5, "4d 89 8c c8 a0 00 00 00"}};
constexpr FnAt SITE_632[] = {{Build::steam_1_0_145, 0x35aac23, "4d 8b 9c c2 a0 00 00 00"}};
constexpr FnAt SITE_633[] = {{Build::steam_1_0_145, 0x35aace3, "4d 89 9c c2 a0 00 00 00"}};
constexpr FnAt SITE_634[] = {{Build::steam_1_0_145, 0x35aad0d, "4e 8b 8c c0 a0 00 00 00"}};
constexpr FnAt SITE_635[] = {{Build::steam_1_0_145, 0x35aad60, "4e 89 8c c0 a0 00 00 00"}};
constexpr FnAt SITE_636[] = {{Build::steam_1_0_145, 0x35aad71, "4e 8b 8c c0 a0 00 00 00"}};
constexpr FnAt SITE_637[] = {{Build::steam_1_0_145, 0x35aadc0, "4e 89 8c c0 a0 00 00 00"}};
constexpr FnAt SITE_638[] = {{Build::steam_1_0_145, 0x35ab693, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_639[] = {{Build::steam_1_0_145, 0x35ab799, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_640[] = {{Build::steam_1_0_145, 0x35ab94f, "4d 8b 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_641[] = {{Build::steam_1_0_145, 0x35ab9a0, "4d 89 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_642[] = {{Build::steam_1_0_145, 0x35ac384, "4a 8b 9c e8 a0 00 00 00"}};
constexpr FnAt SITE_643[] = {{Build::steam_1_0_145, 0x35ac469, "4a 89 9c e8 a0 00 00 00"}};
constexpr FnAt SITE_644[] = {{Build::steam_1_0_145, 0x35ad4b8, "4a 8b 84 e9 a0 00 00 00"}};
constexpr FnAt SITE_645[] = {{Build::steam_1_0_145, 0x35ad500, "4a 89 84 e9 a0 00 00 00"}};
constexpr FnAt SITE_646[] = {{Build::steam_1_0_145, 0x35ad5c1, "4e 8b 84 e8 a0 00 00 00"}};
constexpr FnAt SITE_647[] = {{Build::steam_1_0_145, 0x35ad73a, "4e 89 84 e8 a0 00 00 00"}};
constexpr FnAt SITE_648[] = {{Build::steam_1_0_145, 0x35adff8, "4a 8b 84 e9 a0 00 00 00"}};
constexpr FnAt SITE_649[] = {{Build::steam_1_0_145, 0x35ae040, "4a 89 84 e9 a0 00 00 00"}};
constexpr FnAt SITE_650[] = {{Build::steam_1_0_145, 0x35ae98e, "4c 8b bc e8 a0 00 00 00"}};
constexpr FnAt SITE_651[] = {{Build::steam_1_0_145, 0x35aebd4, "48 8b bc e9 a0 00 00 00"}};
constexpr FnAt SITE_652[] = {{Build::steam_1_0_145, 0x35aee66, "48 89 bc e9 a0 00 00 00"}};
constexpr FnAt SITE_653[] = {{Build::steam_1_0_145, 0x35aee73, "4c 89 bc e8 a0 00 00 00"}};
constexpr FnAt SITE_654[] = {{Build::steam_1_0_145, 0x35afdff, "48 8b 94 d8 a0 00 00 00"}};
constexpr FnAt SITE_655[] = {{Build::steam_1_0_145, 0x35afe80, "48 89 94 d8 a0 00 00 00"}};
constexpr FnAt SITE_656[] = {{Build::steam_1_0_145, 0x35afe96, "4c 8b 84 d9 a0 00 00 00"}};
constexpr FnAt SITE_657[] = {{Build::steam_1_0_145, 0x35affb6, "4c 89 84 d9 a0 00 00 00"}};
constexpr FnAt SITE_658[] = {{Build::steam_1_0_145, 0x35b0054, "48 8b 8c da a0 00 00 00"}};
constexpr FnAt SITE_659[] = {{Build::steam_1_0_145, 0x35b00b0, "48 89 8c da a0 00 00 00"}};
constexpr FnAt SITE_660[] = {{Build::steam_1_0_145, 0x35b0c02, "48 8b 84 e9 a0 00 00 00"}};
constexpr FnAt SITE_661[] = {{Build::steam_1_0_145, 0x35b0c50, "48 89 84 e9 a0 00 00 00"}};
constexpr FnAt SITE_662[] = {{Build::steam_1_0_145, 0x35b2565, "48 8b 84 ca a0 00 00 00"}};
constexpr FnAt SITE_663[] = {{Build::steam_1_0_145, 0x35b25d9, "48 89 84 ca a0 00 00 00"}};
constexpr FnAt SITE_664[] = {{Build::steam_1_0_145, 0x35b2973, "4c 89 9c c2 a0 00 00 00"}};
constexpr FnAt SITE_665[] = {{Build::steam_1_0_145, 0x35b29e6, "4c 8b 9c c2 a0 00 00 00"}};
constexpr FnAt SITE_666[] = {{Build::steam_1_0_145, 0x35b2ca9, "4e 8b 84 d8 a0 00 00 00"}};
constexpr FnAt SITE_667[] = {{Build::steam_1_0_145, 0x35b2db5, "4e 89 84 d8 a0 00 00 00"}};
constexpr FnAt SITE_668[] = {{Build::steam_1_0_145, 0x35b2f19, "4b 89 94 eb a0 00 00 00"}};
constexpr FnAt SITE_669[] = {{Build::steam_1_0_145, 0x35b2f80, "4b 8b 94 eb a0 00 00 00"}};
constexpr FnAt SITE_670[] = {{Build::steam_1_0_145, 0x35b3b20, "4c 8b bc c1 a0 00 00 00"}};
constexpr FnAt SITE_671[] = {{Build::steam_1_0_145, 0x35b3d1c, "4c 89 bc c1 a0 00 00 00"}};
constexpr FnAt SITE_672[] = {{Build::steam_1_0_145, 0x35b3db5, "4c 8b ac c8 a0 00 00 00"}};
constexpr FnAt SITE_673[] = {{Build::steam_1_0_145, 0x35b4004, "4c 89 ac c8 a0 00 00 00"}};
constexpr FnAt SITE_674[] = {{Build::steam_1_0_145, 0x35b43eb, "4b 8b 84 c1 a0 00 00 00"}};
constexpr FnAt SITE_675[] = {{Build::steam_1_0_145, 0x35b4440, "4b 89 84 c1 a0 00 00 00"}};
constexpr FnAt SITE_676[] = {{Build::steam_1_0_145, 0x35b4f76, "4f 89 bc d3 a0 00 00 00"}};
constexpr FnAt SITE_677[] = {{Build::steam_1_0_145, 0x35b4fbc, "4f 8b bc d3 a0 00 00 00"}};
constexpr FnAt SITE_678[] = {{Build::steam_1_0_145, 0x35b5c2a, "4c 8b bc c1 a0 00 00 00"}};
constexpr FnAt SITE_679[] = {{Build::steam_1_0_145, 0x35b5cc5, "4c 89 bc c1 a0 00 00 00"}};
constexpr FnAt SITE_680[] = {{Build::steam_1_0_145, 0x35b5d11, "48 8b b4 c8 a0 00 00 00"}};
constexpr FnAt SITE_681[] = {{Build::steam_1_0_145, 0x35b5e09, "48 89 b4 c8 a0 00 00 00"}};
constexpr FnAt SITE_682[] = {{Build::steam_1_0_145, 0x35b5f28, "48 8b 9c c1 a0 00 00 00"}};
constexpr FnAt SITE_683[] = {{Build::steam_1_0_145, 0x35b5f70, "48 89 9c c1 a0 00 00 00"}};
constexpr FnAt SITE_684[] = {{Build::steam_1_0_145, 0x35b608e, "4d 8b 8c d2 a0 00 00 00"}};
constexpr FnAt SITE_685[] = {{Build::steam_1_0_145, 0x35b61fe, "4c 89 8c d1 a0 00 00 00"}};
constexpr FnAt SITE_686[] = {{Build::steam_1_0_145, 0x35b624d, "4c 8b ac f0 a0 00 00 00"}};
constexpr FnAt SITE_687[] = {{Build::steam_1_0_145, 0x35b62a0, "4c 89 ac f0 a0 00 00 00"}};
constexpr FnAt SITE_688[] = {{Build::steam_1_0_145, 0x35b6372, "48 8b 9c c8 a0 00 00 00"}};
constexpr FnAt SITE_689[] = {{Build::steam_1_0_145, 0x35b63bf, "48 89 9c f0 a0 00 00 00"}};
constexpr FnAt SITE_690[] = {{Build::steam_1_0_145, 0x35b6670, "4f 8b 8c da a0 00 00 00"}};
constexpr FnAt SITE_691[] = {{Build::steam_1_0_145, 0x35b6769, "4f 89 8c da a0 00 00 00"}};
constexpr FnAt SITE_692[] = {{Build::steam_1_0_145, 0x35b7dc8, "4a 8b 84 f9 a0 00 00 00"}};
constexpr FnAt SITE_693[] = {{Build::steam_1_0_145, 0x35b7e10, "4a 89 84 f9 a0 00 00 00"}};
constexpr FnAt SITE_694[] = {{Build::steam_1_0_145, 0x35b8186, "48 8b 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_695[] = {{Build::steam_1_0_145, 0x35b81e0, "48 89 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_696[] = {{Build::steam_1_0_145, 0x35b9863, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_697[] = {{Build::steam_1_0_145, 0x35b9959, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_698[] = {{Build::steam_1_0_145, 0x35b9ccf, "4a 8b bc e8 a0 00 00 00"}};
constexpr FnAt SITE_699[] = {{Build::steam_1_0_145, 0x35b9d30, "4a 89 bc e8 a0 00 00 00"}};
constexpr FnAt SITE_700[] = {{Build::steam_1_0_145, 0x35bb668, "4e 8b bc e0 a0 00 00 00"}};
constexpr FnAt SITE_701[] = {{Build::steam_1_0_145, 0x35bb6d1, "4a 8b ac e1 a0 00 00 00"}};
constexpr FnAt SITE_702[] = {{Build::steam_1_0_145, 0x35bb73b, "4a 8b 94 e0 a0 00 00 00"}};
constexpr FnAt SITE_703[] = {{Build::steam_1_0_145, 0x35bb799, "4e 89 bc e0 a0 00 00 00"}};
constexpr FnAt SITE_704[] = {{Build::steam_1_0_145, 0x35bb9cc, "4d 8b a4 c8 a0 00 00 00"}};
constexpr FnAt SITE_705[] = {{Build::steam_1_0_145, 0x35bb9e7, "4a 89 ac e1 a0 00 00 00"}};
constexpr FnAt SITE_706[] = {{Build::steam_1_0_145, 0x35bbc3a, "4a 89 94 e0 a0 00 00 00"}};
constexpr FnAt SITE_707[] = {{Build::steam_1_0_145, 0x35bbc47, "4d 89 a4 c8 a0 00 00 00"}};
constexpr FnAt SITE_708[] = {{Build::steam_1_0_145, 0x35bd68e, "4a 83 bc f8 a0 00 00 00 00"}};
constexpr FnAt SITE_709[] = {{Build::steam_1_0_145, 0x35bd7f9, "4e 89 84 f8 a0 00 00 00"}};
constexpr FnAt SITE_710[] = {{Build::steam_1_0_145, 0x35bda8f, "4c 8b ac d1 a0 00 00 00"}};
constexpr FnAt SITE_711[] = {{Build::steam_1_0_145, 0x35bdcba, "4a 83 bc f0 a0 00 00 00 00"}};
constexpr FnAt SITE_712[] = {{Build::steam_1_0_145, 0x35bdcd1, "48 83 bc c8 a0 00 00 00 00"}};
constexpr FnAt SITE_713[] = {{Build::steam_1_0_145, 0x35bdda9, "4c 89 8c c8 a0 00 00 00"}};
constexpr FnAt SITE_714[] = {{Build::steam_1_0_145, 0x35bddbb, "4c 89 ac c1 a0 00 00 00"}};
constexpr FnAt SITE_715[] = {{Build::steam_1_0_145, 0x35bddcf, "4e 89 8c f0 a0 00 00 00"}};
constexpr FnAt SITE_716[] = {{Build::steam_1_0_145, 0x35bea2c, "4c 8b 84 ca a0 00 00 00"}};
constexpr FnAt SITE_717[] = {{Build::steam_1_0_145, 0x35bea80, "4c 89 84 ca a0 00 00 00"}};
constexpr FnAt SITE_718[] = {{Build::steam_1_0_145, 0x35beacf, "4c 8b 84 ca a0 00 00 00"}};
constexpr FnAt SITE_719[] = {{Build::steam_1_0_145, 0x35beb20, "4c 89 84 ca a0 00 00 00"}};
constexpr FnAt SITE_720[] = {{Build::steam_1_0_145, 0x35bedcd, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_721[] = {{Build::steam_1_0_145, 0x35bee55, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_722[] = {{Build::steam_1_0_145, 0x35bef88, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_723[] = {{Build::steam_1_0_145, 0x35bf015, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_724[] = {{Build::steam_1_0_145, 0x35bf948, "48 8b 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_725[] = {{Build::steam_1_0_145, 0x35bf9a0, "48 89 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_726[] = {{Build::steam_1_0_145, 0x35c0533, "4c 8b bc f8 a0 00 00 00"}};
constexpr FnAt SITE_727[] = {{Build::steam_1_0_145, 0x35c0580, "4c 89 bc f8 a0 00 00 00"}};
constexpr FnAt SITE_728[] = {{Build::steam_1_0_145, 0x35c05b0, "48 8b 8c fa a0 00 00 00"}};
constexpr FnAt SITE_729[] = {{Build::steam_1_0_145, 0x35c06de, "48 89 8c fa a0 00 00 00"}};
constexpr FnAt SITE_730[] = {{Build::steam_1_0_145, 0x35c075a, "4e 8b 9c c9 a0 00 00 00"}};
constexpr FnAt SITE_731[] = {{Build::steam_1_0_145, 0x35c079d, "4e 89 9c c9 a0 00 00 00"}};
constexpr FnAt SITE_732[] = {{Build::steam_1_0_145, 0x35c080b, "49 8b 8c f8 a0 00 00 00"}};
constexpr FnAt SITE_733[] = {{Build::steam_1_0_145, 0x35c0908, "49 89 8c f8 a0 00 00 00"}};
constexpr FnAt SITE_734[] = {{Build::steam_1_0_145, 0x35c1372, "48 8b 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_735[] = {{Build::steam_1_0_145, 0x35c139a, "4e 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_736[] = {{Build::steam_1_0_145, 0x35c1562, "48 89 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_737[] = {{Build::steam_1_0_145, 0x35c1573, "4e 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_738[] = {{Build::steam_1_0_145, 0x35c2c3e, "48 8b bc c8 a0 00 00 00"}};
constexpr FnAt SITE_739[] = {{Build::steam_1_0_145, 0x35c2e1b, "4d 8b bc d1 a0 00 00 00"}};
constexpr FnAt SITE_740[] = {{Build::steam_1_0_145, 0x35c2e51, "4d 8b b4 d1 a0 00 00 00"}};
constexpr FnAt SITE_741[] = {{Build::steam_1_0_145, 0x35c2f2b, "48 89 bc c8 a0 00 00 00"}};
constexpr FnAt SITE_742[] = {{Build::steam_1_0_145, 0x35c2f89, "4d 89 bc d1 a0 00 00 00"}};
constexpr FnAt SITE_743[] = {{Build::steam_1_0_145, 0x35c327a, "4e 8b a4 fa a0 00 00 00"}};
constexpr FnAt SITE_744[] = {{Build::steam_1_0_145, 0x35c34e0, "4d 89 b4 d1 a0 00 00 00"}};
constexpr FnAt SITE_745[] = {{Build::steam_1_0_145, 0x35c34f2, "4e 89 a4 c2 a0 00 00 00"}};
constexpr FnAt SITE_746[] = {{Build::steam_1_0_145, 0x35c3ca3, "48 8b 84 ca a0 00 00 00"}};
constexpr FnAt SITE_747[] = {{Build::steam_1_0_145, 0x35c3d47, "48 89 84 ca a0 00 00 00"}};
constexpr FnAt SITE_748[] = {{Build::steam_1_0_145, 0x35c4051, "4c 8b b4 f8 a0 00 00 00"}};
constexpr FnAt SITE_749[] = {{Build::steam_1_0_145, 0x35c40a0, "4c 89 b4 f8 a0 00 00 00"}};
constexpr FnAt SITE_750[] = {{Build::steam_1_0_145, 0x35c458a, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_751[] = {{Build::steam_1_0_145, 0x35c4600, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_752[] = {{Build::steam_1_0_145, 0x35c5e7b, "48 8b 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_753[] = {{Build::steam_1_0_145, 0x35c5f1d, "4b 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_754[] = {{Build::steam_1_0_145, 0x35c5fb0, "48 89 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_755[] = {{Build::steam_1_0_145, 0x35c5fbd, "4b 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_756[] = {{Build::steam_1_0_145, 0x35c6a8b, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_757[] = {{Build::steam_1_0_145, 0x35c6aac, "48 8b 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_758[] = {{Build::steam_1_0_145, 0x35c6b40, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_759[] = {{Build::steam_1_0_145, 0x35c6b72, "4a 8b 84 f9 a0 00 00 00"}};
constexpr FnAt SITE_760[] = {{Build::steam_1_0_145, 0x35c6bc0, "4a 89 84 f9 a0 00 00 00"}};
constexpr FnAt SITE_761[] = {{Build::steam_1_0_145, 0x35c6d1e, "48 89 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_762[] = {{Build::steam_1_0_145, 0x35c7bfa, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_763[] = {{Build::steam_1_0_145, 0x35c7ce9, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_764[] = {{Build::steam_1_0_145, 0x35c7d4b, "49 8b 94 f0 a0 00 00 00"}};
constexpr FnAt SITE_765[] = {{Build::steam_1_0_145, 0x35c7da0, "49 89 94 f0 a0 00 00 00"}};
constexpr FnAt SITE_766[] = {{Build::steam_1_0_145, 0x35c9558, "48 8b bc c8 a0 00 00 00"}};
constexpr FnAt SITE_767[] = {{Build::steam_1_0_145, 0x35c95a0, "48 89 bc c8 a0 00 00 00"}};
constexpr FnAt SITE_768[] = {{Build::steam_1_0_145, 0x35c95ba, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_769[] = {{Build::steam_1_0_145, 0x35c9610, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_770[] = {{Build::steam_1_0_145, 0x35c9cc3, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_771[] = {{Build::steam_1_0_145, 0x35c9da9, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_772[] = {{Build::steam_1_0_145, 0x35cb416, "4a 8b ac d8 a0 00 00 00"}};
constexpr FnAt SITE_773[] = {{Build::steam_1_0_145, 0x35cb549, "4a 89 ac d8 a0 00 00 00"}};
constexpr FnAt SITE_774[] = {{Build::steam_1_0_145, 0x35cc0a6, "4a 8b 94 e0 a0 00 00 00"}};
constexpr FnAt SITE_775[] = {{Build::steam_1_0_145, 0x35cc1e3, "4a 89 94 e0 a0 00 00 00"}};
constexpr FnAt SITE_776[] = {{Build::steam_1_0_145, 0x35cc8be, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_777[] = {{Build::steam_1_0_145, 0x35cc959, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_778[] = {{Build::steam_1_0_145, 0x35ccb9e, "48 8b 94 e8 a0 00 00 00"}};
constexpr FnAt SITE_779[] = {{Build::steam_1_0_145, 0x35ccd19, "48 89 94 e8 a0 00 00 00"}};
constexpr FnAt SITE_780[] = {{Build::steam_1_0_145, 0x360b606, "4b 8b 84 da a0 00 00 00"}};
constexpr FnAt SITE_781[] = {{Build::steam_1_0_145, 0x360b621, "4d 8b 9c d2 a0 00 00 00"}};
constexpr FnAt SITE_782[] = {{Build::steam_1_0_145, 0x360b759, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_783[] = {{Build::steam_1_0_145, 0x360b7b5, "4b 89 84 da a0 00 00 00"}};
constexpr FnAt SITE_784[] = {{Build::steam_1_0_145, 0x360b81a, "4d 89 9c d2 a0 00 00 00"}};
constexpr FnAt SITE_785[] = {{Build::steam_1_0_145, 0x360b841, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_786[] = {{Build::steam_1_0_145, 0x360c61b, "4e 8b ac f0 a0 00 00 00"}};
constexpr FnAt SITE_787[] = {{Build::steam_1_0_145, 0x360cb95, "4e 8b 84 f0 a0 00 00 00"}};
constexpr FnAt SITE_788[] = {{Build::steam_1_0_145, 0x360cc39, "4e 89 84 f0 a0 00 00 00"}};
constexpr FnAt SITE_789[] = {{Build::steam_1_0_145, 0x360cc46, "4e 89 ac f0 a0 00 00 00"}};
constexpr FnAt SITE_790[] = {{Build::steam_1_0_145, 0x360ceb6, "48 8b bc c1 a0 00 00 00"}};
constexpr FnAt SITE_791[] = {{Build::steam_1_0_145, 0x360d1a5, "48 89 bc c1 a0 00 00 00"}};
constexpr FnAt SITE_792[] = {{Build::steam_1_0_145, 0x361001f, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_793[] = {{Build::steam_1_0_145, 0x3610070, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_794[] = {{Build::steam_1_0_145, 0x36100c0, "4e 89 84 ca a0 00 00 00"}};
constexpr FnAt SITE_795[] = {{Build::steam_1_0_145, 0x361010a, "4e 8b 84 ca a0 00 00 00"}};
constexpr FnAt SITE_796[] = {{Build::steam_1_0_145, 0x3610952, "49 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_797[] = {{Build::steam_1_0_145, 0x3610aff, "49 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_798[] = {{Build::steam_1_0_145, 0x3619b67, "4e 8b 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_799[] = {{Build::steam_1_0_145, 0x3619c1e, "4b 8b bc da a0 00 00 00"}};
constexpr FnAt SITE_800[] = {{Build::steam_1_0_145, 0x3619c70, "4b 89 bc da a0 00 00 00"}};
constexpr FnAt SITE_801[] = {{Build::steam_1_0_145, 0x3619ce7, "4e 89 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_802[] = {{Build::steam_1_0_145, 0x361f1f8, "4e 8b 94 df a0 00 00 00"}};
constexpr FnAt SITE_803[] = {{Build::steam_1_0_145, 0x361f2b5, "4e 89 94 df a0 00 00 00"}};
constexpr FnAt SITE_804[] = {{Build::steam_1_0_145, 0x361f35f, "4c 89 9c c1 a0 00 00 00"}};
constexpr FnAt SITE_805[] = {{Build::steam_1_0_145, 0x361f3fb, "4c 8b ac c1 a0 00 00 00"}};
constexpr FnAt SITE_806[] = {{Build::steam_1_0_145, 0x361f444, "4a 8b 84 c9 a0 00 00 00"}};
constexpr FnAt SITE_807[] = {{Build::steam_1_0_145, 0x361f4c1, "4b 8b 9c c2 a0 00 00 00"}};
constexpr FnAt SITE_808[] = {{Build::steam_1_0_145, 0x361f5d5, "4c 89 ac c1 a0 00 00 00"}};
constexpr FnAt SITE_809[] = {{Build::steam_1_0_145, 0x361f5e6, "4a 89 84 c9 a0 00 00 00"}};
constexpr FnAt SITE_810[] = {{Build::steam_1_0_145, 0x361f7b5, "4c 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_811[] = {{Build::steam_1_0_145, 0x361f9b9, "4c 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_812[] = {{Build::steam_1_0_145, 0x361f9f1, "4c 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_813[] = {{Build::steam_1_0_145, 0x361fad5, "4c 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_814[] = {{Build::steam_1_0_145, 0x361fb42, "4c 8b 9c c1 a0 00 00 00"}};
constexpr FnAt SITE_815[] = {{Build::steam_1_0_145, 0x361fbbe, "4b 89 9c c2 a0 00 00 00"}};
constexpr FnAt SITE_816[] = {{Build::steam_1_0_145, 0x3622cd4, "4c 8b 9c ca a0 00 00 00"}};
constexpr FnAt SITE_817[] = {{Build::steam_1_0_145, 0x3623251, "4a 8b 94 d8 a0 00 00 00"}};
constexpr FnAt SITE_818[] = {{Build::steam_1_0_145, 0x3623423, "49 8b ac c5 a0 00 00 00"}};
constexpr FnAt SITE_819[] = {{Build::steam_1_0_145, 0x362362e, "4a 89 94 d8 a0 00 00 00"}};
constexpr FnAt SITE_820[] = {{Build::steam_1_0_145, 0x3623737, "49 89 ac c5 a0 00 00 00"}};
constexpr FnAt SITE_821[] = {{Build::steam_1_0_145, 0x3623ce0, "4d 8b 9c cd a0 00 00 00"}};
constexpr FnAt SITE_822[] = {{Build::steam_1_0_145, 0x3623f17, "4c 8b a4 cf a0 00 00 00"}};
constexpr FnAt SITE_823[] = {{Build::steam_1_0_145, 0x3623f7e, "4d 8b bc cb a0 00 00 00"}};
constexpr FnAt SITE_824[] = {{Build::steam_1_0_145, 0x3623fe1, "4d 89 9c cd a0 00 00 00"}};
constexpr FnAt SITE_825[] = {{Build::steam_1_0_145, 0x3624088, "4c 89 a4 cf a0 00 00 00"}};
constexpr FnAt SITE_826[] = {{Build::steam_1_0_145, 0x36240fc, "4d 89 bc cb a0 00 00 00"}};
constexpr FnAt SITE_827[] = {{Build::steam_1_0_145, 0x36241e3, "4f 8b 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_828[] = {{Build::steam_1_0_145, 0x362425d, "4d 8b b4 d2 a0 00 00 00"}};
constexpr FnAt SITE_829[] = {{Build::steam_1_0_145, 0x3624415, "4f 89 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_830[] = {{Build::steam_1_0_145, 0x3624422, "4d 89 b4 d2 a0 00 00 00"}};
constexpr FnAt SITE_831[] = {{Build::steam_1_0_145, 0x3624626, "4f 8b 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_832[] = {{Build::steam_1_0_145, 0x36246d9, "4f 89 8c c2 a0 00 00 00"}};
constexpr FnAt SITE_833[] = {{Build::steam_1_0_145, 0x3624b33, "4c 89 9c ca a0 00 00 00"}};
constexpr FnAt SITE_834[] = {{Build::steam_1_0_145, 0x3624c3e, "4c 8b a4 f8 a0 00 00 00"}};
constexpr FnAt SITE_835[] = {{Build::steam_1_0_145, 0x362517f, "4c 89 a4 f8 a0 00 00 00"}};
constexpr FnAt SITE_836[] = {{Build::steam_1_0_145, 0x3625f31, "4b 89 b4 c1 a0 00 00 00"}};
constexpr FnAt SITE_837[] = {{Build::steam_1_0_145, 0x3625f73, "4b 8b b4 c1 a0 00 00 00"}};
constexpr FnAt SITE_838[] = {{Build::steam_1_0_145, 0x36261f9, "4c 8b 84 d8 a0 00 00 00"}};
constexpr FnAt SITE_839[] = {{Build::steam_1_0_145, 0x3626319, "4c 89 84 d8 a0 00 00 00"}};
constexpr FnAt SITE_840[] = {{Build::steam_1_0_145, 0x362c3e6, "4f 8b bc ca a0 00 00 00"}};
constexpr FnAt SITE_841[] = {{Build::steam_1_0_145, 0x362c4a8, "4f 89 bc ca a0 00 00 00"}};
constexpr FnAt SITE_842[] = {{Build::steam_1_0_145, 0x362d732, "4d 8b 9c c0 a0 00 00 00"}};
constexpr FnAt SITE_843[] = {{Build::steam_1_0_145, 0x362d792, "4d 89 9c c0 a0 00 00 00"}};
constexpr FnAt SITE_844[] = {{Build::steam_1_0_145, 0x362ed43, "4d 8b 9c d0 a0 00 00 00"}};
constexpr FnAt SITE_845[] = {{Build::steam_1_0_145, 0x362eef9, "4d 89 9c d0 a0 00 00 00"}};
constexpr FnAt SITE_846[] = {{Build::steam_1_0_145, 0x362f72d, "4b 8b 9c d3 a0 00 00 00"}};
constexpr FnAt SITE_847[] = {{Build::steam_1_0_145, 0x362f7bb, "4b 89 9c d3 a0 00 00 00"}};
constexpr FnAt SITE_848[] = {{Build::steam_1_0_145, 0x36385a8, "48 8b 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_849[] = {{Build::steam_1_0_145, 0x36385f0, "48 89 94 c1 a0 00 00 00"}};
constexpr FnAt SITE_850[] = {{Build::steam_1_0_145, 0x36388c4, "4d 8b 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_851[] = {{Build::steam_1_0_145, 0x3638910, "4d 89 8c d0 a0 00 00 00"}};
constexpr FnAt SITE_852[] = {{Build::steam_1_0_145, 0x3638ec8, "4f 8b 94 cb a0 00 00 00"}};
constexpr FnAt SITE_853[] = {{Build::steam_1_0_145, 0x3638f10, "4f 89 94 cb a0 00 00 00"}};
constexpr FnAt SITE_854[] = {{Build::steam_1_0_145, 0x3639efa, "4c 8b 94 d0 a0 00 00 00"}};
constexpr FnAt SITE_855[] = {{Build::steam_1_0_145, 0x3639fde, "4c 89 94 d0 a0 00 00 00"}};
constexpr FnAt SITE_856[] = {{Build::steam_1_0_145, 0x363c02a, "4c 8b 94 d0 a0 00 00 00"}};
constexpr FnAt SITE_857[] = {{Build::steam_1_0_145, 0x363c10e, "4c 89 94 d0 a0 00 00 00"}};
constexpr FnAt SITE_858[] = {{Build::steam_1_0_145, 0x3641137, "4c 8b 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_859[] = {{Build::steam_1_0_145, 0x36411f5, "4c 89 84 d1 a0 00 00 00"}};
constexpr FnAt SITE_860[] = {{Build::steam_1_0_145, 0x3647de7, "4c 8b a4 c1 a0 00 00 00"}};
constexpr FnAt SITE_861[] = {{Build::steam_1_0_145, 0x3647eb4, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_862[] = {{Build::steam_1_0_145, 0x3647edb, "48 8b 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_863[] = {{Build::steam_1_0_145, 0x3647f7d, "48 89 94 c8 a0 00 00 00"}};
constexpr FnAt SITE_864[] = {{Build::steam_1_0_145, 0x364813b, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_865[] = {{Build::steam_1_0_145, 0x3648678, "4c 89 a4 c1 a0 00 00 00"}};
constexpr FnAt SITE_866[] = {{Build::steam_1_0_145, 0x364c302, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_867[] = {{Build::steam_1_0_145, 0x364c33d, "4c 8b 94 ca a0 00 00 00"}};
constexpr FnAt SITE_868[] = {{Build::steam_1_0_145, 0x364c3e9, "4c 89 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_869[] = {{Build::steam_1_0_145, 0x364c459, "4c 89 94 ca a0 00 00 00"}};
constexpr FnAt SITE_870[] = {{Build::steam_1_0_145, 0x37647ed, "4c 8b b4 c1 a0 00 00 00"}};
constexpr FnAt SITE_871[] = {{Build::steam_1_0_145, 0x3764ae9, "4c 89 b4 c1 a0 00 00 00"}};
constexpr FnAt SITE_872[] = {{Build::steam_1_0_145, 0x3766ca3, "4c 8b 94 ca a0 00 00 00"}};
constexpr FnAt SITE_873[] = {{Build::steam_1_0_145, 0x3767b2f, "4c 89 94 ca a0 00 00 00"}};
constexpr FnAt SITE_874[] = {{Build::steam_1_0_145, 0x3789daf, "4c 8b 8c c1 a0 00 00 00"}};
constexpr FnAt SITE_875[] = {{Build::steam_1_0_145, 0x378a18b, "4c 89 8c c1 a0 00 00 00"}};

constexpr Accessor CACHE_SITES[] = {
    {.site = "Game_CameraFixedInstance_Update+0xef", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_0}},
    {.site = "Game_CameraFixedInstance_Update+0x144", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_1}},
    {.site = "Game_CameraHelicopterInstance_UpdateSpawnSceneAndFollowTarget+0x526", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_2}},
    {.site = "Game_CameraHelicopterInstance_UpdateSpawnSceneAndFollowTarget+0x580", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_3}},
    {.site = "Game_CameraHelicopterInstance_UpdateSpawnSceneAndFollowTarget+0x6c8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_4}},
    {.site = "Game_CameraHelicopterInstance_UpdateSpawnSceneAndFollowTarget+0x714", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_5}},
    {.site = "Car_Visual_UpdateRenderState+0x1c4c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_6}},
    {.site = "Car_Visual_UpdateRenderState+0x1c9e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_7}},
    {.site = "Game_PitStopLogic_StateJobComplete+0x353", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_8}},
    {.site = "Game_PitStopLogic_StateJobComplete+0x3a0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_9}},
    {.site = "Game_PitStopLogic_StateJobComplete+0x3e4", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_10}},
    {.site = "Game_PitStopLogic_StateJobComplete+0x470", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_11}},
    {.site = "Game_PitwallPeopleScene_Update+0x1bc", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_12}},
    {.site = "Game_PitwallPeopleScene_Update+0x47b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_13}},
    {.site = "Game_TimingBoard_WaitUpdateJob+0x4d7", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_14}},
    {.site = "Game_TimingBoard_WaitUpdateJob+0x687", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_15}},
    {.site = "Ai_BehaviourRace_Evaluate+0x59", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_16}},
    {.site = "Ai_BehaviourRace_Evaluate+0xeb1", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_17}},
    {.site = "Ai_BehaviourRecovery_GetWeight+0x1a2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_18}},
    {.site = "Ai_BehaviourRecovery_GetWeight+0x4e0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_19}},
    {.site = "Ai_Unk_1406427e0+0x6e4", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_20}},
    {.site = "Ai_Unk_1406427e0+0x77e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_21}},
    {.site = "Ai_Unk_1406427e0+0x158c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_22}},
    {.site = "Ai_Unk_1406427e0+0x160f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_23}},
    {.site = "Ai_Unk_1406427e0+0x1cf2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_24}},
    {.site = "Ai_Unk_1406427e0+0x1d40", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_25}},
    {.site = "Ai_Unk_1406427e0+0x1e26", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_26}},
    {.site = "Ai_Unk_1406427e0+0x1e33", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_27}},
    {.site = "Ne_BehaviourTestSwerve_VSlot4+0x4b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_28}},
    {.site = "Ne_BehaviourTestSwerve_VSlot4+0x336", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_29}},
    {.site = "Ai_Unk_140659cc0+0x4a2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_30}},
    {.site = "Ai_Unk_140659cc0+0x515", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_31}},
    {.site = "Game_CinematicPitStop_HandleEvent+0x1e8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_32}},
    {.site = "Game_CinematicPitStop_HandleEvent+0x267", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_33}},
    {.site = "Game_Camera_PostTargetCameraStateMessage+0x81", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_34}},
    {.site = "Game_Camera_PostTargetCameraStateMessage+0x1e5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_35}},
    {.site = "Ne_AdaptiveAISystem_Update_ClassifyCarsByGapSetAiScale+0x53c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_36}},
    {.site = "Ne_AdaptiveAISystem_Update_ClassifyCarsByGapSetAiScale+0x932", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_37}},
    {.site = "Ai_CannedEvents_Update+0x8c3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_38}},
    {.site = "Ai_CannedEvents_Update+0xbc3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_39}},
    {.site = "Ai_CannedEvents_Update+0x1251", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_40}},
    {.site = "Ai_CannedEvents_Update+0x127a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_41}},
    {.site = "Ai_CannedEvents_Update+0x1310", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_42}},
    {.site = "Ai_CannedEvents_Update+0x1440", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_43}},
    {.site = "Car_AttributesSystem_VSlot25+0x23b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_44}},
    {.site = "Car_AttributesSystem_VSlot25+0x4df", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_45}},
    {.site = "helper cache 0x140aa006c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_46}},
    {.site = "helper cache 0x140aa00e5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_47}},
    {.site = "helper cache 0x140aa050b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_48}},
    {.site = "helper cache 0x140aa0575", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_49}},
    {.site = "Sess_FormationLap_CacheVehicleOnMsg+0x73", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_50}},
    {.site = "Sess_FormationLap_CacheVehicleOnMsg+0x12e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_51}},
    {.site = "helper cache 0x140e2905f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_52}},
    {.site = "helper cache 0x140e29170", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_53}},
    {.site = "helper cache 0x141033a68", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_54}},
    {.site = "helper cache 0x141033abf", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_55}},
    {.site = "helper cache 0x141033bd5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_56}},
    {.site = "helper cache 0x141033c95", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_57}},
    {.site = "helper cache 0x141033df5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_58}},
    {.site = "helper cache 0x141034036", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_59}},
    {.site = "helper cache 0x141034092", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_60}},
    {.site = "helper cache 0x141034416", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_61}},
    {.site = "helper cache 0x1410344dd", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_62}},
    {.site = "helper cache 0x141034878", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_63}},
    {.site = "helper cache 0x141034951", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_64}},
    {.site = "helper cache 0x141034b7d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_65}},
    {.site = "helper cache 0x141034d5b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_66}},
    {.site = "helper cache 0x141035f9f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_67}},
    {.site = "helper cache 0x141036059", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_68}},
    {.site = "Ai_IReplayRecordable_ApplyInstanceSetEntry+0x67", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_69}},
    {.site = "Ai_IReplayRecordable_ApplyInstanceSetEntry+0x3a9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_70}},
    {.site = "helper cache 0x14103b6cf", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_71}},
    {.site = "helper cache 0x14103b775", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_72}},
    {.site = "Game_DynamicObjective_Activate+0xa1", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_73}},
    {.site = "Game_DynamicObjective_Activate+0x427", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_74}},
    {.site = "Game_PlayerDriverStatisticsSettings_VSlot29+0xa8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_75}},
    {.site = "Game_PlayerDriverStatisticsSettings_VSlot29+0x16b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_76}},
    {.site = "helper cache 0x141169d9a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_77}},
    {.site = "helper cache 0x141169e05", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_78}},
    {.site = "Game_DynamicObjective_TriggerRelevance+0x6b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_79}},
    {.site = "Game_DynamicObjective_TriggerRelevance+0x209", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_80}},
    {.site = "Game_DynamicObjective_ScheduleTriggerTimes+0x65", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_81}},
    {.site = "Game_DynamicObjective_ScheduleTriggerTimes+0x2d6", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_82}},
    {.site = "helper cache 0x14117f269", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_83}},
    {.site = "helper cache 0x14117f358", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_84}},
    {.site = "Ne_StaticDtor_14117f030+0x22", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_85}},
    {.site = "Ne_StaticDtor_14117f030+0x95", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_86}},
    {.site = "helper cache 0x14117fbd6", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_87}},
    {.site = "helper cache 0x14118006e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_88}},
    {.site = "helper cache 0x141180d2a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_89}},
    {.site = "helper cache 0x141180db5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_90}},
    {.site = "Game_DynObjective_SubscribeLifecycleMessages+0x6ef", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_91}},
    {.site = "Game_DynObjective_SubscribeLifecycleMessages+0x775", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_92}},
    {.site = "helper cache 0x141182833", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_93}},
    {.site = "helper cache 0x1411828c5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_94}},
    {.site = "Game_FuelRelevanceCriterion_Update+0x95", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_95}},
    {.site = "Game_FuelRelevanceCriterion_Update+0x280", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_96}},
    {.site = "Game_FuelRelevanceCriterion_Update+0x3dd", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_97}},
    {.site = "Game_FuelRelevanceCriterion_Update+0x500", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_98}},
    {.site = "Game_GearboxRelevanceCriterion_Update+0x50", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_99}},
    {.site = "Game_GearboxRelevanceCriterion_Update+0x13e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_100}},
    {.site = "Game_GearboxRelevanceCriterion_Update+0x396", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_101}},
    {.site = "Game_GearboxRelevanceCriterion_Update+0x3a3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_102}},
    {.site = "Game_StaticDtor_GearboxRelevanceCriterion_SubscribeStartLightsCo+0x47", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_103}},
    {.site = "Game_StaticDtor_GearboxRelevanceCriterion_SubscribeStartLightsCo+0xd4", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_104}},
    {.site = "Game_GearboxRelevanceCriterion_Update_2+0x50", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_105}},
    {.site = "Game_GearboxRelevanceCriterion_Update_2+0x13e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_106}},
    {.site = "Game_GearboxRelevanceCriterion_Update_2+0x396", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_107}},
    {.site = "Game_GearboxRelevanceCriterion_Update_2+0x3a3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_108}},
    {.site = "Game_StaticDtor_GearboxRelevanceCriterion_SubscribeSta_1411850f0+0x47", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_109}},
    {.site = "Game_StaticDtor_GearboxRelevanceCriterion_SubscribeSta_1411850f0+0xd4", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_110}},
    {.site = "helper cache 0x141185bfa", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_111}},
    {.site = "helper cache 0x1411862b2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_112}},
    {.site = "helper cache 0x141186c9d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_113}},
    {.site = "helper cache 0x141186d15", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_114}},
    {.site = "helper cache 0x141186e7d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_115}},
    {.site = "helper cache 0x141186ef5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_116}},
    {.site = "helper cache 0x14118705d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_117}},
    {.site = "helper cache 0x1411870d5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_118}},
    {.site = "Game_TyreWearRelevanceCriterion_Update+0x61", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_119}},
    {.site = "Game_TyreWearRelevanceCriterion_Update+0x3d2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_120}},
    {.site = "Game_DynObjCriterion_PushEventValue+0x3d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_121}},
    {.site = "Game_DynObjCriterion_PushEventValue+0x1f9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_122}},
    {.site = "Game_DynObjectiveSub_BindStatListeners_189c40+0x6ef", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_123}},
    {.site = "Game_DynObjectiveSub_BindStatListeners_189c40+0x775", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_124}},
    {.site = "helper cache 0x14118afb3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_125}},
    {.site = "helper cache 0x14118b045", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_126}},
    {.site = "Game_FuelRelevanceCriterion_Update_2+0x95", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_127}},
    {.site = "Game_FuelRelevanceCriterion_Update_2+0x290", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_128}},
    {.site = "Game_FuelRelevanceCriterion_Update_2+0x3ed", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_129}},
    {.site = "Game_FuelRelevanceCriterion_Update_2+0x51b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_130}},
    {.site = "helper cache 0x14118cd12", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_131}},
    {.site = "helper cache 0x14118ce28", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_132}},
    {.site = "helper cache 0x14118d45c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_133}},
    {.site = "helper cache 0x14118d4c5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_134}},
    {.site = "helper cache 0x14118d52c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_135}},
    {.site = "helper cache 0x14118d595", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_136}},
    {.site = "helper cache 0x14118dbc3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_137}},
    {.site = "helper cache 0x14118dcd9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_138}},
    {.site = "Game_DynObjective_RefreshVehicleStat_14118dc70+0x5f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_139}},
    {.site = "Game_DynObjective_RefreshVehicleStat_14118dc70+0xc5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_140}},
    {.site = "Game_DynObjective_RefreshVehicleStat+0x5f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_141}},
    {.site = "Game_DynObjective_RefreshVehicleStat+0xc5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_142}},
    {.site = "Game_DynObjDefendPosition_Update+0x4f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_143}},
    {.site = "Game_DynObjDefendPosition_Update+0x4ce", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_144}},
    {.site = "Game_DynObjDefendPosition_AccumulateTime+0x3c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_145}},
    {.site = "Game_DynObjDefendPosition_AccumulateTime+0x13c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_146}},
    {.site = "Game_DynObjDefendPosition_AccumulateTime+0x3b3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_147}},
    {.site = "Game_DynObjDefendPosition_AccumulateTime+0x3ce", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_148}},
    {.site = "Game_DynObjDefendPosition_ResetRival+0x27", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_149}},
    {.site = "Game_DynObjDefendPosition_ResetRival+0x2ea", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_150}},
    {.site = "Game_DynObjDefendPosition_ResetRival2+0x27", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_151}},
    {.site = "Game_DynObjDefendPosition_ResetRival2+0x2ea", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_152}},
    {.site = "Ne_StaticDtor_141195610+0x19", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_153}},
    {.site = "Ne_StaticDtor_141195610+0x85", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_154}},
    {.site = "Game_FuelDynamicObjective_Activate+0x2ce", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_155}},
    {.site = "Game_FuelDynamicObjective_Activate+0x45e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_156}},
    {.site = "Game_FuelDynamicObjective_Activate_2+0x2b8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_157}},
    {.site = "Game_FuelDynamicObjective_Activate_2+0x488", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_158}},
    {.site = "helper cache 0x14119b843", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_159}},
    {.site = "helper cache 0x14119b861", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_160}},
    {.site = "helper cache 0x14119b929", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_161}},
    {.site = "helper cache 0x14119b93e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_162}},
    {.site = "Game_StaticDtor_Objective_SubscribeOvertakePitLane_19b5c0+0x46", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_163}},
    {.site = "Game_StaticDtor_Objective_SubscribeOvertakePitLane_19b5c0+0xd2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_164}},
    {.site = "Game_Recommendation_TriggerForVehicle+0x7e7", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_165}},
    {.site = "Game_Recommendation_TriggerForVehicle+0xa09", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_166}},
    {.site = "Game_Collect_SortedEntriesForVehicleKey+0x29b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_167}},
    {.site = "Game_Collect_SortedEntriesForVehicleKey+0x353", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_168}},
    {.site = "helper cache 0x1412fd515", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_169}},
    {.site = "helper cache 0x1412fd5a0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_170}},
    {.site = "helper cache 0x1412fe2b8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_171}},
    {.site = "helper cache 0x1412fe484", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_172}},
    {.site = "helper cache 0x14130803b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_173}},
    {.site = "helper cache 0x141308224", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_174}},
    {.site = "helper cache 0x1413ac916", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_175}},
    {.site = "helper cache 0x1413ac970", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_176}},
    {.site = "helper cache 0x1413bcdb3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_177}},
    {.site = "helper cache 0x1413bcf5a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_178}},
    {.site = "helper cache 0x1413bd094", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_179}},
    {.site = "helper cache 0x1413bd135", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_180}},
    {.site = "helper cache 0x1413bff49", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_181}},
    {.site = "helper cache 0x1413c020e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_182}},
    {.site = "helper cache 0x1413c0c61", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_183}},
    {.site = "helper cache 0x1413c0cc5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_184}},
    {.site = "helper cache 0x1413c1c28", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_185}},
    {.site = "helper cache 0x1413c1c54", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_186}},
    {.site = "helper cache 0x1413c1cd9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_187}},
    {.site = "helper cache 0x1413c1f0e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_188}},
    {.site = "Game_CrowdExcitement_IsVehicleStateOne+0x13", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_189}},
    {.site = "Game_CrowdExcitement_IsVehicleStateOne+0xc6", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_190}},
    {.site = "Game_CrowdExcitement_IsVehicleStateOne+0xd9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_191}},
    {.site = "Game_CrowdExcitement_IsVehicleStateOne+0x13a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_192}},
    {.site = "Ne_Hud_LapEvent_ShowFastestLapMessage+0x85", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_193}},
    {.site = "Ne_Hud_LapEvent_ShowFastestLapMessage+0x471", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_194}},
    {.site = "Hud_DynamicDialVm_Update+0x2ca0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_195}},
    {.site = "Hud_DynamicDialVm_Update+0x3299", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_196}},
    {.site = "Hud_RaceStartClutchPrompt_Update+0x5a6", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_197}},
    {.site = "Hud_RaceStartClutchPrompt_Update+0xa5c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_198}},
    {.site = "Hud_PitStartClutchPrompt_Update+0x4e9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_199}},
    {.site = "Hud_PitStartClutchPrompt_Update+0x62a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_200}},
    {.site = "Hud_PitStartClutchPrompt_Update+0x97a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_201}},
    {.site = "Hud_PitStartClutchPrompt_Update+0xbb8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_202}},
    {.site = "Hud_VMHudDriverStandingsPillsStoryRaceHelper_UpdatePills+0x19e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_203}},
    {.site = "Hud_VMHudDriverStandingsPillsStoryRaceHelper_UpdatePills+0x37b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_204}},
    {.site = "Game_Mfd_FuelLaps_UpdateText+0x6b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_205}},
    {.site = "Game_Mfd_FuelLaps_UpdateText+0x143", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_206}},
    {.site = "Game_Mfd_FuelLaps_UpdateText+0x562", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_207}},
    {.site = "Game_Mfd_FuelLaps_UpdateText+0x56f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_208}},
    {.site = "Ui_TimingPill_GetTargetComparison+0x501", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_209}},
    {.site = "Ui_TimingPill_GetTargetComparison+0x6a9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_210}},
    {.site = "helper cache 0x1418d2766", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_211}},
    {.site = "helper cache 0x1418d3085", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_212}},
    {.site = "Game_DrlInstance_ShouldDraw+0x9a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_213}},
    {.site = "Game_DrlInstance_ShouldDraw+0x173", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_214}},
    {.site = "Game_DRLSystem_Update+0xd6a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_215}},
    {.site = "Game_DRLSystem_Update+0xf2c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_216}},
    {.site = "Game_DRLSystem_Update+0xfe5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_217}},
    {.site = "Game_DRLSystem_Update+0x12a6", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_218}},
    {.site = "Game_DRLSystem_Update+0x1f9a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_219}},
    {.site = "Game_DRLSystem_Update+0x1fa7", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_220}},
    {.site = "Game_Ers_OverrideModeSystem_Update+0x6c5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_221}},
    {.site = "Game_Ers_OverrideModeSystem_Update+0x8d0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_222}},
    {.site = "helper cache 0x142526694", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_223}},
    {.site = "helper cache 0x14252676b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_224}},
    {.site = "helper cache 0x1425268f1", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_225}},
    {.site = "helper cache 0x142526962", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_226}},
    {.site = "Game_PassiveObjective_UpdateProgressRangeTimer+0x24", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_227}},
    {.site = "Game_PassiveObjective_UpdateProgressRangeTimer+0x177", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_228}},
    {.site = "Game_PassiveObjective_UpdateFlagsAndPostComplete+0x4d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_229}},
    {.site = "Game_PassiveObjective_UpdateFlagsAndPostComplete+0x303", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_230}},
    {.site = "Game_PassiveObjective_UpdateProgressPointComplete+0x52", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_231}},
    {.site = "Game_PassiveObjective_UpdateProgressPointComplete+0x298", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_232}},
    {.site = "Game_VehicleAbsThresholdTimer_Update+0x11", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_233}},
    {.site = "Game_VehicleAbsThresholdTimer_Update+0xa5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_234}},
    {.site = "Game_PitLaneMarker_Update+0x42", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_235}},
    {.site = "Game_PitLaneMarker_Update+0x1fe", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_236}},
    {.site = "Sess_RaceEvent_DisplayHudMessages+0x8b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_237}},
    {.site = "Sess_RaceEvent_DisplayHudMessages+0x229", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_238}},
    {.site = "Sess_RaceEvent_DisplayHudMessages+0x442", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_239}},
    {.site = "Sess_RaceEvent_DisplayHudMessages+0x4d9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_240}},
    {.site = "Game_Engineer_TickSafetyCarMessageTimer+0x161", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_241}},
    {.site = "Game_Engineer_TickSafetyCarMessageTimer+0x209", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_242}},
    {.site = "Game_Engineer_OnSafetyCarMessage+0x3f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_243}},
    {.site = "Game_Engineer_OnSafetyCarMessage+0x13e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_244}},
    {.site = "Game_Engineer_OnSafetyCarMessage+0xd1d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_245}},
    {.site = "Game_Engineer_OnSafetyCarMessage+0xe80", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_246}},
    {.site = "Game_Engineer_BuildSafetyCarReasonText+0xef", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_247}},
    {.site = "Game_Engineer_BuildSafetyCarReasonText+0x299", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_248}},
    {.site = "Game_PauseAvailability_Rebuild+0xb14", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_249}},
    {.site = "Game_PauseAvailability_Rebuild+0xd64", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_250}},
    {.site = "Game_PauseAvailability_Fill_SessionStateFlags+0xbbc", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_251}},
    {.site = "Game_PauseAvailability_Fill_SessionStateFlags+0xec5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_252}},
    {.site = "Game_DRS_UpdateCars+0x251", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_253}},
    {.site = "Game_DRS_UpdateCars+0x46b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_254}},
    {.site = "Game_F1DataFeedSystem_VSlot25+0xeb", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_255}},
    {.site = "Game_F1DataFeedSystem_VSlot25+0x12e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_256}},
    {.site = "Game_F1DataFeedSystem_VSlot25+0x180", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_257}},
    {.site = "Game_F1DataFeedSystem_VSlot25+0x2135", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_258}},
    {.site = "Game_Highlights_UpdateProximitySampleForCar+0x74", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_259}},
    {.site = "Game_Highlights_UpdateProximitySampleForCar+0xc0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_260}},
    {.site = "Game_Highlights_RecordPerVehicleChannelSamples+0x10e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_261}},
    {.site = "Game_Highlights_RecordPerVehicleChannelSamples+0x164", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_262}},
    {.site = "Live_StaticDtor_Subscribe_VehicleNewLap+0x23", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_263}},
    {.site = "Live_StaticDtor_Subscribe_VehicleNewLap+0xd3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_264}},
    {.site = "Game_TelemetryUdp_SyncLapData+0x320", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_265}},
    {.site = "Game_TelemetryUdp_SyncLapData+0xb0f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_266}},
    {.site = "Game_TelemetryUdp_CalcFuelRemainingLaps+0xbc", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_267}},
    {.site = "Game_TelemetryUdp_CalcFuelRemainingLaps+0x175", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_268}},
    {.site = "Sess_AuCroRuleset_UpdateGatesAndMarkers+0x42f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_269}},
    {.site = "Sess_AuCroRuleset_UpdateGatesAndMarkers+0x4ba", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_270}},
    {.site = "Sess_AuCroRuleset_UpdateGatesAndMarkers+0x55d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_271}},
    {.site = "Sess_AuCroRuleset_UpdateGatesAndMarkers+0x5f3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_272}},
    {.site = "Sess_AuCroRuleset_UpdateGatesAndMarkers+0x8df", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_273}},
    {.site = "Sess_AuCroRuleset_UpdateGatesAndMarkers+0xa4a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_274}},
    {.site = "helper cache 0x142d1b963", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_275}},
    {.site = "helper cache 0x142d1ba15", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_276}},
    {.site = "Sess_AverageSpeedChallengeRuleset_UpdateRunProgress+0x1af", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_277}},
    {.site = "Sess_AverageSpeedChallengeRuleset_UpdateRunProgress+0x2d2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_278}},
    {.site = "Sess_AverageSpeedChallengeRuleset_UpdateRunProgress+0x63f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_279}},
    {.site = "Sess_AverageSpeedChallengeRuleset_UpdateRunProgress+0x6a8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_280}},
    {.site = "Sess_ChallengeRuleset_Vt1457e7330_UpdateCheckpointProgress+0x1af", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_281}},
    {.site = "Sess_ChallengeRuleset_Vt1457e7330_UpdateCheckpointProgress+0x200", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_282}},
    {.site = "Sess_DrChaRuleset_VSlot15+0x4c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_283}},
    {.site = "Sess_DrChaRuleset_VSlot15+0x230", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_284}},
    {.site = "Sess_OvertakeChallengeRuleset_HasReachedTier+0x1a2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_285}},
    {.site = "Sess_OvertakeChallengeRuleset_HasReachedTier+0x1f0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_286}},
    {.site = "Sess_OvertakeChallengeRuleset_GetReachedTier+0x1ee", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_287}},
    {.site = "Sess_OvertakeChallengeRuleset_GetReachedTier+0x234", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_288}},
    {.site = "Sess_PursuitChallengeRuleset_CheckEndCondition+0x246", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_289}},
    {.site = "Sess_PursuitChallengeRuleset_CheckEndCondition+0x290", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_290}},
    {.site = "Sess_ChallengeRuleset_Update+0x105", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_291}},
    {.site = "Sess_ChallengeRuleset_Update+0x1f9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_292}},
    {.site = "Sess_FormationLap_Update+0x12b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_293}},
    {.site = "Sess_FormationLap_Update+0x463", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_294}},
    {.site = "Sess_InGameRace_Update+0x565", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_295}},
    {.site = "Sess_InGameRace_Update+0x5b0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_296}},
    {.site = "Ne_TrackStatState_UpdateRangeStatesPerIndex+0xf8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_297}},
    {.site = "Ne_TrackStatState_UpdateRangeStatesPerIndex+0x149", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_298}},
    {.site = "Ne_TrackStatState_UpdateRangeStatesPerIndex+0x2c8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_299}},
    {.site = "Ne_TrackStatState_UpdateRangeStatesPerIndex+0x614", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_300}},
    {.site = "Sess_Tyre_ShowFittedSet+0x15f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_301}},
    {.site = "Sess_Tyre_ShowFittedSet+0x369", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_302}},
    {.site = "Game_AutoResetToTrack_StartTimer+0x336", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_303}},
    {.site = "Game_AutoResetToTrack_StartTimer+0x6dd", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_304}},
    {.site = "Game_AutoResetToTrack_StartTimer+0xf4c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_305}},
    {.site = "Game_AutoResetToTrack_StartTimer+0xfc0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_306}},
    {.site = "Game_AutoResetToTrack_Teleport+0xe0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_307}},
    {.site = "Game_AutoResetToTrack_Teleport+0x585", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_308}},
    {.site = "Sess_SafetyCar_OnLapChanged+0x62d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_309}},
    {.site = "Sess_SafetyCar_OnLapChanged+0x69e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_310}},
    {.site = "Sess_SafetyCar_OnLapChanged+0x14e1", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_311}},
    {.site = "Sess_SafetyCar_OnLapChanged+0x154a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_312}},
    {.site = "Sess_Get_CarDriverName+0x3a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_313}},
    {.site = "Sess_Get_CarDriverName+0xe5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_314}},
    {.site = "Sess_RaceState_VehicleHasNamedEntry+0x3f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_315}},
    {.site = "Sess_RaceState_VehicleHasNamedEntry+0x129", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_316}},
    {.site = "Sess_Race_IsVehicleOutOrCriticallyDamaged+0xe", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_317}},
    {.site = "Sess_Race_IsVehicleOutOrCriticallyDamaged+0xe5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_318}},
    {.site = "Sess_SafetyCar_CanVehicleRejoin+0x7a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_319}},
    {.site = "Sess_SafetyCar_CanVehicleRejoin+0x115", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_320}},
    {.site = "Sess_Penalty_CarRecordByte3SetByte2Zero+0x61", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_321}},
    {.site = "Sess_Penalty_CarRecordByte3SetByte2Zero+0xb0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_322}},
    {.site = "helper cache 0x142f2bd21", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_323}},
    {.site = "helper cache 0x142f2bd88", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_324}},
    {.site = "Game_VehicleSystem_LoadTuning+0xa0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_325}},
    {.site = "Game_VehicleSystem_LoadTuning+0xed", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_326}},
    {.site = "Sess_Setup_VehicleComponents+0x2c0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_327}},
    {.site = "Sess_Setup_VehicleComponents+0x30d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_328}},
    {.site = "Ne_Acceleration_VSlot5+0x80", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_329}},
    {.site = "Ne_Acceleration_VSlot5+0x204", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_330}},
    {.site = "Ne_AngleFromRacingLine_VSlot5+0x118", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_331}},
    {.site = "Ne_AngleFromRacingLine_VSlot5+0x1b9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_332}},
    {.site = "Ne_Blocking_Update_FlagBlockingDrivers+0x12e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_333}},
    {.site = "Ne_Blocking_Update_FlagBlockingDrivers+0x2c9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_334}},
    {.site = "Ne_Blocking_Update_FlagBlockingDrivers+0x38d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_335}},
    {.site = "Ne_Blocking_Update_FlagBlockingDrivers+0x599", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_336}},
    {.site = "Sess_Misconduct_OnCarToCarCollision+0x6c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_337}},
    {.site = "Sess_Misconduct_OnCarToCarCollision+0x93", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_338}},
    {.site = "Sess_Misconduct_OnCarToCarCollision+0x3f3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_339}},
    {.site = "Sess_Misconduct_OnCarToCarCollision+0x408", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_340}},
    {.site = "Game_StaticDtor_CarToSceneryCollision_Init+0x39", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_341}},
    {.site = "Game_StaticDtor_CarToSceneryCollision_Init+0x1b4", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_342}},
    {.site = "Ne_Coasting_Update_AccumulateTimers+0x64", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_343}},
    {.site = "Ne_Coasting_Update_AccumulateTimers+0xf1", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_344}},
    {.site = "Ne_Coasting_Update_AccumulateTimers+0x182", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_345}},
    {.site = "Ne_Coasting_Update_AccumulateTimers+0x199", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_346}},
    {.site = "Sess_SafetyCar_IsVehicleInDeltaWindow+0xf", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_347}},
    {.site = "Sess_SafetyCar_IsVehicleInDeltaWindow+0x95", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_348}},
    {.site = "Ne_Deceleration_VSlot5+0x80", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_349}},
    {.site = "Ne_Deceleration_VSlot5+0x204", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_350}},
    {.site = "Game_DistanceTravelledOnTrack_VSlot5+0x8f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_351}},
    {.site = "Game_DistanceTravelledOnTrack_VSlot5+0x175", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_352}},
    {.site = "Ne_DriHelp_VSlot5+0x224", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_353}},
    {.site = "Ne_DriHelp_VSlot5+0x2a0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_354}},
    {.site = "Ne_DriHelp_VSlot5+0x395", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_355}},
    {.site = "Ne_DriHelp_VSlot5+0x488", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_356}},
    {.site = "Ne_DriHelp_VSlot5+0x528", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_357}},
    {.site = "Ne_DriHelp_VSlot5+0x6f7", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_358}},
    {.site = "helper cache 0x142f5bc06", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_359}},
    {.site = "helper cache 0x142f5bc72", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_360}},
    {.site = "Ne_DrivingTheWrongWay_Update_PerCarLapProgressDelta+0xeb", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_361}},
    {.site = "Ne_DrivingTheWrongWay_Update_PerCarLapProgressDelta+0x259", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_362}},
    {.site = "Game_SuggestedGear_UpdateZones+0x29", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_363}},
    {.site = "Game_SuggestedGear_UpdateZones+0x13b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_364}},
    {.site = "Game_SuggestedGear_UpdateZones+0x2e5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_365}},
    {.site = "Game_SuggestedGear_UpdateZones+0x2fc", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_366}},
    {.site = "Game_PerCarRatioSnapshot_Tick+0x62", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_367}},
    {.site = "Game_PerCarRatioSnapshot_Tick+0x128", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_368}},
    {.site = "Game_PerCarValueBucket_PostChangeMessage+0x20", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_369}},
    {.site = "Game_PerCarValueBucket_PostChangeMessage+0x526", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_370}},
    {.site = "Ne_InPitExit_Update_PerCarRangeValue+0xc7", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_371}},
    {.site = "Ne_InPitExit_Update_PerCarRangeValue+0x194", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_372}},
    {.site = "Game_TrackSpaceTracker_UpdateAllCars+0x59", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_373}},
    {.site = "Game_TrackSpaceTracker_UpdateAllCars+0x105", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_374}},
    {.site = "Game_TrackSpaceTracker_UpdateAll+0x88", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_375}},
    {.site = "Game_TrackSpaceTracker_UpdateAll+0x155", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_376}},
    {.site = "Ne_LapProgressList_Update_SortCarsAndStoreRank+0xf4", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_377}},
    {.site = "Ne_LapProgressList_Update_SortCarsAndStoreRank+0x1e9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_378}},
    {.site = "Sess_VehicleProgress_IsPastLapFraction+0xd", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_379}},
    {.site = "Sess_VehicleProgress_IsPastLapFraction+0x85", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_380}},
    {.site = "Ne_Sliding_VSlot5+0x132", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_381}},
    {.site = "Ne_Sliding_VSlot5+0x319", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_382}},
    {.site = "Ne_Spinning_Update_PerCarTimers+0x72", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_383}},
    {.site = "Ne_Spinning_Update_PerCarTimers+0x199", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_384}},
    {.site = "Sess_TimeBelowExpectedSpeed_Update+0xd6", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_385}},
    {.site = "Sess_TimeBelowExpectedSpeed_Update+0x155", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_386}},
    {.site = "Ne_TimeSpentOffTrack_VSlot5+0x7b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_387}},
    {.site = "Ne_TimeSpentOffTrack_VSlot5+0x135", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_388}},
    {.site = "Voice_Build_CommandList+0x6cd", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_389}},
    {.site = "Voice_Build_CommandList+0x7a2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_390}},
    {.site = "Game_ThrustmasterLcd_UpdateSectors+0x1749", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_391}},
    {.site = "Game_ThrustmasterLcd_UpdateSectors+0x1933", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_392}},
    {.site = "Game_ThrustmasterLcd_UpdateSectors+0x1afd", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_393}},
    {.site = "Game_ThrustmasterLcd_UpdateSectors+0x26f6", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_394}},
    {.site = "Game_ThrustmasterLcd_UpdateSectors+0x2799", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_395}},
    {.site = "Game_ThrustmasterLcd_UpdateSectors+0x2e93", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_396}},
    {.site = "Game_NetworkMechanical_VehicleRacingVehicleCar+0x3b5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_397}},
    {.site = "Game_NetworkMechanical_VehicleRacingVehicleCar+0x570", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_398}},
    {.site = "Game_VehicleProgressManager_OnMessagePlayerDroppedIn+0x239", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_399}},
    {.site = "Game_VehicleProgressManager_OnMessagePlayerDroppedIn+0x2ac", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_400}},
    {.site = "Sess_OvertakeLog_ScanPassedVehicles+0x355", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_401}},
    {.site = "Sess_OvertakeLog_ScanPassedVehicles+0x3e9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_402}},
    {.site = "Sess_OvertakeLog_ScanPassedVehicles+0x510", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_403}},
    {.site = "Sess_OvertakeLog_ScanPassedVehicles+0x62d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_404}},
    {.site = "Game_PitLane_UpdateMovement+0x540", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_405}},
    {.site = "Game_PitLane_UpdateMovement+0xebe", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_406}},
    {.site = "Game_PitLane_UpdateMovement+0x17a3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_407}},
    {.site = "Game_PitLane_UpdateMovement+0x2165", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_408}},
    {.site = "Game_PitLane_UpdateMovement+0x285f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_409}},
    {.site = "Game_PitLane_UpdateMovement+0x29c6", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_410}},
    {.site = "Game_PitLane_UpdateMovement+0x2a25", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_411}},
    {.site = "Game_PitLane_UpdateMovement+0x2d0b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_412}},
    {.site = "Game_PitLane_UpdateMovement+0x3081", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_413}},
    {.site = "Game_PitLane_UpdateMovement+0x30ea", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_414}},
    {.site = "Game_PitLane_UpdateMovement+0x315f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_415}},
    {.site = "Game_PitLane_UpdateMovement+0x3457", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_416}},
    {.site = "Game_PitLane_UpdateMovement+0x3574", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_417}},
    {.site = "Game_PitLane_UpdateMovement+0x35d3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_418}},
    {.site = "Game_PitLane_UpdateMovement+0x367b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_419}},
    {.site = "Game_PitLane_UpdateMovement+0x368d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_420}},
    {.site = "Game_PitLane_UpdateMovement+0x369f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_421}},
    {.site = "Game_Pitlane_SetVehicleStatus+0x4e4", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_422}},
    {.site = "Game_Pitlane_SetVehicleStatus+0x7c2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_423}},
    {.site = "Game_Hud_GetZoneDistanceRemaining+0x7c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_424}},
    {.site = "Game_Hud_GetZoneDistanceRemaining+0x1b9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_425}},
    {.site = "Game_PitLane_VehicleExiting+0x1d4", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_426}},
    {.site = "Game_PitLane_VehicleExiting+0x271", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_427}},
    {.site = "Game_PitLane_IsVehicleEntryBlocked+0x72", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_428}},
    {.site = "Game_PitLane_IsVehicleEntryBlocked+0x1e5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_429}},
    {.site = "Game_PitLane_ExitControlRelease+0x180", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_430}},
    {.site = "Game_PitLane_ExitControlRelease+0x1e1", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_431}},
    {.site = "Game_PitLane_EnterControlRelease+0x16a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_432}},
    {.site = "Game_PitLane_EnterControlRelease+0x1cb", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_433}},
    {.site = "Game_PitLane_EnterVehicleAndRefreshEntry+0xa0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_434}},
    {.site = "Game_PitLane_EnterVehicleAndRefreshEntry+0x101", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_435}},
    {.site = "Game_PitLane_EnterLimitZone+0x271", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_436}},
    {.site = "Game_PitLane_EnterLimitZone+0x459", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_437}},
    {.site = "Game_PitLane_ExitLimitZone+0x286", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_438}},
    {.site = "Game_PitLane_ExitLimitZone+0x3d5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_439}},
    {.site = "Sess_Rules_ClearVehicleRuleFlags+0x21", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_440}},
    {.site = "Sess_Rules_ClearVehicleRuleFlags+0xc1", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_441}},
    {.site = "Sess_Rules_ClearVehicleRuleFlags+0x110", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_442}},
    {.site = "Sess_Rules_ClearVehicleRuleFlags+0x1e8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_443}},
    {.site = "Sess_Rules_ApplyBlackFlag+0x2f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_444}},
    {.site = "Sess_Rules_ApplyBlackFlag+0x209", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_445}},
    {.site = "Sess_Rules_DisqualifyForPenaltyPoints+0x1ec", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_446}},
    {.site = "Sess_Rules_DisqualifyForPenaltyPoints+0x320", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_447}},
    {.site = "Sess_Rules_DisqualifyForPenaltyPoints+0x447", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_448}},
    {.site = "Sess_Rules_DisqualifyForPenaltyPoints+0x63a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_449}},
    {.site = "Sess_CornerCutting_Update+0xb9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_450}},
    {.site = "Sess_CornerCutting_Update+0x100", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_451}},
    {.site = "Sess_CornerCutting_Update+0x29e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_452}},
    {.site = "Sess_CornerCutting_Update+0x3a4", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_453}},
    {.site = "Sess_CornerCutting_Update+0x4d5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_454}},
    {.site = "Sess_CornerCutting_Update+0x570", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_455}},
    {.site = "Sess_CornerCutting_Update+0x7b6", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_456}},
    {.site = "Sess_CornerCutting_Update+0x8c7", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_457}},
    {.site = "Sess_CornerCutting_Update+0xa87", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_458}},
    {.site = "Sess_CornerCutting_Update+0xc0e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_459}},
    {.site = "Sess_CornerCutting_Update+0xf1d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_460}},
    {.site = "Sess_CornerCutting_Update+0x11e7", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_461}},
    {.site = "Sess_CornerCutting_Update+0x1282", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_462}},
    {.site = "Sess_CornerCutting_Update+0x138f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_463}},
    {.site = "Sess_CornerCutting_Update+0x13be", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_464}},
    {.site = "Sess_CornerCutting_Update+0x13d6", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_465}},
    {.site = "Sess_CornerCutting_Update+0x13ee", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_466}},
    {.site = "Sess_CornerCutting_Update+0x14fd", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_467}},
    {.site = "Sess_CornerCutting_Update+0x150a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_468}},
    {.site = "Sess_CornerCutting_Update+0x16d8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_469}},
    {.site = "Sess_CornerCutting_Update+0x195d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_470}},
    {.site = "Sess_CornerCutting_Update+0x1c5f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_471}},
    {.site = "Sess_CornerCutting_Update+0x1d3b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_472}},
    {.site = "Sess_CornerCutting_Update+0x1d55", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_473}},
    {.site = "Sess_CornerCutting_Update+0x1e14", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_474}},
    {.site = "Sess_CornerCutting_Update+0x1e21", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_475}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x14eb", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_476}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x1a55", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_477}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x1aa4", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_478}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x1b98", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_479}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x1d67", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_480}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x1db0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_481}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x1ed5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_482}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x1f3a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_483}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x252c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_484}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x2543", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_485}},
    {.site = "Sess_Rules_Disqualify+0x27", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_486}},
    {.site = "Sess_Rules_Disqualify+0x109", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_487}},
    {.site = "Sess_Issue_StopGo+0x32", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_488}},
    {.site = "Sess_Issue_StopGo+0x23e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_489}},
    {.site = "Sess_Issue_StopGo+0x4f6", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_490}},
    {.site = "Sess_Issue_StopGo+0x620", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_491}},
    {.site = "Sess_Issue_StopGo+0x735", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_492}},
    {.site = "Sess_Issue_StopGo+0x7fd", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_493}},
    {.site = "Sess_Issue_GridPlacePenalty+0xf5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_494}},
    {.site = "Sess_Issue_GridPlacePenalty+0x1c5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_495}},
    {.site = "Sess_Infringement_EvaluateVehicle+0x36", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_496}},
    {.site = "Sess_Infringement_EvaluateVehicle+0x264", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_497}},
    {.site = "Sess_Issue_Warning+0x12b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_498}},
    {.site = "Sess_Issue_Warning+0x25e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_499}},
    {.site = "Sess_Issue_Warning+0x300", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_500}},
    {.site = "Sess_Issue_Warning+0x475", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_501}},
    {.site = "Sess_Issue_Warning+0x48a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_502}},
    {.site = "Sess_Issue_Warning+0x49f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_503}},
    {.site = "Sess_Flags_ShowBlueFlag+0x1a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_504}},
    {.site = "Sess_Flags_ShowBlueFlag+0xb2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_505}},
    {.site = "Sess_Penalty_ApplyBlackFlagDsq+0x2a2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_506}},
    {.site = "Sess_Penalty_ApplyBlackFlagDsq+0x375", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_507}},
    {.site = "Sess_Issue_TimePenalty+0x79", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_508}},
    {.site = "Sess_Issue_TimePenalty+0x278", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_509}},
    {.site = "Sess_Issue_TimePenalty+0x3c9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_510}},
    {.site = "Sess_Issue_TimePenalty+0x3e1", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_511}},
    {.site = "Sess_Issue_DriveThrough+0x13d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_512}},
    {.site = "Sess_Issue_DriveThrough+0x3ac", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_513}},
    {.site = "Sess_Issue_DriveThrough+0x4a1", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_514}},
    {.site = "Sess_Issue_DriveThrough+0x4b9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_515}},
    {.site = "Sess_Issue_DriveThrough+0x524", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_516}},
    {.site = "Sess_Issue_DriveThrough+0x68a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_517}},
    {.site = "Sess_Issue_DriveThrough+0x83a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_518}},
    {.site = "Sess_Issue_DriveThrough+0xa0a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_519}},
    {.site = "Sess_Issue_DriveThrough+0xb3d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_520}},
    {.site = "Sess_Issue_DriveThrough+0xb53", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_521}},
    {.site = "Sess_Rules_SendBlackFlagTimerToOsd+0x23", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_522}},
    {.site = "Sess_Rules_SendBlackFlagTimerToOsd+0xf5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_523}},
    {.site = "Sess_MarshalZone_CheckFlags+0x8d5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_524}},
    {.site = "Sess_MarshalZone_CheckFlags+0x937", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_525}},
    {.site = "Sess_MarshalZone_CheckFlags+0x9c0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_526}},
    {.site = "Sess_MarshalZone_CheckFlags+0xa26", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_527}},
    {.site = "Sess_MarshalZone_CheckFlags+0xab0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_528}},
    {.site = "Sess_MarshalZone_CheckFlags+0xb16", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_529}},
    {.site = "Sess_MarshalZoneMonitor_Init+0x5a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_530}},
    {.site = "Sess_MarshalZoneMonitor_Init+0xaf", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_531}},
    {.site = "Sess_Flags_SetVehicleYellow+0x61", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_532}},
    {.site = "Sess_Flags_SetVehicleYellow+0xbc", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_533}},
    {.site = "Sess_Flags_ApplyVehicleYellow+0x138", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_534}},
    {.site = "Sess_Flags_ApplyVehicleYellow+0x190", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_535}},
    {.site = "helper cache 0x14358bc8b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_536}},
    {.site = "helper cache 0x14358bcf5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_537}},
    {.site = "Game_VehicleGhostSystem_UpdateProximityGhosting_14358f970+0x37a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_538}},
    {.site = "Game_VehicleGhostSystem_UpdateProximityGhosting_14358f970+0x3e1", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_539}},
    {.site = "Game_VehicleGhostSystem_UpdateProximityGhosting_14358f970+0x482", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_540}},
    {.site = "Game_VehicleGhostSystem_UpdateProximityGhosting_14358f970+0x505", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_541}},
    {.site = "Game_VehicleGhostSystem_UpdateProximityGhosting_14358f970+0x5e5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_542}},
    {.site = "Game_VehicleGhostSystem_UpdateProximityGhosting_14358f970+0x5fc", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_543}},
    {.site = "Sess_Misconduct_UpdateSpeedLimitInfringements+0xfa", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_544}},
    {.site = "Sess_Misconduct_UpdateSpeedLimitInfringements+0x140", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_545}},
    {.site = "Sess_Misconduct_UpdateSpeedLimitInfringements+0x193", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_546}},
    {.site = "Sess_Misconduct_UpdateSpeedLimitInfringements+0x3e8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_547}},
    {.site = "helper cache 0x143593a48", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_548}},
    {.site = "helper cache 0x143593ad9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_549}},
    {.site = "helper cache 0x143593d2f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_550}},
    {.site = "helper cache 0x143593d83", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_551}},
    {.site = "helper cache 0x143593e96", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_552}},
    {.site = "helper cache 0x143593ea3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_553}},
    {.site = "Sess_Misconduct_DumpTable+0x124", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_554}},
    {.site = "Sess_Misconduct_DumpTable+0x14c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_555}},
    {.site = "Sess_Misconduct_DumpTable+0x279", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_556}},
    {.site = "Sess_Misconduct_DumpTable+0x28a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_557}},
    {.site = "Sess_Misconduct_EvaluateInfringement+0x37d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_558}},
    {.site = "Sess_Misconduct_EvaluateInfringement+0x429", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_559}},
    {.site = "Sess_Misconduct_GetDriverState+0x18", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_560}},
    {.site = "Sess_Misconduct_GetDriverState+0xf1", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_561}},
    {.site = "Sess_Misconduct_AddTableRow+0x32", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_562}},
    {.site = "Sess_Misconduct_AddTableRow+0x6e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_563}},
    {.site = "Sess_Misconduct_AddTableRow+0x3e7", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_564}},
    {.site = "Sess_Misconduct_AddTableRow+0x4ca", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_565}},
    {.site = "Sess_Misconduct_AddTableRow+0x4f5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_566}},
    {.site = "Sess_Misconduct_AddTableRow+0x5de", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_567}},
    {.site = "Sess_Misconduct_AddTableRow+0x6f0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_568}},
    {.site = "Sess_Misconduct_AddTableRow+0x70c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_569}},
    {.site = "Sess_Misconduct_AddTableRow+0x779", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_570}},
    {.site = "Sess_Misconduct_AddTableRow+0x786", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_571}},
    {.site = "Sess_Misconduct_AddTableRow+0x797", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_572}},
    {.site = "Sess_Misconduct_AddTableRow+0x7a8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_573}},
    {.site = "Sess_Rules_RemoveInvalidOvertake+0x348", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_574}},
    {.site = "Sess_Rules_RemoveInvalidOvertake+0x3a0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_575}},
    {.site = "Sess_Rules_RemoveInvalidOvertake+0x3df", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_576}},
    {.site = "Sess_Rules_RemoveInvalidOvertake+0x430", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_577}},
    {.site = "Sess_Rules_RemoveInvalidOvertake+0x651", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_578}},
    {.site = "Sess_Rules_RemoveInvalidOvertake+0x6b0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_579}},
    {.site = "Sess_Rules_RemoveInvalidOvertake+0x6ef", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_580}},
    {.site = "Sess_Rules_RemoveInvalidOvertake+0x7c5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_581}},
    {.site = "Sess_Rules_RemoveInvalidOvertake+0x855", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_582}},
    {.site = "Sess_Rules_RemoveInvalidOvertake+0x8cd", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_583}},
    {.site = "Sess_Rules_RemoveInvalidOvertake+0x8ef", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_584}},
    {.site = "Sess_Rules_RemoveInvalidOvertake+0x965", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_585}},
    {.site = "Sess_Rules_RemoveInvalidOvertake+0xb6b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_586}},
    {.site = "Sess_Rules_RemoveInvalidOvertake+0xc41", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_587}},
    {.site = "Sess_Rules_RemoveInvalidOvertake+0xdea", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_588}},
    {.site = "Sess_Rules_RemoveInvalidOvertake+0xe41", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_589}},
    {.site = "Sess_Rules_RemoveInvalidOvertake+0xef5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_590}},
    {.site = "Sess_Rules_RemoveInvalidOvertake+0xf50", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_591}},
    {.site = "helper cache 0x14359ffb2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_592}},
    {.site = "helper cache 0x1435a0000", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_593}},
    {.site = "helper cache 0x1435a0045", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_594}},
    {.site = "helper cache 0x1435a0076", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_595}},
    {.site = "helper cache 0x1435a0363", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_596}},
    {.site = "helper cache 0x1435a0370", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_597}},
    {.site = "helper cache 0x1435a073a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_598}},
    {.site = "helper cache 0x1435a07f5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_599}},
    {.site = "helper cache 0x1435a0838", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_600}},
    {.site = "helper cache 0x1435a08b4", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_601}},
    {.site = "Sess_Rules_CornerCuttingTimeGained+0x70", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_602}},
    {.site = "Sess_Rules_CornerCuttingTimeGained+0x747", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_603}},
    {.site = "Sess_Rules_PaceCar_RefreshVehicleRecord+0x167", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_604}},
    {.site = "Sess_Rules_PaceCar_RefreshVehicleRecord+0x1b1", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_605}},
    {.site = "Sess_Rules_PaceCar_RefreshVehicleRecord+0x2ca", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_606}},
    {.site = "Sess_Rules_PaceCar_RefreshVehicleRecord+0x412", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_607}},
    {.site = "Sess_Rules_PaceCarNewLap+0x30", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_608}},
    {.site = "Sess_Rules_PaceCarNewLap+0x1a9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_609}},
    {.site = "Sess_Rules_PaceCarNewLap+0x2a2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_610}},
    {.site = "Sess_Rules_PaceCarNewLap+0x3b7", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_611}},
    {.site = "Sess_Rules_OnPaceCarLapForVehicle+0x25", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_612}},
    {.site = "Sess_Rules_OnPaceCarLapForVehicle+0x186", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_613}},
    {.site = "Sess_Rules_PaceCar_UpdateVehicleProgressDelta+0x46", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_614}},
    {.site = "Sess_Rules_PaceCar_UpdateVehicleProgressDelta+0x41e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_615}},
    {.site = "helper cache 0x1435a2599", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_616}},
    {.site = "helper cache 0x1435a29a0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_617}},
    {.site = "Sess_Rules_PaceCar_CheckVehiclePairLapOrder+0x22", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_618}},
    {.site = "Sess_Rules_PaceCar_CheckVehiclePairLapOrder+0x41", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_619}},
    {.site = "Sess_Rules_PaceCar_CheckVehiclePairLapOrder+0x1d5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_620}},
    {.site = "Sess_Rules_PaceCar_CheckVehiclePairLapOrder+0x1ed", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_621}},
    {.site = "helper cache 0x1435a72c8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_622}},
    {.site = "helper cache 0x1435a7344", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_623}},
    {.site = "helper cache 0x1435a7ab8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_624}},
    {.site = "helper cache 0x1435a7b00", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_625}},
    {.site = "Sess_DriveThroughPenalty_SendData+0x156", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_626}},
    {.site = "Sess_DriveThroughPenalty_SendData+0x1a0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_627}},
    {.site = "Sess_DriveThroughPenalty_SendData+0xe14", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_628}},
    {.site = "Sess_DriveThroughPenalty_SendData+0xe5f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_629}},
    {.site = "Sess_DriveThroughPenalty_SendData+0xf81", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_630}},
    {.site = "Sess_DriveThroughPenalty_SendData+0x1335", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_631}},
    {.site = "Sess_Race_ComputeUnlapLapState+0xc3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_632}},
    {.site = "Sess_Race_ComputeUnlapLapState+0x183", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_633}},
    {.site = "Sess_Rules_CanVehicleUnlap+0xd", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_634}},
    {.site = "Sess_Rules_CanVehicleUnlap+0x60", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_635}},
    {.site = "Sess_Rules_CanVehicleUnlap+0x71", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_636}},
    {.site = "Sess_Rules_CanVehicleUnlap+0xc0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_637}},
    {.site = "Sess_DriveThroughPenalty_SendData_2+0x93", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_638}},
    {.site = "Sess_DriveThroughPenalty_SendData_2+0x199", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_639}},
    {.site = "helper cache 0x1435ab94f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_640}},
    {.site = "helper cache 0x1435ab9a0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_641}},
    {.site = "helper cache 0x1435ac384", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_642}},
    {.site = "helper cache 0x1435ac469", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_643}},
    {.site = "helper cache 0x1435ad4b8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_644}},
    {.site = "helper cache 0x1435ad500", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_645}},
    {.site = "helper cache 0x1435ad5c1", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_646}},
    {.site = "helper cache 0x1435ad73a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_647}},
    {.site = "helper cache 0x1435adff8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_648}},
    {.site = "helper cache 0x1435ae040", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_649}},
    {.site = "helper cache 0x1435ae98e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_650}},
    {.site = "helper cache 0x1435aebd4", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_651}},
    {.site = "helper cache 0x1435aee66", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_652}},
    {.site = "helper cache 0x1435aee73", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_653}},
    {.site = "Sess_Rules_UpdateDriverInfringementEvents+0x24f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_654}},
    {.site = "Sess_Rules_UpdateDriverInfringementEvents+0x2d0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_655}},
    {.site = "Sess_Rules_UpdateDriverInfringementEvents+0x2e6", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_656}},
    {.site = "Sess_Rules_UpdateDriverInfringementEvents+0x406", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_657}},
    {.site = "Sess_Rules_UpdateDriverInfringementEvents+0x4a4", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_658}},
    {.site = "Sess_Rules_UpdateDriverInfringementEvents+0x500", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_659}},
    {.site = "helper cache 0x1435b0c02", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_660}},
    {.site = "helper cache 0x1435b0c50", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_661}},
    {.site = "Hud_IllegalOvertake_Update+0x3c5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_662}},
    {.site = "Hud_IllegalOvertake_Update+0x439", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_663}},
    {.site = "Hud_IllegalOvertake_Update+0x7d3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_664}},
    {.site = "Hud_IllegalOvertake_Update+0x846", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_665}},
    {.site = "Hud_IllegalOvertake_RefreshMessageForVehicle+0x29", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_666}},
    {.site = "Hud_IllegalOvertake_RefreshMessageForVehicle+0x135", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_667}},
    {.site = "Hud_IllegalOvertake_RefreshMessageForVehicle+0x299", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_668}},
    {.site = "Hud_IllegalOvertake_RefreshMessageForVehicle+0x300", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_669}},
    {.site = "Sess_Misconduct_RemoveWatchedIncident+0x40", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_670}},
    {.site = "Sess_Misconduct_RemoveWatchedIncident+0x23c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_671}},
    {.site = "Sess_Misconduct_RemoveWatchedIncident+0x2d5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_672}},
    {.site = "Sess_Misconduct_RemoveWatchedIncident+0x524", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_673}},
    {.site = "Sess_Misconduct_GetWatchState+0xb", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_674}},
    {.site = "Sess_Misconduct_GetWatchState+0x60", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_675}},
    {.site = "Game_Check_MaskedEntriesVehiclesReady+0x56", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_676}},
    {.site = "Game_Check_MaskedEntriesVehiclesReady+0x9c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_677}},
    {.site = "Sess_Misconduct_UpdateTick+0x14a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_678}},
    {.site = "Sess_Misconduct_UpdateTick+0x1e5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_679}},
    {.site = "Sess_Misconduct_UpdateTick+0x231", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_680}},
    {.site = "Sess_Misconduct_UpdateTick+0x329", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_681}},
    {.site = "Sess_Misconduct_UpdateTick+0x448", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_682}},
    {.site = "Sess_Misconduct_UpdateTick+0x490", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_683}},
    {.site = "Sess_Misconduct_UpdateTick+0x5ae", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_684}},
    {.site = "Sess_Misconduct_UpdateTick+0x71e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_685}},
    {.site = "Sess_Misconduct_UpdateTick+0x76d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_686}},
    {.site = "Sess_Misconduct_UpdateTick+0x7c0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_687}},
    {.site = "Sess_Misconduct_UpdateTick+0x892", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_688}},
    {.site = "Sess_Misconduct_UpdateTick+0x8df", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_689}},
    {.site = "Sess_Misconduct_UpdateTick+0xb90", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_690}},
    {.site = "Sess_Misconduct_UpdateTick+0xc89", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_691}},
    {.site = "Sess_Misconduct_CheckStalledCars+0xd8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_692}},
    {.site = "Sess_Misconduct_CheckStalledCars+0x120", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_693}},
    {.site = "Sess_MultipleWarningsPenalty_SendData+0x36", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_694}},
    {.site = "Sess_MultipleWarningsPenalty_SendData+0x90", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_695}},
    {.site = "Sess_MultipleWarningsPenalty_SendData_2+0x93", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_696}},
    {.site = "Sess_MultipleWarningsPenalty_SendData_2+0x189", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_697}},
    {.site = "helper cache 0x1435b9ccf", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_698}},
    {.site = "helper cache 0x1435b9d30", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_699}},
    {.site = "Sess_Misconduct_UpdatePerVehicleBlockingAndOvertake+0x108", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_700}},
    {.site = "Sess_Misconduct_UpdatePerVehicleBlockingAndOvertake+0x171", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_701}},
    {.site = "Sess_Misconduct_UpdatePerVehicleBlockingAndOvertake+0x1db", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_702}},
    {.site = "Sess_Misconduct_UpdatePerVehicleBlockingAndOvertake+0x239", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_703}},
    {.site = "Sess_Misconduct_UpdatePerVehicleBlockingAndOvertake+0x46c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_704}},
    {.site = "Sess_Misconduct_UpdatePerVehicleBlockingAndOvertake+0x487", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_705}},
    {.site = "Sess_Misconduct_UpdatePerVehicleBlockingAndOvertake+0x6da", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_706}},
    {.site = "Sess_Misconduct_UpdatePerVehicleBlockingAndOvertake+0x6e7", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_707}},
    {.site = "Sess_Misconduct_CheckEnvironmentContact+0x1be", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_708}},
    {.site = "Sess_Misconduct_CheckEnvironmentContact+0x329", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_709}},
    {.site = "Sess_Misconduct_RecordContact+0xff", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_710}},
    {.site = "Sess_Misconduct_RecordContact+0x32a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_711}},
    {.site = "Sess_Misconduct_RecordContact+0x341", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_712}},
    {.site = "Sess_Misconduct_RecordContact+0x419", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_713}},
    {.site = "Sess_Misconduct_RecordContact+0x42b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_714}},
    {.site = "Sess_Misconduct_RecordContact+0x43f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_715}},
    {.site = "helper cache 0x1435bea2c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_716}},
    {.site = "helper cache 0x1435bea80", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_717}},
    {.site = "helper cache 0x1435beacf", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_718}},
    {.site = "helper cache 0x1435beb20", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_719}},
    {.site = "helper cache 0x1435bedcd", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_720}},
    {.site = "helper cache 0x1435bee55", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_721}},
    {.site = "helper cache 0x1435bef88", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_722}},
    {.site = "helper cache 0x1435bf015", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_723}},
    {.site = "Sess_Misconduct_ScanNewContacts+0xa8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_724}},
    {.site = "Sess_Misconduct_ScanNewContacts+0x100", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_725}},
    {.site = "helper cache 0x1435c0533", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_726}},
    {.site = "helper cache 0x1435c0580", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_727}},
    {.site = "helper cache 0x1435c05b0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_728}},
    {.site = "helper cache 0x1435c06de", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_729}},
    {.site = "helper cache 0x1435c075a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_730}},
    {.site = "helper cache 0x1435c079d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_731}},
    {.site = "Sess_Misconduct_AccumulateContactTime+0x1b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_732}},
    {.site = "Sess_Misconduct_AccumulateContactTime+0x118", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_733}},
    {.site = "Sess_Misconduct_ScanContactPairsSeverity+0x162", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_734}},
    {.site = "Sess_Misconduct_ScanContactPairsSeverity+0x18a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_735}},
    {.site = "Sess_Misconduct_ScanContactPairsSeverity+0x352", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_736}},
    {.site = "Sess_Misconduct_ScanContactPairsSeverity+0x363", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_737}},
    {.site = "Sess_Misconduct_UpdateWatchedVehicles+0x10e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_738}},
    {.site = "Sess_Misconduct_UpdateWatchedVehicles+0x2eb", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_739}},
    {.site = "Sess_Misconduct_UpdateWatchedVehicles+0x321", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_740}},
    {.site = "Sess_Misconduct_UpdateWatchedVehicles+0x3fb", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_741}},
    {.site = "Sess_Misconduct_UpdateWatchedVehicles+0x459", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_742}},
    {.site = "Sess_Misconduct_UpdateWatchedVehicles+0x74a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_743}},
    {.site = "Sess_Misconduct_UpdateWatchedVehicles+0x9b0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_744}},
    {.site = "Sess_Misconduct_UpdateWatchedVehicles+0x9c2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_745}},
    {.site = "Sess_Misconduct_Queue_InfringementForDriver+0x23", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_746}},
    {.site = "Sess_Misconduct_Queue_InfringementForDriver+0xc7", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_747}},
    {.site = "helper cache 0x1435c4051", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_748}},
    {.site = "helper cache 0x1435c40a0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_749}},
    {.site = "helper cache 0x1435c458a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_750}},
    {.site = "helper cache 0x1435c4600", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_751}},
    {.site = "Sess_Misconduct_QueueVehiclePairInfringements+0xbb", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_752}},
    {.site = "Sess_Misconduct_QueueVehiclePairInfringements+0x15d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_753}},
    {.site = "Sess_Misconduct_QueueVehiclePairInfringements+0x1f0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_754}},
    {.site = "Sess_Misconduct_QueueVehiclePairInfringements+0x1fd", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_755}},
    {.site = "Car_VehicleGhostSchedule_Update+0x20b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_756}},
    {.site = "Car_VehicleGhostSchedule_Update+0x22c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_757}},
    {.site = "Car_VehicleGhostSchedule_Update+0x2c0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_758}},
    {.site = "Car_VehicleGhostSchedule_Update+0x2f2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_759}},
    {.site = "Car_VehicleGhostSchedule_Update+0x340", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_760}},
    {.site = "Car_VehicleGhostSchedule_Update+0x49e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_761}},
    {.site = "Sess_SpeedLimitPenalty_SendData+0x9a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_762}},
    {.site = "Sess_SpeedLimitPenalty_SendData+0x189", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_763}},
    {.site = "Game_StaticDtor_MessageSpeedingInThePitLane_Ctor+0x2b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_764}},
    {.site = "Game_StaticDtor_MessageSpeedingInThePitLane_Ctor+0x80", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_765}},
    {.site = "Sess_StopGoPenalty_SendData+0xd8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_766}},
    {.site = "Sess_StopGoPenalty_SendData+0x120", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_767}},
    {.site = "Sess_StopGoPenalty_SendData+0x13a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_768}},
    {.site = "Sess_StopGoPenalty_SendData+0x190", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_769}},
    {.site = "Sess_StopGoPenalty_SendData_2+0x93", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_770}},
    {.site = "Sess_StopGoPenalty_SendData_2+0x179", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_771}},
    {.site = "Game_Unk_1435c8e60+0x26", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_772}},
    {.site = "Game_Unk_1435c8e60+0x159", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_773}},
    {.site = "Game_Unk_1435c8e60+0xcb6", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_774}},
    {.site = "Game_Unk_1435c8e60+0xdf3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_775}},
    {.site = "helper cache 0x1435cc8be", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_776}},
    {.site = "helper cache 0x1435cc959", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_777}},
    {.site = "Sess_Misconduct_CheckWallRiding+0x20e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_778}},
    {.site = "Sess_Misconduct_CheckWallRiding+0x389", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_779}},
    {.site = "Sess_Progress_ComputeTimeGap+0x26", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_780}},
    {.site = "Sess_Progress_ComputeTimeGap+0x41", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_781}},
    {.site = "Sess_Progress_ComputeTimeGap+0x179", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_782}},
    {.site = "Sess_Progress_ComputeTimeGap+0x1d5", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_783}},
    {.site = "Sess_Progress_ComputeTimeGap+0x23a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_784}},
    {.site = "Sess_Progress_ComputeTimeGap+0x261", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_785}},
    {.site = "Game_Network_SendingTeleportMessageSafetyCar+0x39b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_786}},
    {.site = "Game_Network_SendingTeleportMessageSafetyCar+0x915", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_787}},
    {.site = "Game_Network_SendingTeleportMessageSafetyCar+0x9b9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_788}},
    {.site = "Game_Network_SendingTeleportMessageSafetyCar+0x9c6", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_789}},
    {.site = "Sess_SafetyCar_BuildGroupedCarList+0xa6", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_790}},
    {.site = "Sess_SafetyCar_BuildGroupedCarList+0x395", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_791}},
    {.site = "Sess_SafetyCarTether_Update+0x38f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_792}},
    {.site = "Sess_SafetyCarTether_Update+0x3e0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_793}},
    {.site = "Sess_SafetyCarTether_Update+0x430", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_794}},
    {.site = "Sess_SafetyCarTether_Update+0x47a", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_795}},
    {.site = "Sess_SafetyCarTether_Update+0xcc2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_796}},
    {.site = "Sess_SafetyCarTether_Update+0xe6f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_797}},
    {.site = "Sess_FormationLapLogic_CheckAllParked+0xf7", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_798}},
    {.site = "Sess_FormationLapLogic_CheckAllParked+0x1ae", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_799}},
    {.site = "Sess_FormationLapLogic_CheckAllParked+0x200", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_800}},
    {.site = "Sess_FormationLapLogic_CheckAllParked+0x277", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_801}},
    {.site = "Sess_RC_AheadOfLeadUpdate+0x188", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_802}},
    {.site = "Sess_RC_AheadOfLeadUpdate+0x245", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_803}},
    {.site = "Sess_RC_AheadOfLeadUpdate+0x2ef", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_804}},
    {.site = "Sess_RC_AheadOfLeadUpdate+0x38b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_805}},
    {.site = "Sess_RC_AheadOfLeadUpdate+0x3d4", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_806}},
    {.site = "Sess_RC_AheadOfLeadUpdate+0x451", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_807}},
    {.site = "Sess_RC_AheadOfLeadUpdate+0x565", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_808}},
    {.site = "Sess_RC_AheadOfLeadUpdate+0x576", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_809}},
    {.site = "Sess_RC_AheadOfLeadUpdate+0x745", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_810}},
    {.site = "Sess_RC_AheadOfLeadUpdate+0x949", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_811}},
    {.site = "Sess_RC_AheadOfLeadUpdate+0x981", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_812}},
    {.site = "Sess_RC_AheadOfLeadUpdate+0xa65", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_813}},
    {.site = "Sess_RC_AheadOfLeadUpdate+0xad2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_814}},
    {.site = "Sess_RC_AheadOfLeadUpdate+0xb4e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_815}},
    {.site = "Sess_RC_SendCarsGroupedData+0x754", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_816}},
    {.site = "Sess_RC_SendCarsGroupedData+0xcd1", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_817}},
    {.site = "Sess_RC_SendCarsGroupedData+0xea3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_818}},
    {.site = "Sess_RC_SendCarsGroupedData+0x10ae", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_819}},
    {.site = "Sess_RC_SendCarsGroupedData+0x11b7", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_820}},
    {.site = "Sess_RC_SendCarsGroupedData+0x1760", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_821}},
    {.site = "Sess_RC_SendCarsGroupedData+0x1997", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_822}},
    {.site = "Sess_RC_SendCarsGroupedData+0x19fe", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_823}},
    {.site = "Sess_RC_SendCarsGroupedData+0x1a61", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_824}},
    {.site = "Sess_RC_SendCarsGroupedData+0x1b08", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_825}},
    {.site = "Sess_RC_SendCarsGroupedData+0x1b7c", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_826}},
    {.site = "Sess_RC_SendCarsGroupedData+0x1c63", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_827}},
    {.site = "Sess_RC_SendCarsGroupedData+0x1cdd", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_828}},
    {.site = "Sess_RC_SendCarsGroupedData+0x1e95", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_829}},
    {.site = "Sess_RC_SendCarsGroupedData+0x1ea2", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_830}},
    {.site = "Sess_RC_SendCarsGroupedData+0x20a6", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_831}},
    {.site = "Sess_RC_SendCarsGroupedData+0x2159", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_832}},
    {.site = "Sess_RC_SendCarsGroupedData+0x25b3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_833}},
    {.site = "Sess_SafetyCar_UnlapGate+0x4e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_834}},
    {.site = "Sess_SafetyCar_UnlapGate+0x58f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_835}},
    {.site = "Sess_ScCinematicAllCarsPassedPits_OnTeleport+0xc1", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_836}},
    {.site = "Sess_ScCinematicAllCarsPassedPits_OnTeleport+0x103", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_837}},
    {.site = "helper cache 0x1436261f9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_838}},
    {.site = "helper cache 0x143626319", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_839}},
    {.site = "Game_NetSafetyCarCinematic_UpdateStart+0x466", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_840}},
    {.site = "Game_NetSafetyCarCinematic_UpdateStart+0x528", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_841}},
    {.site = "helper cache 0x14362d732", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_842}},
    {.site = "helper cache 0x14362d792", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_843}},
    {.site = "Game_NetSafetyCarCinematic_UpdateNamedState+0x2c3", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_844}},
    {.site = "Game_NetSafetyCarCinematic_UpdateNamedState+0x479", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_845}},
    {.site = "helper cache 0x14362f72d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_846}},
    {.site = "helper cache 0x14362f7bb", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_847}},
    {.site = "helper cache 0x1436385a8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_848}},
    {.site = "helper cache 0x1436385f0", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_849}},
    {.site = "Sess_ScCond_OnDeployMsg_StoreCarValue+0x34", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_850}},
    {.site = "Sess_ScCond_OnDeployMsg_StoreCarValue+0x80", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_851}},
    {.site = "Sess_ScCond_MinLapsOut_Update+0xc8", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_852}},
    {.site = "Sess_ScCond_MinLapsOut_Update+0x110", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_853}},
    {.site = "Sess_ScCond_RaceLapsRemaining_Update+0xaa", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_854}},
    {.site = "Sess_ScCond_RaceLapsRemaining_Update+0x18e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_855}},
    {.site = "Sess_ScCond_RedFlagRaceLapsRemaining_Update+0xaa", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_856}},
    {.site = "Sess_ScCond_RedFlagRaceLapsRemaining_Update+0x18e", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_857}},
    {.site = "Sess_CondNode_Slot2_TargetCarOtherLinkedToMsgCar+0x47", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_858}},
    {.site = "Sess_CondNode_Slot2_TargetCarOtherLinkedToMsgCar+0x105", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_859}},
    {.site = "Sess_SafetyCar_IntersectionTime+0x107", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_860}},
    {.site = "Sess_SafetyCar_IntersectionTime+0x1d4", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_861}},
    {.site = "Sess_SafetyCar_IntersectionTime+0x1fb", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_862}},
    {.site = "Sess_SafetyCar_IntersectionTime+0x29d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_863}},
    {.site = "Sess_SafetyCar_IntersectionTime+0x45b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_864}},
    {.site = "Sess_SafetyCar_IntersectionTime+0x998", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_865}},
    {.site = "Ne_Rules_PendingInfringements_FireOnThreshold+0x62", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_866}},
    {.site = "Ne_Rules_PendingInfringements_FireOnThreshold+0x9d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_867}},
    {.site = "Ne_Rules_PendingInfringements_FireOnThreshold+0x149", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_868}},
    {.site = "Ne_Rules_PendingInfringements_FireOnThreshold+0x1b9", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_869}},
    {.site = "Game_Read_DistanceTravelledConfig+0x39d", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_870}},
    {.site = "Game_Read_DistanceTravelledConfig+0x699", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_871}},
    {.site = "Game_Read_DistanceTravelledConfig+0x2853", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_872}},
    {.site = "Game_Read_DistanceTravelledConfig+0x36df", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_873}},
    {.site = "Game_StatEvent_OnLapCompleted+0x248f", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_874}},
    {.site = "Game_StatEvent_OnLapCompleted+0x286b", .field = Field::ext_scaled, .old_value = CACHE_OFFSET, .fn = {"<image>", SITE_875}},
};
