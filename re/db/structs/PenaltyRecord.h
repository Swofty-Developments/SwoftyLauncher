// struct: PenaltyRecord
// subsystem: live
// size: 0x30
// notes: Penalty log record, stride 0x30.
struct PenaltyRecord {
    /* 0x008 */ uint8_t vehicle_id;                          // L2 decomp:re/decomp/142cfd6c0.c;xref:0x142cfd88a,0x142cfd959,0x142cfda82
    /* 0x009 */ uint8_t penalty_type;                        // L2 decomp:re/decomp/142cfd6c0.c;xref:0x142cfd963 5 = warning
    /* 0x00a */ uint8_t infringement;                        // L2 decomp:re/decomp/142cfd6c0.c;xref:0x142cfd96f track limits when infringement < 0x1e and (0x3e000380 >> infringement) & 1
    /* 0x000c */ int32_t amount;                                      // L2 decomp:own disasm 0x143565bc0,0x143566070;xref:0x143565c60,0x1435660a4 the record's value, handed to the penalty text and part of the record match; that it is the seconds of a time penalty is the reporter's claim; a write off the game thread races the rule manager, and records are copied to other players only when sent
};
