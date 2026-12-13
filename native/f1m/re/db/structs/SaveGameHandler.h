// struct: USaveGameHandler (/Script/RaceGame.SaveGameHandler)
// subsystem: career
// size: 0x250 L2 static:GetPrivateStaticClassBody args at 0x201c2a0 (scratch/mp/re/classes.py)
// notes: reflected props from the codegen property params; the lock and result byte are native-only (ctor + import body)
struct USaveGameHandler {
    /* 0x000 */ UObject base;
    /* 0x038 */ UCareerSaveGame *CareerSave;                       // L2 static:property params "CareerSave" offset 0x38
    /* 0x040 */ USaveGame *PlayerSave;                             // L2 static:property params
    /* 0x048 */ USaveGame *ScenarioSave;                           // L2 static:property params
    /* 0x050 */ USaveGame *CustomisationSave;                      // L2 static:property params
    /* 0x060 */ UGameInstance *m_gameInstance;                     // L2 static:property params
    /* 0x068 */ UObject *m_dataStore;                              // L2 static:property params
    /* 0x070 */ UDatabaseManager *m_managementDatabaseManager;     // L2 static:property params; import passes it to every step
    /* 0x080 */ CRITICAL_SECTION saveLock;                         // L2 static:ctor 0x124a8d60 InitializeCriticalSection(this+0x80) + SetCriticalSectionSpinCount; import 0x214f3f0 Enter/Leave
    /* 0x249 */ uint8_t importFailed;                              // L1 static:import 0x214f3f0 sets it when LoadImage returns false
};
