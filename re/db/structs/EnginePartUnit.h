// struct: EnginePartUnit
// subsystem: career
// size: 0x10 L2 decomp:own disasm 0x1411d8c09-0x1411d8c20;xref:0x1411d8bf4
// notes: one unit of a part. A write changes the career's record only, not a car on track; the game copies a car's wear back over the fitted unit when it swaps the part, so a value written for a car in the session can be overwritten. Static reading only, not tried in game.
struct EnginePartUnit {
    /* 0x004 */ float wear;                              // L2 decomp:own disasm 0x1411d1a30-0x1411d1a43,0x1411cfac0-0x1411cfb00;xref:0x1411d1a43 0..1
    /* 0x008 */ float laps;                              // L2 decomp:own disasm 0x1411c9040-0x1411c9070;xref:0x1411c905e laps the unit has run
};
