// The protected bodies that touch the Alongside behaviour test's neighbour masks (plans_ai_neighbours.cpp), Steam
// 1.0.145, each reached through one ordinary jmp thunk: their copies run the mask instructions at the wide offsets on
// 64 bits.

constexpr FnAt RESET_THUNK[] = {{Build::steam_1_0_145, 0x622990, "e9 4b 67 93 07"}};
constexpr uint16_t RESET_WIDE[] = {0x0, 0x7, 0x58};
constexpr FnAt READER_THUNK[] = {{Build::steam_1_0_145, 0x650920, "e9 4b 65 9d 07"}};
constexpr uint16_t READER_WIDE[] = {0x1a3, 0x1a6};
constexpr port::Port PORTS[] = {
    {.site = "ai neighbours port 0x147f590e0",
     .length = 0x63,
     .hash = 0xfc4ba8a99013c769,
     .sites = {},
     .leaf = true,
     .wide = RESET_WIDE,
     .fn = {"<image>", RESET_THUNK}},
    {.site = "ai neighbours port 0x148026e70",
     .length = 0x23d,
     .hash = 0xafd97b08f8927d41,
     .sites = {},
     .wide = READER_WIDE,
     .fn = {"<image>", READER_THUNK}},
};
