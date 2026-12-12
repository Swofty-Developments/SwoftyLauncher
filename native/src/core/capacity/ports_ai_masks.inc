// The protected bodies that touch the AiManager's vehicle masks (plans_ai_masks.cpp), Steam 1.0.145, each reached
// through one ordinary jmp thunk: their copies run the mask instructions at the wide offsets on 64 bits.

constexpr FnAt CALLBACK_THUNK[] = {{Build::steam_1_0_145, 0x2f44450, "e9 6b b2 42 0c"}};
constexpr uint16_t CALLBACK_WIDE[] = {0x101, 0x103};
constexpr FnAt TEARDOWN_THUNK[] = {{Build::steam_1_0_145, 0x604aa0, "e9 8b fe 88 07"}};
constexpr uint16_t TEARDOWN_WIDE[] = {0xc};
constexpr port::Port PORTS[] = {
    {.site = "ai masks port 0x14f36f6c0",
     .length = 0x1e7,
     .hash = 0x5ca9fbda41729690,
     .sites = {},
     .wide = CALLBACK_WIDE,
     .fn = {"<image>", CALLBACK_THUNK}},
    {.site = "ai masks port 0x147e94930",
     .length = 0x112,
     .hash = 0x322e50ac81ab3229,
     .sites = {},
     .wide = TEARDOWN_WIDE,
     .fn = {"<image>", TEARDOWN_THUNK}},
};
