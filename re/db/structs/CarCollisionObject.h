// struct: CarCollisionObject
// subsystem: core
// size: ?
// notes: a physics geom (what CarContactRecord.objects point at). The car that owns a car geom is
// [[[[obj+0x150]+0x18]+0x108]+0x458]+8 (Car_Contact_ModifyVehicle 0x142f04104-0x142f04136, 0x142f04191-0x142f041af):
// owner proxy -> its primary geom -> rigid body -> body handle -> handle owner (CarLive).
struct CarCollisionObject {
    /* 0x0e0 */ void *material;       // L2 decomp:re/decomp/142f04040.c;xref:0x142f0420e,0x142f0436d,0x1440cff62 material record (u32 code at +0); written by the convex shape constructor
    /* 0x108 */ void *body;           // L2 decomp:re/decomp/142f04040.c;xref:0x142f0434d,0x142f04116,0x1440c0014 rigid body (null for static geoms); written by Ne_PhysWorld_CreateRigidBody when the geom joins the body
    /* 0x118 */ void *next_in_body;   // L2 decomp:re/decomp/142f04040.c;xref:0x1440bfffe next geom of the same body (list head body+0x360)
    /* 0x150 */ void *owner;          // L2 decomp:re/decomp/142f04040.c;xref:0x142f04104,0x142f04196,0x1440c8bee owner proxy; [owner+0x18] is its primary geom
    /* 0x160 */ uint32_t shape_type;   // L2 decomp:re/decomp/1440cfc90.c;decomp:re/decomp/144110540.c;decomp:re/decomp/1440ddea0.c;xref:0x1440cfcd4,0x1440cac77,0x144110570,0x153027720,0x153027727,0x152fa2323 shape type, set only by Ne_PhysShape_InitConvexDefaults from its third argument; 10 = VCQTC track tile (only Ne_MoverCollision_BuildMoverShapes passes 0xa), 0 = box (0x1440c88c0), 3..8 other convex kinds, 0xc = per-triangle proxy (+0x1e0 = the tile; the contact init swaps it back, so records never hold 0xc); indexes the narrowphase pair table, typeA*0x160 + typeB*0x20
    /* 0x164 */ uint8_t group;        // L2 decomp:re/decomp/142f04040.c;xref:0x142f041b8,0x1440cff98,0x1440c8949 collision group: 0x13/0x14 loose props, 0x17 contact dropped
};
