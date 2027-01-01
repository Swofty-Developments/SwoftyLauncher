// Generated from the Steam 1.0.145 scan of the VehicleController's yellow mask (the GT3 repo's
// build/scan/aiyellow_sites.tsv, maskops.py, rawdisp.py and widecheck.py; lanes/sixty-scan.md): every ordinary
// instruction that reads or writes +0x168 as a 32-bit mask, the shifts that build the bits they take, the zero-extending
// loads of the ids two short `bt`s take (so their runs reach them) and the 64-bit add that starts the run of a third.

constexpr FnAt AI_YELLOW_0[] = {{Build::steam_1_0_145, 0x3570df0, "89 af 68 01 00 00"}};
constexpr FnAt AI_YELLOW_1[] = {{Build::steam_1_0_145, 0x3571861, "d3 e7"}};
constexpr FnAt AI_YELLOW_2[] = {{Build::steam_1_0_145, 0x3571863, "41 09 bb 68 01 00 00"}};
constexpr FnAt AI_YELLOW_3[] = {{Build::steam_1_0_145, 0x604e3a, "c7 81 68 01 00 00 00 00 00 00"}};
constexpr FnAt AI_YELLOW_4[] = {{Build::steam_1_0_145, 0x7a6b40, "c7 82 68 01 00 00 00 00 00 00"}};
constexpr FnAt AI_YELLOW_5[] = {{Build::steam_1_0_145, 0x356d8b4, "c7 81 68 01 00 00 00 00 00 00"}};
constexpr FnAt AI_YELLOW_6[] = {{Build::steam_1_0_145, 0x35705aa, "8b 80 68 01 00 00"}};
constexpr FnAt AI_YELLOW_7[] = {{Build::steam_1_0_145, 0x35705b2, "0f a3 c8"}};
constexpr FnAt AI_YELLOW_8[] = {{Build::steam_1_0_145, 0x5ef5c1, "8b b8 68 01 00 00"}};
constexpr FnAt AI_YELLOW_9[] = {{Build::steam_1_0_145, 0x5ef5f4, "d3 e5"}};
constexpr FnAt AI_YELLOW_10[] = {{Build::steam_1_0_145, 0x5ef5f6, "0f a3 cf"}};
constexpr FnAt AI_YELLOW_11[] = {{Build::steam_1_0_145, 0x5ef600, "85 a9 68 01 00 00"}};
constexpr FnAt AI_YELLOW_12[] = {{Build::steam_1_0_145, 0x5ef765, "41 d3 e2"}};
constexpr FnAt AI_YELLOW_13[] = {{Build::steam_1_0_145, 0x5ef781, "44 85 91 68 01 00 00"}};
constexpr FnAt AI_YELLOW_14[] = {{Build::steam_1_0_145, 0x5ef836, "41 d3 e2"}};
constexpr FnAt AI_YELLOW_15[] = {{Build::steam_1_0_145, 0x5ef8a5, "45 85 96 68 01 00 00"}};
constexpr FnAt AI_YELLOW_16[] = {{Build::steam_1_0_145, 0x5ef925, "45 85 91 68 01 00 00"}};
constexpr FnAt AI_YELLOW_17[] = {{Build::steam_1_0_145, 0x5efaa8, "41 d3 e3"}};
constexpr FnAt AI_YELLOW_18[] = {{Build::steam_1_0_145, 0x5efb82, "45 85 9e 68 01 00 00"}};
constexpr FnAt AI_YELLOW_19[] = {{Build::steam_1_0_145, 0x5efc70, "45 85 9f 68 01 00 00"}};
constexpr FnAt AI_YELLOW_20[] = {{Build::steam_1_0_145, 0x6440da, "d3 e3"}};
constexpr FnAt AI_YELLOW_21[] = {{Build::steam_1_0_145, 0x6440ee, "23 99 68 01 00 00"}};
constexpr FnAt AI_YELLOW_22[] = {{Build::steam_1_0_145, 0x656752, "8b 92 68 01 00 00"}};
constexpr FnAt AI_YELLOW_23[] = {{Build::steam_1_0_145, 0x656766, "44 0f a3 c2"}};
constexpr FnAt AI_YELLOW_24[] = {{Build::steam_1_0_145, 0x669f28, "8b 89 68 01 00 00"}};
constexpr FnAt AI_YELLOW_25[] = {{Build::steam_1_0_145, 0x669f31, "44 0f a3 c1"}};
constexpr FnAt AI_YELLOW_26[] = {{Build::steam_1_0_145, 0x669f3b, "48 01 c2"}};
constexpr FnAt AI_YELLOW_27[] = {{Build::steam_1_0_145, 0x669f40, "0f a3 c1"}};
constexpr FnAt AI_YELLOW_28[] = {{Build::steam_1_0_145, 0x361f243, "45 8b 9b 68 01 00 00"}};
constexpr FnAt AI_YELLOW_29[] = {{Build::steam_1_0_145, 0x361f24a, "41 0f a3 db"}};
constexpr FnAt AI_YELLOW_30[] = {{Build::steam_1_0_145, 0x36234b2, "8b 89 68 01 00 00"}};
constexpr FnAt AI_YELLOW_31[] = {{Build::steam_1_0_145, 0x36234b8, "0f a3 c1"}};
constexpr FnAt AI_YELLOW_32[] = {{Build::steam_1_0_145, 0x3623505, "8b 89 68 01 00 00"}};
constexpr FnAt AI_YELLOW_33[] = {{Build::steam_1_0_145, 0x362350b, "0f a3 d1"}};
constexpr FnAt AI_YELLOW_34[] = {{Build::steam_1_0_145, 0x362366e, "8b 80 68 01 00 00"}};
constexpr FnAt AI_YELLOW_35[] = {{Build::steam_1_0_145, 0x3623674, "0f b6 c9"}};
constexpr FnAt AI_YELLOW_36[] = {{Build::steam_1_0_145, 0x3623677, "0f a3 c8"}};
constexpr FnAt AI_YELLOW_37[] = {{Build::steam_1_0_145, 0x362377e, "8b 89 68 01 00 00"}};
constexpr FnAt AI_YELLOW_38[] = {{Build::steam_1_0_145, 0x3623784, "0f b6 c0"}};
constexpr FnAt AI_YELLOW_39[] = {{Build::steam_1_0_145, 0x3623787, "0f a3 c1"}};
constexpr FnAt AI_YELLOW_40[] = {{Build::steam_1_0_145, 0x36237e8, "8b 80 68 01 00 00"}};
constexpr FnAt AI_YELLOW_41[] = {{Build::steam_1_0_145, 0x36237ee, "0f a3 d0"}};
constexpr FnAt AI_YELLOW_42[] = {{Build::steam_1_0_145, 0x3623d2f, "8b 92 68 01 00 00"}};
constexpr FnAt AI_YELLOW_43[] = {{Build::steam_1_0_145, 0x3623d35, "0f a3 c2"}};
constexpr FnAt AI_YELLOW_44[] = {{Build::steam_1_0_145, 0x3623e41, "8b 80 68 01 00 00"}};
constexpr FnAt AI_YELLOW_45[] = {{Build::steam_1_0_145, 0x3623e47, "0f a3 e8"}};
constexpr FnAt AI_YELLOW_46[] = {{Build::steam_1_0_145, 0x359581e, "8b 92 68 01 00 00"}};
constexpr FnAt AI_YELLOW_47[] = {{Build::steam_1_0_145, 0x3595824, "44 0f a3 ca"}};
constexpr FnAt AI_YELLOW_48[] = {{Build::steam_1_0_145, 0x35a2a7d, "8b 89 68 01 00 00"}};
constexpr FnAt AI_YELLOW_49[] = {{Build::steam_1_0_145, 0x35a2a83, "44 0f a3 f1"}};
constexpr FnAt AI_YELLOW_50[] = {{Build::steam_1_0_145, 0x35bba69, "45 8b 80 68 01 00 00"}};
constexpr FnAt AI_YELLOW_51[] = {{Build::steam_1_0_145, 0x35bba70, "41 0f a3 c8"}};
constexpr FnAt AI_YELLOW_52[] = {{Build::steam_1_0_145, 0x35bbaba, "45 8b 80 68 01 00 00"}};
constexpr FnAt AI_YELLOW_53[] = {{Build::steam_1_0_145, 0x35bbac1, "45 0f a3 d0"}};
constexpr FnAt AI_YELLOW_54[] = {{Build::steam_1_0_145, 0x36109a9, "45 8b 89 68 01 00 00"}};
constexpr FnAt AI_YELLOW_55[] = {{Build::steam_1_0_145, 0x36109b0, "45 0f a3 d9"}};
constexpr FnAt AI_YELLOW_56[] = {{Build::steam_1_0_145, 0x3624d16, "45 8b 92 68 01 00 00"}};
constexpr FnAt AI_YELLOW_57[] = {{Build::steam_1_0_145, 0x3624d20, "41 0f a3 ca"}};
constexpr FnAt AI_YELLOW_58[] = {{Build::steam_1_0_145, 0x3624d63, "8b 80 68 01 00 00"}};
constexpr FnAt AI_YELLOW_59[] = {{Build::steam_1_0_145, 0x3624d69, "44 0f a3 c0"}};
constexpr FnAt AI_YELLOW_60[] = {{Build::steam_1_0_145, 0x3624e26, "45 8b 80 68 01 00 00"}};
constexpr FnAt AI_YELLOW_61[] = {{Build::steam_1_0_145, 0x3624e2d, "45 0f a3 d0"}};
constexpr FnAt AI_YELLOW_62[] = {{Build::steam_1_0_145, 0x3624ec6, "8b 89 68 01 00 00"}};
constexpr FnAt AI_YELLOW_63[] = {{Build::steam_1_0_145, 0x3624ecc, "0f b6 d2"}};
constexpr FnAt AI_YELLOW_64[] = {{Build::steam_1_0_145, 0x3624ecf, "0f a3 d1"}};

