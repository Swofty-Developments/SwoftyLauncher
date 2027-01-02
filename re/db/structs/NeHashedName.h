// struct: NeHashedName
// subsystem: core
// size: 0x10 L2 decomp:own disasm 0x143994bc0;xref:0x140140fb0
// notes: Engine name handle as Ne_HashedName_FromString fills it; material lookups take a pointer to one. Read on Steam 1.0.145; the addresses are the KB build's, mapped function by function (each one and the function after it start at the same distance in both builds).
struct NeHashedName {
    /* 0x0000 */ uint64_t key;                                  // L2 decomp:own disasm 0x143994bc0;xref:0x140140fb0,0x14015f750 first 8 bytes of the MD5 of the name as a big endian number (0x143994c21..0x143994c2c); 0 in an empty table entry (the rain material loader tests it, 0x143d6d3bf and 0x143d6d480)
    /* 0x0008 */ const char *text;                              // L2 decomp:own disasm 0x143994bc0;xref:0x140140fb0,0x14015f750 the name as interned under its FNV-1a (0x143994ca6, 0x143994cab)
};
