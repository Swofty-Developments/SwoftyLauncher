// struct: EnginePartRef
// subsystem: career
// size: 0x10 L2 decomp:own disasm 0x1411d574c-0x1411d5757;xref:0x1411d5750
// notes: one entry of EnginePartsRecord.parts.
struct EnginePartRef {
    /* 0x000 */ EnginePartHolder *holder;                // L2 decomp:own disasm 0x1411d5772-0x1411d577c;xref:0x1411d5772 the part's units; may be null
};
