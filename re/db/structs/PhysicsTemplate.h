// struct: PhysicsTemplate
// subsystem: game
// size: ?
// notes: base of the physics templates (base vtable 0x145a8f240, written first by both constructors). RigidBodyPT
// (0xd0 bytes, vtable 0x145a8fbe0, ctor 0x1444524d0) and ConstraintPT (0x120 bytes, vtable 0x145a8efa0, ctor
// 0x14444d4a0) derive from it. Field offsets of the two kinds: Ne_RigidBodyPT_ReadProperties (V210046) and
// Game_ConstraintPT_Parse; copies into the descriptors: Ne_PhysDeform_BuildTyreWallSoftBody (V210039).
// The class name sits in .rdata just before each derived vtable ("ConstraintPT", "RigidBodyPT", then zero padding).
struct PhysicsTemplate {
    /* 0x00 */ void *vtable;           // L2 decomp:re/decomp/144449680.c;xref:0x14444d574,0x1444525a4 0x145a8efa0 ConstraintPT, 0x145a8fbe0 RigidBodyPT
    /* 0x08 */ char name[32];          // L2 decomp:re/decomp/144454260.c;xref:0x14444d4ea,0x14445251a,0x144455a13 template name (the XML id attribute), copied by the ctors (at most 31 chars + NUL) and matched by strcmp in LoadResource
};
