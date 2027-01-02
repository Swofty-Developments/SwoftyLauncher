// struct: CarSurfaceMaterial
// subsystem: car
// size: ?
// notes: MECHANICS record of a physics surface material, filled by Car_Parse_SurfaceMaterial; the fourth argument of Car_Surface_SampleAt points to a pointer to one (null off the ground). The other fields are in kb:subsystems/car.md. Read on Steam 1.0.145; the addresses are the KB build's, mapped function by function (each one and the function after it start at the same distance in both builds).
struct CarSurfaceMaterial {
    /* 0x0000 */ float grip;                                    // L2 decomp:own disasm 0x142f478d0;xref:0x142f47f2e,0x14463d0d0 used for AI cars (0x142f47f40)
    /* 0x0004 */ float pro_grip;                                // L2 decomp:own disasm 0x142f478d0;xref:0x142f47f2e,0x14463d0d0 used for the player (0x142f47f37)
    /* 0x0078 */ uint32_t ffb_surface;                          // L2 decomp:re/decomp/142cf9820.c;xref:0x14463d94e,0x142cf9820;kb:subsystems/car.md surface kind: 0 tarmac, 1 rumble strip, 2 concrete, 3 rock, 4 gravel, 5 mud, 6 sand, 7 grass, 8 water, 9 cobblestone, 10 metal, 11 ridged, 12 default; written by the parser, read by the telemetry fill as the UDP surface type
};
