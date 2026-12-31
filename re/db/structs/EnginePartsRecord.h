// struct: EnginePartsRecord
// subsystem: career
// size: 0xa60 L2 decomp:own disasm 0x1411d5720-0x1411d5731;xref:0x1411d5720
// notes: one driver's power unit and gearbox parts in EngineManagementComponent.
struct EnginePartsRecord {
    /* 0x000 */ uint32_t driver;                         // L2 decomp:own disasm 0x1411d1560-0x1411d1600;xref:0x1411d1560 driver key
    /* 0x004 */ uint32_t team;                           // L2 decomp:own disasm 0x1411d6fdc save writer, 0x1411d79b0 loader;xref:0x1411d6fdc team key
    /* 0x018 */ EnginePartRef parts[7];                  // L2 decomp:own disasm 0x1411cf930-0x1411cf970,0x1411d56e0-0x1411d579f;xref:0x1411cf964,0x1411d5772 the seven parts
};