constexpr Accessor AI_YELLOW_SITES[] = {
    {.site = "Sess_Flags_UpdateYellowReasons+0xf10", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_0}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x1981", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_1}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x1983", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_2}},
    {.site = "Ai_AiSystem_ResetDevToolState+0xca", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_3}},
    {.site = "Game_GameModeBenchmark_Update+0x200", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_4}},
    {.site = "Sess_Rules_DisqualifyForPenaltyPoints+0x204",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_YELLOW_5}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x6ca", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_6}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x6d2", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_7}},
    {.site = "Ai_Unk_1405ef470+0x111", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_8}},
    {.site = "Ai_Unk_1405ef470+0x144", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_9}},
    {.site = "Ai_Unk_1405ef470+0x146", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_10}},
    {.site = "Ai_Unk_1405ef470+0x150", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_11}},
    {.site = "Ai_Unk_1405ef470+0x2b5", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_12}},
    {.site = "Ai_Unk_1405ef470+0x2d1", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_13}},
    {.site = "Ai_Unk_1405ef470+0x386", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_14}},
    {.site = "Ai_Unk_1405ef470+0x3f5", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_15}},
    {.site = "Ai_Unk_1405ef470+0x475", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_16}},
    {.site = "Ai_Unk_1405ef470+0x5f8", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_17}},
    {.site = "Ai_Unk_1405ef470+0x6d2", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_18}},
    {.site = "Ai_Unk_1405ef470+0x7c0", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_19}},
    {.site = "Ai_Unk_1406427e0+0x18ba", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_20}},
    {.site = "Ai_Unk_1406427e0+0x18ce", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_21}},
    {.site = "Ne_BehaviourTestSwerve_VSlot4+0x1f2", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_22}},
    {.site = "Ne_BehaviourTestSwerve_VSlot4+0x206", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_23}},
    {.site = "Ai_SpeedLimit_Contrib_Reason0F+0x2c8", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_24}},
    {.site = "Ai_SpeedLimit_Contrib_Reason0F+0x2d1", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_25}},
    {.site = "Ai_SpeedLimit_Contrib_Reason0F+0x2db", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_26}},
    {.site = "Ai_SpeedLimit_Contrib_Reason0F+0x2e0", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_27}},
    {.site = "Sess_RC_AheadOfLeadUpdate+0x1d3", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_28}},
    {.site = "Sess_RC_AheadOfLeadUpdate+0x1da", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_29}},
    {.site = "Sess_RC_SendCarsGroupedData+0xf32", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_30}},
    {.site = "Sess_RC_SendCarsGroupedData+0xf38", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_31}},
    {.site = "Sess_RC_SendCarsGroupedData+0xf85", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_32}},
    {.site = "Sess_RC_SendCarsGroupedData+0xf8b", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_33}},
    {.site = "Sess_RC_SendCarsGroupedData+0x10ee", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_34}},
    {.site = "Sess_RC_SendCarsGroupedData+0x10f4", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_35}},
    {.site = "Sess_RC_SendCarsGroupedData+0x10f7", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_36}},
    {.site = "Sess_RC_SendCarsGroupedData+0x11fe", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_37}},
    {.site = "Sess_RC_SendCarsGroupedData+0x1204", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_38}},
    {.site = "Sess_RC_SendCarsGroupedData+0x1207", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_39}},
    {.site = "Sess_RC_SendCarsGroupedData+0x1268", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_40}},
    {.site = "Sess_RC_SendCarsGroupedData+0x126e", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_41}},
    {.site = "Sess_RC_SendCarsGroupedData+0x17af", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_42}},
    {.site = "Sess_RC_SendCarsGroupedData+0x17b5", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_43}},
    {.site = "Sess_RC_SendCarsGroupedData+0x18c1", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_44}},
    {.site = "Sess_RC_SendCarsGroupedData+0x18c7", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_45}},
    {.site = "Sess_Misconduct_EvaluateInfringement+0x3ce",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_YELLOW_46}},
    {.site = "Sess_Misconduct_EvaluateInfringement+0x3d4",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_YELLOW_47}},
    {.site = "Sess_Rules_PaceCar_CheckVehiclePairLapOrder+0xad",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_YELLOW_48}},
    {.site = "Sess_Rules_PaceCar_CheckVehiclePairLapOrder+0xb3",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_YELLOW_49}},
    {.site = "Sess_Misconduct_UpdatePerVehicleBlockingAndOvertake+0x509",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_YELLOW_50}},
    {.site = "Sess_Misconduct_UpdatePerVehicleBlockingAndOvertake+0x510",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_YELLOW_51}},
    {.site = "Sess_Misconduct_UpdatePerVehicleBlockingAndOvertake+0x55a",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_YELLOW_52}},
    {.site = "Sess_Misconduct_UpdatePerVehicleBlockingAndOvertake+0x561",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", AI_YELLOW_53}},
    {.site = "Sess_SafetyCarTether_Update+0xd19", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_54}},
    {.site = "Sess_SafetyCarTether_Update+0xd20", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_55}},
    {.site = "Sess_SafetyCar_UnlapGate+0x126", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_56}},
    {.site = "Sess_SafetyCar_UnlapGate+0x130", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_57}},
    {.site = "Sess_SafetyCar_UnlapGate+0x173", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_58}},
    {.site = "Sess_SafetyCar_UnlapGate+0x179", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_59}},
    {.site = "Sess_SafetyCar_UnlapGate+0x236", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_60}},
    {.site = "Sess_SafetyCar_UnlapGate+0x23d", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_61}},
    {.site = "Sess_SafetyCar_UnlapGate+0x2d6", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_62}},
    {.site = "Sess_SafetyCar_UnlapGate+0x2dc", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_63}},
    {.site = "Sess_SafetyCar_UnlapGate+0x2df", .field = Field::wide, .old_value = 32, .fn = {"<image>", AI_YELLOW_64}},
};
