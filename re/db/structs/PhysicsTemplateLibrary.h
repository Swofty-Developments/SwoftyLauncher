// struct: PhysicsTemplateLibrary
// subsystem: game
// size: 0x70 L2 decomp:re/decomp/144457220.c;xref:0x144457d3b (allocation in Game_Read_PhysicsWorldConfig)
// notes: the physics template library, vtable 0x145a8f258 (0x144457d59). Game_Read_PhysicsWorldConfig stores it at
// the physics module's +0x38 (0x14445803d; the material library is the module's +0x30) and hands it to the two
// resource loaders as their +0x10: vtable 0x145a8f3e0 (0x1444583c9) and the physics objects loader 0x145a8f5c0
// (0x144458486, slot 12 = Game_PhysicsObjects_LoadResource 0x144454260, which reads it at 0x1444543c5).
// Types registered in order: TEMPLATESHAPEPROPS (Ne_ShapePT_Ctor_144452390), TEMPLATECONSTRAINTPROPS
// (Game_ConstraintPT_Ctor_14444d4a0), TEMPLATERIGIDBODYPROPS (Ne_RigidBodyPT_Ctor_1444524d0).
struct PhysicsTemplateLibrary {
    /* 0x18 */ void *types;            // L2 decomp:re/decomp/144457220.c;xref:0x144457d59,0x144452d28 type registry begin; 0x10-byte entries {const char *xml_tag, ctor(allocator, name)}; the template loader strcmp's the tag (0x144452d40-0x144452d46) and calls the ctor
    /* 0x20 */ void *types_end;        // L2 decomp:re/decomp/144457220.c;xref:0x144452d2c type registry end
    /* 0x38 */ void **templates;       // L2 decomp:re/decomp/144457220.c;decomp:re/decomp/144454260.c;xref:0x144452e22,0x1444559f8 PhysicsTemplate* vector begin; templates are pushed after their parse (vt+0x10) at 0x144452cfd-0x144452d00 (realloc 0x144452e22-0x144452e2a); LoadResource walks begin..end comparing template+8 with strcmp (0x144455a10-0x144455a1a)
    /* 0x40 */ void **templates_end;   // L2 decomp:re/decomp/144457220.c;decomp:re/decomp/144454260.c;xref:0x144452d00,0x1444559fc vector end
    /* 0x48 */ uint64_t templates_cap; // L2 decomp:re/decomp/144457220.c;xref:0x144452da3,0x144452e2a vector capacity in elements
};
