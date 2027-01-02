// struct: CarSurfaceSample
// subsystem: car
// size: ?
// notes: What Car_Surface_SampleAt fills for one wheel (its second argument); the vehicle update copies it to the wheel at +0x280. Read on Steam 1.0.145; the addresses are the KB build's, mapped function by function (each one and the function after it start at the same distance in both builds).
struct CarSurfaceSample {
    /* 0x0020 */ float grip;                                    // L2 decomp:own disasm 0x142f478d0;xref:0x142f47f2e,0x1446dc7a4 grip factor: the surface material's grip (AI cars) or proGrip times the query's own factor (0x142f47f47), then times the dry line blend when there is one (0x142f48019); 1.0 without a surface record
    /* 0x0024 */ float material_grip;                           // L2 decomp:own disasm 0x142f478d0;xref:0x142f47f2e,0x1446dc7a4 the same factor before the dry line blend (0x142f47f4c)
};
