// struct: GameBreakableComp
// subsystem: game
// size: ?
// notes: a breakable barrier prop component (Breakables vtable 0x145bed820: +0x18 Game_Breakable_ParseActivation,
// +0x38 setup 0x144589330). Only the fields the barrier work reads are listed; R1 round 4 note in game.md has more.
struct GameBreakableComp {
    /* 0x28 */ const char *name;       // L2 decomp:re/decomp/144588c90.c;xref:0x144588d20 instance name (tecpro / physical_tyres tests)
    /* 0xe8 */ float activation_impulse; // L2 decomp:re/decomp/144588c90.c;decomp:re/decomp/14458bb90.c;xref:0x144588cb4,0x14458bc36 report impulse needed to wake the prop
    /* 0x150 */ float world[16];       // L2 decomp:re/decomp/14458c420.c;decomp:re/decomp/154de6110.c;xref:0x154de6280,0x154de6290,0x154de6298,0x1445895ef,0x14458a1c3,0x14458a1fd,0x14458a39c,0x14458d86b,0x14458d89c world matrix, rows of 4 floats (+0x150/+0x160/+0x170 axes, +0x180 translation). Setup copies all four rows into each piece's geom (+0x20..+0x50); ActivateCore places each piece at local * this matrix (piece+0x10..+0x1c times rows, w times +0x180) Written by comp vt slot 0x20 (0x144588fa0 -> 0x154de6110): rows 0-2 of the instance matrix divided by their lengths (unit axes; the raw rows are at +0x110, the lengths at +0x1d0) and row 3 as is.
};
